#include "settings_dialog.h"

#include "agent_detector.h"
#include "api_key_edit.h"
#include "device_history.h"
#include "dpi_util.h"
#include "voice_stick_cloud_api_win.h"

#include <ShlObj.h>
#include <CommCtrl.h>
#include <Shellapi.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace voicestick {

namespace {

/* Fluent 2 Light tokens for the Windows client. */
constexpr COLORREF kUiBgColor = RGB(246, 248, 250);     /* #F6F8FA page */
constexpr COLORREF kUiPanelColor = RGB(255, 255, 255);  /* #FFFFFF fields */
constexpr COLORREF kUiTextColor = RGB(27, 31, 36);      /* #1B1F24 body */
constexpr COLORREF kUiMutedColor = RGB(87, 96, 106);    /* #57606A secondary */
constexpr COLORREF kUiAccentColor = RGB(15, 108, 189);  /* #0F6CBD Windows blue */

HBRUSH UiBrush(COLORREF color) {
    static HBRUSH bg = CreateSolidBrush(kUiBgColor);
    static HBRUSH panel = CreateSolidBrush(kUiPanelColor);
    if (color == kUiPanelColor) return panel;
    return bg;
}

bool IsGroupBoxWindow(HWND control) {
    return control && (GetWindowLongPtrW(control, GWL_STYLE) & 0xF) == BS_GROUPBOX;
}

INT_PTR HandleClientThemeCtlColor(UINT message, WPARAM w_param, LPARAM l_param) {
    auto dc = reinterpret_cast<HDC>(w_param);
    auto control = reinterpret_cast<HWND>(l_param);
    SetBkMode(dc, TRANSPARENT);
    if (message == WM_CTLCOLORSTATIC) {
        SetTextColor(dc, IsGroupBoxWindow(control) ? kUiAccentColor : kUiTextColor);
        SetBkColor(dc, kUiBgColor);
        return reinterpret_cast<INT_PTR>(UiBrush(kUiBgColor));
    }
    if (message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX) {
        SetTextColor(dc, kUiTextColor);
        SetBkColor(dc, kUiPanelColor);
        return reinterpret_cast<INT_PTR>(UiBrush(kUiPanelColor));
    }
    if (message == WM_CTLCOLORBTN) {
        SetTextColor(dc, kUiTextColor);
        SetBkColor(dc, kUiBgColor);
        return reinterpret_cast<INT_PTR>(UiBrush(kUiBgColor));
    }
    return 0;
}

INT_PTR HandleClientThemeErase(HWND hwnd, WPARAM w_param) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    FillRect(reinterpret_cast<HDC>(w_param), &rc, UiBrush(kUiBgColor));
    return 1;
}

void ApplyDarkTitleBar(HWND hwnd) {
    HMODULE module = GetModuleHandleW(L"dwmapi.dll");
    if (!module) module = LoadLibraryW(L"dwmapi.dll");
    if (!module) return;
    using SetDarkFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    auto set_dark = reinterpret_cast<SetDarkFn>(GetProcAddress(module, "DwmSetWindowAttribute"));
    if (!set_dark) return;
    BOOL dark = FALSE;
    set_dark(hwnd, 20, &dark, sizeof(dark)); /* Fluent light title bar */
    set_dark(hwnd, 19, &dark, sizeof(dark)); /* older Windows 10 */
}

std::wstring Utf16(std::string_view text) {
    if (text.empty()) return {};
    const int len = MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                        static_cast<int>(text.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring wide(static_cast<std::size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                        wide.data(), len);
    return wide;
}

std::string Utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int len = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                        static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<std::size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                        out.data(), len, nullptr, nullptr);
    return out;
}

void AlignDialogData(std::vector<BYTE>* buffer, std::size_t alignment) {
    while (buffer->size() % alignment != 0) buffer->push_back(0);
}

void AppendDialogData(std::vector<BYTE>* buffer, const void* data, std::size_t size) {
    const auto* bytes = static_cast<const BYTE*>(data);
    buffer->insert(buffer->end(), bytes, bytes + size);
}

void AppendDialogWord(std::vector<BYTE>* buffer, WORD value) {
    AppendDialogData(buffer, &value, sizeof(value));
}

void AppendDialogWideString(std::vector<BYTE>* buffer, const wchar_t* text) {
    if (!text) {
        AppendDialogWord(buffer, 0);
        return;
    }
    while (*text) {
        AppendDialogWord(buffer, static_cast<WORD>(*text));
        ++text;
    }
    AppendDialogWord(buffer, 0);
}

std::wstring GetWindowText(HWND hwnd) {
    const int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) return {};
    std::wstring text(static_cast<std::size_t>(len) + 1, L'\0');
    GetWindowTextW(hwnd, text.data(), len + 1);
    text.resize(static_cast<std::size_t>(len));
    return text;
}

std::string JoinHotwords(const std::vector<std::string>& hotwords) {
    std::string text;
    for (const auto& hotword : hotwords) {
        if (!text.empty()) text += ", ";
        text += hotword;
    }
    return text;
}

std::vector<std::uint32_t> DecodeUtf8(const std::string& s) {
    std::vector<std::uint32_t> out;
    std::size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) { out.push_back(c); i += 1; }
        else if ((c >> 5) == 0x6 && i + 1 < s.size()) { out.push_back(((c & 0x1F) << 6) | (s[i + 1] & 0x3F)); i += 2; }
        else if ((c >> 4) == 0xE && i + 2 < s.size()) { out.push_back(((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F)); i += 3; }
        else if ((c >> 3) == 0x1E && i + 3 < s.size()) { out.push_back(((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F)); i += 4; }
        else { i += 1; }
    }
    return out;
}

bool IsCjkCp(std::uint32_t cp) {
    return (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3400 && cp <= 0x4DBF) ||
           (cp >= 0x3040 && cp <= 0x30FF);
}

std::string EncodeUtf8(std::uint32_t cp) {
    std::string o;
    if (cp < 0x80) { o += static_cast<char>(cp); }
    else if (cp < 0x800) { o += static_cast<char>(0xC0 | (cp >> 6)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
        o += static_cast<char>(0xE0 | (cp >> 12));
        o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        o += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        o += static_cast<char>(0xF0 | (cp >> 18));
        o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        o += static_cast<char>(0x80 | (cp & 0x3F));
    }
    return o;
}

/* Suggest hotwords from the recorded transcription history.
 * CJK candidates are 2-4 character n-grams; longer overlapping candidates win
 * (count*length score), so "人工智能" does not also add "人工/工智/智能".
 * Existing and candidate duplicates are compared case-insensitively. */
void SuggestHotwordsFromHistory(HWND edit) {
    const auto existing = ParseHotwordList(Utf8(GetWindowText(edit)));
    auto lower = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    std::set<std::string> existing_lower;
    for (const auto& e : existing) existing_lower.insert(lower(e));

    struct HotwordCandidate {
        std::string text;
        std::string key;
        int count = 0;
        int length = 0;
    };
    std::unordered_map<std::string, HotwordCandidate> counts;
    auto add_candidate = [&](const std::string& text, int n) {
        const auto key = lower(text);
        auto& candidate = counts[key];
        if (candidate.text.empty()) candidate.text = text;
        candidate.key = key;
        candidate.count += n;
        candidate.length = static_cast<int>(text.size());
    };

    std::ifstream in(AppConfig::ConfigDirectory() / L"history.tsv", std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        const auto p1 = line.find('\t');
        if (p1 == std::string::npos) continue;
        const auto p2 = line.find('\t', p1 + 1);
        if (p2 == std::string::npos) continue;
        const std::string raw = line.substr(p2 + 1);
        const auto cps = DecodeUtf8(raw);
        std::vector<std::uint32_t> run;
        auto flush = [&]() {
            for (std::size_t n = 2; n <= 4; ++n) {
                for (std::size_t i = 0; i + n <= run.size(); ++i) {
                    std::string g;
                    for (std::size_t k = 0; k < n; ++k) g += EncodeUtf8(run[i + k]);
                    add_candidate(g, 1);
                }
            }
            run.clear();
        };
        for (std::size_t i = 0; i < cps.size();) {
            const std::uint32_t cp = cps[i];
            if (IsCjkCp(cp)) { run.push_back(cp); ++i; continue; }
            flush();
            if (cp < 0x80 && std::isalpha(static_cast<int>(cp))) {
                std::string tok;
                std::size_t j = i;
                while (j < cps.size() && cps[j] < 0x80 &&
                       (std::isalnum(static_cast<int>(cps[j])) || cps[j] == '_' || cps[j] == '+' ||
                        cps[j] == '#' || cps[j] == '-' || cps[j] == '.')) {
                    tok += static_cast<char>(cps[j]);
                    ++j;
                }
                if (tok.size() >= 3) add_candidate(tok, 1);
                i = j;
                continue;
            }
            ++i;
        }
        flush();
    }

    static const std::set<std::string> stop = {
        "the", "and", "for", "you", "that", "with", "this", "are", "was", "have", "not",
        "but", "they", "his", "her", "its", "our", "your", "all", "can", "get", "use",
        "etc", "has", "had", "will", "would", "there", "from", "what", "when", "which",
        "how", "about", "com", "www", "http", "https",
        "这个", "那个", "然后", "就是", "因为", "所以", "可以", "没有", "一个", "什么",
        "怎么", "这样", "那样", "时候", "不是", "还是", "或者", "如果", "但是", "现在",
        "今天", "明天", "关于", "进行", "需要", "可能", "真的", "其实", "当然", "已经",
        "比较", "我们", "你们", "他们", "她们", "它们", "自己", "大家", "这里", "那里",
        "这些", "哪些"
    };
    std::vector<HotwordCandidate> ranked;
    for (const auto& [key, candidate] : counts) {
        if (candidate.count < 3 || stop.count(key)) continue;
        bool overlaps_existing = false;
        for (const auto& ex : existing_lower) {
            if (ex.find(key) != std::string::npos || key.find(ex) != std::string::npos) {
                overlaps_existing = true;
                break;
            }
        }
        if (!overlaps_existing) ranked.push_back(candidate);
    }
    std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
        const long long sa = static_cast<long long>(a.count) * a.length;
        const long long sb = static_cast<long long>(b.count) * b.length;
        if (sa != sb) return sa > sb;
        if (a.count != b.count) return a.count > b.count;
        if (a.length != b.length) return a.length > b.length;
        return a.text < b.text;
    });
    std::vector<HotwordCandidate> chosen;
    for (const auto& candidate : ranked) {
        bool overlaps_chosen = false;
        for (const auto& selected : chosen) {
            if (selected.key.find(candidate.key) != std::string::npos ||
                candidate.key.find(selected.key) != std::string::npos) {
                overlaps_chosen = true;
                break;
            }
        }
        if (!overlaps_chosen) chosen.push_back(candidate);
    }
    if (chosen.empty()) {
        MessageBoxW(edit, L"历史记录里还没有足够的高频词。多录几句再试。", L"从历史生成热词",
                    MB_OK | MB_ICONINFORMATION);
        return;
    }
    std::string add;
    int n = 0;
    for (std::size_t i = 0; i < chosen.size() && n < 20; ++i) {
        if (!add.empty()) add += ", ";
        add += chosen[i].text;
        ++n;
    }
    const std::string cur = Utf8(GetWindowText(edit));
    const std::string combined = cur.empty() ? add : (cur + ", " + add);
    SetWindowTextW(edit, Utf16(combined).c_str());
    MessageBoxW(edit, (L"已追加 " + std::to_wstring(n) + L" 个候选热词，请检查后点“保存”。").c_str(),
                L"从历史生成热词", MB_OK | MB_ICONINFORMATION);
}

HWND CreateLabel(HWND parent, const wchar_t* text, int x, int y, int w, int h, HINSTANCE inst) {
    return CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_RIGHT,
                           x, y, w, h, parent, nullptr, inst, nullptr);
}

HWND CreateLeftLabel(HWND parent, const wchar_t* text, int x, int y, int w, int h, HINSTANCE inst) {
    return CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT,
                           x, y, w, h, parent, nullptr, inst, nullptr);
}

HWND CreateEdit(HWND parent, int x, int y, int w, int h, UINT id, HINSTANCE inst,
                DWORD extra_style = 0) {
    return CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                           WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | extra_style,
                           x, y, w, h, parent, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)),
                           inst, nullptr);
}

HWND CreateMultilineEdit(HWND parent, int x, int y, int w, int h, UINT id, HINSTANCE inst) {
    return CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                           WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE |
                               ES_AUTOVSCROLL | ES_WANTRETURN,
                           x, y, w, h, parent, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)),
                           inst, nullptr);
}

HWND CreateButton(HWND parent, const wchar_t* text, int x, int y, int w, int h,
                  UINT id, HINSTANCE inst, DWORD style = BS_PUSHBUTTON) {
    return CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, h, parent,
                           reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), inst, nullptr);
}

HWND CreateGroupBox(HWND parent, const wchar_t* text, int x, int y, int w, int h, HINSTANCE inst) {
    return CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
                           x, y, w, h, parent, nullptr, inst, nullptr);
}

HWND CreateCombo(HWND parent, int x, int y, int w, int h, UINT id, HINSTANCE inst) {
    return CreateWindowExW(0, L"COMBOBOX", L"",
                           WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                           x, y, w, h, parent,
                           reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), inst, nullptr);
}

constexpr int kMouseSensitivityPercents[] = {75, 100, 150, 200, 250, 300, 400};
constexpr int kAudioCueVolumePercents[] = {0, 20, 40, 60, 80, 100};

constexpr const wchar_t* kUiFontChoices[] = {
    L"Microsoft YaHei UI", L"微软雅黑", L"等线", L"宋体", L"Segoe UI", L"Arial"};
constexpr int kUiFontScaleChoices[] = {80, 90, 100, 110, 120, 130, 150};

constexpr const wchar_t* kRefineLangLabels[] = {
    L"跟随原文", L"简体中文", L"English", L"繁體中文", L"日本語", L"한국어"};
constexpr const char* kRefineLangCodes[] = {"auto", "zh", "en", "zh-Hant", "ja", "ko"};

constexpr ButtonAction kButtonActions[] = {
    ButtonAction::kNone,
    ButtonAction::kCancelRestore,
    ButtonAction::kRestoreLastInput,
    ButtonAction::kOpenSettings,
    ButtonAction::kToggleInteractionMode,
    ButtonAction::kFocusNextInput,
    ButtonAction::kSwitchTask,
    ButtonAction::kTaskNext,
    ButtonAction::kTaskPrev,
};

int ComboIndexForAction(ButtonAction action) {
    for (int index = 0; index < static_cast<int>(std::size(kButtonActions)); ++index) {
        if (kButtonActions[index] == action) return index;
    }
    return 0;
}

ButtonAction ActionFromCombo(HWND combo) {
    const int index = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
    if (index < 0 || index >= static_cast<int>(std::size(kButtonActions))) {
        return ButtonAction::kNone;
    }
    return kButtonActions[index];
}

std::wstring ButtonActionLabel(ButtonAction action) {
    switch (action) {
    case ButtonAction::kCancelRestore: return L"取消 / 恢复";
    case ButtonAction::kRestoreLastInput: return L"恢复上次输入";
    case ButtonAction::kOpenSettings: return L"打开设置";
    case ButtonAction::kToggleInteractionMode: return L"切换交互模式";
    case ButtonAction::kFocusNextInput: return L"查找/切换输入框";
    case ButtonAction::kSwitchTask: return L"切换后台任务 (Alt+Tab)";
    case ButtonAction::kTaskNext: return L"下一个 (Tab)";
    case ButtonAction::kTaskPrev: return L"上一个 (Shift+Tab)";
    case ButtonAction::kNone:
    default: return L"无";
    }
}

void FillActionCombo(HWND combo) {
    for (const ButtonAction action : kButtonActions) {
        const std::wstring label = ButtonActionLabel(action);
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }
}

} // namespace

SettingsDialog::SettingsDialog(HINSTANCE instance, HWND parent, AppConfig config)
    : instance_(instance), parent_(parent), config_(std::move(config)) {}

SettingsDialog::~SettingsDialog() {
    if (hwnd_) DestroyWindow(hwnd_);
    if (ui_font_) {
        DeleteObject(ui_font_);
        ui_font_ = nullptr;
    }
}

void SettingsDialog::Show() {
    config_ = AppConfig::Load();

    if (hwnd_) {
        LoadConfigIntoControls();
        ShowWindow(hwnd_, SW_SHOW);
        SetForegroundWindow(hwnd_);
        return;
    }

    DialogBoxIndirectParamW(instance_, BuildDialogTemplate(), parent_,
                            SettingsDialog::DialogProc, reinterpret_cast<LPARAM>(this));
}

INT_PTR CALLBACK SettingsDialog::DialogProc(HWND hwnd, UINT message, WPARAM w_param, LPARAM l_param) {
    auto* dialog = reinterpret_cast<SettingsDialog*>(GetWindowLongPtrW(hwnd, DWLP_USER));
    if (message == WM_INITDIALOG) {
        dialog = reinterpret_cast<SettingsDialog*>(l_param);
        SetWindowLongPtrW(hwnd, DWLP_USER, reinterpret_cast<LONG_PTR>(dialog));
        dialog->hwnd_ = hwnd;
        dialog->dpi_ = GetDpiForHwnd(hwnd);
        ApplyDarkTitleBar(hwnd);

        dialog->RebuildUi();

        RECT window_rect{};
        GetWindowRect(hwnd, &window_rect);
        const int window_width = window_rect.right - window_rect.left;
        const int window_height = window_rect.bottom - window_rect.top;
        RECT work_area = GetWorkAreaForWindow(hwnd);
        const int x = work_area.left + ((work_area.right - work_area.left) - window_width) / 2;
        const int y = work_area.top + ((work_area.bottom - work_area.top) - window_height) / 2;
        SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        return TRUE;
    }
    return dialog ? dialog->HandleMessage(message, w_param, l_param) : FALSE;
}

INT_PTR SettingsDialog::HandleMessage(UINT message, WPARAM w_param, LPARAM l_param) {
    switch (message) {
    case WM_COMMAND:
        switch (LOWORD(w_param)) {
        case kIdSave:
            SaveSettings();
            return TRUE;
        case kIdCancel:
            EndDialog(hwnd_, IDCANCEL);
            return TRUE;
        case kIdChooseDir:
            ChooseDebugDirectory();
            return TRUE;
        case kIdButtonGestures:
            ShowButtonGestures();
            return TRUE;
        case kIdAgentScan:
            ScanLocalAgents();
            return TRUE;
        case kIdSuggestHotwords:
            SuggestHotwordsFromHistory(hotwords_edit_);
            return TRUE;
        case kIdViewDeviceLog: {
            std::error_code ec;
            std::filesystem::create_directories(AppConfig::ConfigDirectory(), ec);
            const std::string path = DeviceHistoryPathUtf8();
            ShellExecuteW(hwnd_, L"open", L"notepad.exe", Utf16(path).c_str(), nullptr,
                          SW_SHOWNORMAL);
            return TRUE;
        }
        case kIdOpenConfigFolder: {
            const auto path = AppConfig::ConfigDirectory();
            std::error_code error;
            std::filesystem::create_directories(path, error);
            if (error || reinterpret_cast<INT_PTR>(ShellExecuteW(
                    hwnd_, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
                MessageBoxW(hwnd_, L"无法打开配置文件夹。", L"VoiceStick 设置", MB_ICONERROR | MB_OK);
            }
            return TRUE;
        }
        case kIdApplyTrialApiKey:
            ApplyTrialApiKey();
            return TRUE;
        case kIdProviderCombo:
            if (HIWORD(w_param) == CBN_SELCHANGE) {
                config_.SetActiveApiKey(Utf8(GetWindowText(api_key_edit_)));
                config_.asr_provider = static_cast<AsrProvider>(SendMessageW(provider_combo_, CB_GETCURSEL, 0, 0));
                SetWindowTextW(api_key_edit_, Utf16(config_.ActiveApiKey()).c_str());
                UpdateProviderVisibility();
            }
            return TRUE;
        case kIdApiKeyEdit:
            if (HIWORD(w_param) == EN_CHANGE) UpdateProviderVisibility();
            return TRUE;
        }
        break;
    case WM_CLOSE:
        EndDialog(hwnd_, IDCANCEL);
        return TRUE;
    case WM_DPICHANGED: {
        UINT new_dpi = HIWORD(w_param);
        if (new_dpi != 0 && new_dpi != dpi_) {
            dpi_ = new_dpi;
            auto* rect = reinterpret_cast<const RECT*>(l_param);
            SetWindowPos(hwnd_, nullptr, rect->left, rect->top,
                         rect->right - rect->left, rect->bottom - rect->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            RebuildUi();
        }
        return TRUE;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORBTN:
        return HandleClientThemeCtlColor(message, w_param, l_param);
    case WM_ERASEBKGND:
        return HandleClientThemeErase(hwnd_, w_param);
    case WM_DESTROY:
        hwnd_ = nullptr;
        provider_combo_ = nullptr;
        api_key_edit_ = nullptr;
        apply_trial_button_ = nullptr;
        hotwords_edit_ = nullptr;
    llm_base_edit_ = nullptr;
    llm_model_edit_ = nullptr;
    llm_key_edit_ = nullptr;
    refine_lang_combo_ = nullptr;
    ui_font_combo_ = nullptr;
    ui_font_size_combo_ = nullptr;
        overlay_size_combo_ = nullptr;
        debug_audio_check_ = nullptr;
        debug_dir_edit_ = nullptr;
        all_controls_.clear();
        label_controls_.clear();
        return TRUE;
    default:
        break;
    }
    return FALSE;
}

LPCDLGTEMPLATE SettingsDialog::BuildDialogTemplate() {
    dialog_template_.clear();
    AlignDialogData(&dialog_template_, 4);

    DLGTEMPLATE dialog_template{};
    dialog_template.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_SETFONT;
    dialog_template.dwExtendedStyle = WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE;
    dialog_template.cdit = 0;
    dialog_template.x = 0;
    dialog_template.y = 0;
    dialog_template.cx = 300;
    dialog_template.cy = 210;

    AppendDialogData(&dialog_template_, &dialog_template, sizeof(dialog_template));
    AppendDialogWord(&dialog_template_, 0);
    AppendDialogWord(&dialog_template_, 0);
    AppendDialogWideString(&dialog_template_, L"VoiceStick 设置");
    AppendDialogWord(&dialog_template_, 9);
    AppendDialogWideString(&dialog_template_, L"Microsoft YaHei UI");
    return reinterpret_cast<LPCDLGTEMPLATE>(dialog_template_.data());
}

void SettingsDialog::RebuildUi() {
    DestroyControls();

    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_STYLE));
    const DWORD ex_style = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_EXSTYLE));
    RECT desired{0, 0, Dp(kClientWidth), Dp(kClientHeight)};
    AdjustWindowRectExForDpi(&desired, style, FALSE, ex_style, dpi_);
    SetWindowPos(hwnd_, nullptr, 0, 0, desired.right - desired.left,
                 desired.bottom - desired.top, SWP_NOMOVE | SWP_NOZORDER);

    BuildControls();
    LoadConfigIntoControls();
}

void SettingsDialog::DestroyControls() {
    for (HWND control : all_controls_) {
        if (control && IsWindow(control)) DestroyWindow(control);
    }
    all_controls_.clear();
    label_controls_.clear();
    provider_combo_ = nullptr;
    api_key_edit_ = nullptr;
    apply_trial_button_ = nullptr;
    hotwords_edit_ = nullptr;
    llm_base_edit_ = nullptr;
    llm_model_edit_ = nullptr;
    llm_key_edit_ = nullptr;
    refine_lang_combo_ = nullptr;
    ui_font_combo_ = nullptr;
    ui_font_size_combo_ = nullptr;
    overlay_size_combo_ = nullptr;
    debug_audio_check_ = nullptr;
    debug_dir_edit_ = nullptr;
    if (ui_font_) {
        DeleteObject(ui_font_);
        ui_font_ = nullptr;
    }
}

void SettingsDialog::BuildControls() {
    ui_font_ = CreateUiFont(dpi_);
    const HFONT font = ui_font_;

    auto remember = [&](HWND control) {
        if (control) all_controls_.push_back(control);
        return control;
    };
    auto remember_label = [&](HWND control) {
        if (control) label_controls_.push_back(control);
        return remember(control);
    };

    const int label_w = Dp(110);
    const int ctrl_x = Dp(130);
    const int ctrl_w = Dp(kClientWidth - 170);
    const int half = ctrl_w / 2;
    const int row_h = Dp(24);
    int y = Dp(14);

    struct Section {
        HWND hwnd = nullptr;
        int top = 0;
    };
    auto begin_section = [&](const wchar_t* title) {
        Section s;
        s.top = y;
        s.hwnd = remember(CreateGroupBox(hwnd_, title, Dp(6), y,
                                         Dp(kClientWidth - 12), Dp(1), instance_));
        y += Dp(24);
        return s;
    };
    auto end_section = [&](const Section& s) {
        const int height = y - s.top + Dp(8);
        SetWindowPos(s.hwnd, nullptr, 0, 0, Dp(kClientWidth - 12), height,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        y = s.top + height + Dp(8);
    };

    Section section = begin_section(L"识别与热词");
    remember_label(CreateLabel(hwnd_, L"识别服务：", Dp(10), y + Dp(3), label_w,
                               Dp(20), instance_));
    provider_combo_ = remember(CreateCombo(hwnd_, ctrl_x, y, ctrl_w, Dp(200),
                                           kIdProviderCombo, instance_));
    SendMessageW(provider_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"VoiceStick 云端"));
    SendMessageW(provider_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"OpenAI 实时"));
    y += row_h + Dp(6);

    remember_label(CreateLabel(hwnd_, L"API 密钥：", Dp(10), y + Dp(3), label_w,
                               Dp(20), instance_));
    const int apply_btn_w = Dp(102);
    api_key_edit_ = remember(CreateEdit(hwnd_, ctrl_x, y, ctrl_w - apply_btn_w - Dp(8), Dp(24),
                                        kIdApiKeyEdit, instance_, ES_PASSWORD));
    SetWindowSubclass(api_key_edit_, PasteApiKey, 1, 0);
    apply_trial_button_ = remember(CreateButton(hwnd_, L"领取试用",
                                                ctrl_x + ctrl_w - apply_btn_w, y,
                                                apply_btn_w, Dp(24),
                                                kIdApplyTrialApiKey, instance_));
    y += row_h + Dp(6);

    remember_label(CreateLabel(hwnd_, L"热词：", Dp(10), y + Dp(3), label_w,
                               Dp(20), instance_));
    hotwords_edit_ = remember(CreateMultilineEdit(hwnd_, ctrl_x, y, ctrl_w, Dp(96),
                                                  kIdHotwordsEdit, instance_));
    y += Dp(102);
    remember_label(CreateLeftLabel(hwnd_, L"热词之间用空格或逗号分隔。",
                                   ctrl_x, y, ctrl_w, Dp(16), instance_));
    y += Dp(18);
    remember(CreateButton(hwnd_, L"从历史生成热词…", ctrl_x, y, Dp(150), Dp(24),
                          kIdSuggestHotwords, instance_));
    y += Dp(30);
    end_section(section);

    section = begin_section(L"润色设置");
    remember_label(CreateLabel(hwnd_, L"润色模型：", Dp(10), y + Dp(3), label_w, Dp(20), instance_));
    llm_base_edit_ = remember(CreateEdit(hwnd_, ctrl_x, y, half - Dp(4), Dp(24),
                                         kIdLlmBaseUrl, instance_, ES_AUTOHSCROLL));
    llm_model_edit_ = remember(CreateEdit(hwnd_, ctrl_x + half + Dp(4), y, half - Dp(4), Dp(24),
                                          kIdLlmModel, instance_, ES_AUTOHSCROLL));
    y += row_h + Dp(6);
    remember_label(CreateLabel(hwnd_, L"润色 Key：", Dp(10), y + Dp(3), label_w, Dp(20), instance_));
    llm_key_edit_ = remember(CreateEdit(hwnd_, ctrl_x, y, ctrl_w, Dp(24), kIdLlmApiKey,
                                        instance_, ES_PASSWORD));
    y += row_h + Dp(6);

    remember_label(CreateLabel(hwnd_, L"润色语言：", Dp(10), y + Dp(3), label_w, Dp(20), instance_));
    refine_lang_combo_ = remember(CreateCombo(hwnd_, ctrl_x, y, half - Dp(4), Dp(200),
                                              kIdRefineLangCombo, instance_));
    for (const wchar_t* label : kRefineLangLabels) {
        SendMessageW(refine_lang_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
    }
    y += row_h + Dp(6);

    remember_label(CreateLabel(hwnd_, L"润色档位：", Dp(10), y + Dp(3), label_w, Dp(20), instance_));
    polish_level_combo_ = remember(CreateCombo(hwnd_, ctrl_x, y, ctrl_w, Dp(200),
                                               kIdPolishLevelCombo, instance_));
    SendMessageW(polish_level_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"轻度清理（本地）"));
    SendMessageW(polish_level_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"标准润色（LLM）"));
    y += row_h + Dp(6);

    remember_label(CreateLabel(hwnd_, L"润色方式：", Dp(10), y + Dp(3), label_w, Dp(20), instance_));
    polish_mode_combo_ = remember(CreateCombo(hwnd_, ctrl_x, y, ctrl_w, Dp(200),
                                              kIdPolishModeCombo, instance_));
    SendMessageW(polish_mode_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"自动（按内容判断）"));
    SendMessageW(polish_mode_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"手动（使用上面的档位）"));
    y += row_h + Dp(6);
    end_section(section);

    section = begin_section(L"界面显示");
    remember_label(CreateLabel(hwnd_, L"悬浮窗字体：", Dp(10), y + Dp(3), label_w, Dp(20), instance_));
    ui_font_combo_ = remember(CreateCombo(hwnd_, ctrl_x, y, half - Dp(4), Dp(200),
                                          kIdUiFontCombo, instance_));
    ui_font_size_combo_ = remember(CreateCombo(hwnd_, ctrl_x + half + Dp(4), y, half - Dp(4),
                                               Dp(200), kIdUiFontSizeCombo, instance_));
    for (const wchar_t* face : kUiFontChoices) {
        SendMessageW(ui_font_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(face));
    }
    for (int pct : kUiFontScaleChoices) {
        const std::wstring label = L"字号 " + std::to_wstring(pct) + L"%";
        SendMessageW(ui_font_size_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }
    y += row_h + Dp(6);

    remember_label(CreateLabel(hwnd_, L"输入框大小：", Dp(10), y + Dp(3), label_w,
                               Dp(20), instance_));
    overlay_size_combo_ = remember(CreateCombo(hwnd_, ctrl_x, y, ctrl_w, Dp(200),
                                               kIdOverlaySizeCombo, instance_));
    for (int index = 0; index <= static_cast<int>(OverlaySize::kExtraLarge); ++index) {
        const auto size = static_cast<OverlaySize>(index);
        const std::wstring label = Utf16(OverlaySizeDisplayName(size)) + L" (" +
                                   std::to_wstring(OverlaySizeScalePercent(size)) + L"%)";
        SendMessageW(overlay_size_combo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(label.c_str()));
    }
    y += row_h + Dp(6);
    end_section(section);

    section = begin_section(L"输入与交互");
    auto make_sens_combo = [&](const wchar_t* label, UINT id) -> HWND {
        remember_label(CreateLabel(hwnd_, label, Dp(10), y + Dp(3), label_w, Dp(20), instance_));
        HWND c = remember(CreateCombo(hwnd_, ctrl_x, y, ctrl_w, Dp(200), id, instance_));
        for (int percent : kMouseSensitivityPercents) {
            const std::wstring l = std::to_wstring(percent) + L"%";
            SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(l.c_str()));
        }
        y += row_h + Dp(6);
        return c;
    };
    mouse_sensitivity_x_combo_ = make_sens_combo(L"水平灵敏度：", kIdMouseSensitivityXCombo);
    mouse_sensitivity_y_combo_ = make_sens_combo(L"垂直灵敏度：", kIdMouseSensitivityYCombo);

    remember_label(CreateLabel(hwnd_, L"音效音量：", Dp(10), y + Dp(3), label_w, Dp(20), instance_));
    audio_volume_combo_ = remember(CreateCombo(hwnd_, ctrl_x, y, ctrl_w, Dp(200),
                                               kIdAudioVolumeCombo, instance_));
    for (int pct : kAudioCueVolumePercents) {
        const std::wstring l = pct == 0 ? L"静音 (0%)" : (std::to_wstring(pct) + L"%");
        SendMessageW(audio_volume_combo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(l.c_str()));
    }
    y += row_h + Dp(6);

    remember(CreateButton(hwnd_, L"按键手势…", ctrl_x, y, Dp(150), Dp(24),
                          kIdButtonGestures, instance_));
    y += row_h + Dp(6);
    end_section(section);

    section = begin_section(L"Agent 提醒");
    remember_label(CreateLabel(hwnd_, L"Agent 提醒：", Dp(10), y + Dp(3), label_w, Dp(20), instance_));
    agent_alerts_check_ = remember(CreateButton(hwnd_, L"启用 Agent 提醒", ctrl_x, y,
                                                Dp(180), Dp(22), kIdAgentAlertsCheck,
                                                instance_, BS_AUTOCHECKBOX));
    agent_alerts_port_edit_ = remember(CreateEdit(hwnd_, ctrl_x + Dp(190), y,
                                                  Dp(80), Dp(24), kIdAgentAlertsPort,
                                                  instance_, ES_NUMBER));
    SendMessageW(agent_alerts_port_edit_, EM_SETCUEBANNER, TRUE,
                 reinterpret_cast<LPARAM>(L"端口 17860"));
    agent_scan_button_ = remember(CreateButton(hwnd_, L"扫描本机 Agent…", ctrl_x + Dp(280), y,
                                               Dp(150), Dp(24), kIdAgentScan, instance_));
    y += row_h + Dp(6);
    end_section(section);

    section = begin_section(L"调试与日志");
    remember_label(CreateLabel(hwnd_, L"调试：", Dp(10), y + Dp(3), label_w,
                               Dp(20), instance_));
    debug_audio_check_ = remember(CreateButton(hwnd_, L"保存调试音频文件", ctrl_x, y,
                                               ctrl_w, Dp(22), kIdDebugAudio, instance_,
                                               BS_AUTOCHECKBOX));
    y += row_h + Dp(6);

    remember_label(CreateLabel(hwnd_, L"音频文件夹：", Dp(10), y + Dp(3), label_w,
                               Dp(20), instance_));
    debug_dir_edit_ = remember(CreateEdit(hwnd_, ctrl_x, y, ctrl_w - Dp(80),
                                          Dp(24), kIdDebugDirEdit, instance_, ES_READONLY));
    remember(CreateButton(hwnd_, L"浏览…", ctrl_x + ctrl_w - Dp(75), y,
                          Dp(75), Dp(24), kIdChooseDir, instance_));
    y += row_h + Dp(6);

    remember(CreateButton(hwnd_, L"查看设备日志…", ctrl_x, y, Dp(150), Dp(24),
                          kIdViewDeviceLog, instance_));
    remember(CreateButton(hwnd_, L"打开配置文件夹", ctrl_x + Dp(160), y, Dp(140), Dp(24),
                          kIdOpenConfigFolder, instance_));
    y += row_h + Dp(6);
    end_section(section);

    const int btn_w = Dp(80);
    const int btn_h = Dp(30);
    remember(CreateButton(hwnd_, L"保存", Dp(kClientWidth - 200), y, btn_w, btn_h,
                          kIdSave, instance_));
    remember(CreateButton(hwnd_, L"取消", Dp(kClientWidth - 105), y, btn_w, btn_h,
                          kIdCancel, instance_));

    for (HWND control : all_controls_) {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
}

void SettingsDialog::LoadConfigIntoControls() {
    SendMessageW(provider_combo_, CB_SETCURSEL, static_cast<WPARAM>(config_.asr_provider), 0);
    SetWindowTextW(api_key_edit_, Utf16(config_.ActiveApiKey()).c_str());
    SendMessageW(agent_alerts_check_, BM_SETCHECK,
                 config_.agent_alerts_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SetWindowTextW(agent_alerts_port_edit_, std::to_wstring(config_.agent_alerts_port).c_str());

    SetWindowTextW(hotwords_edit_, Utf16(JoinHotwords(config_.asr_hotwords)).c_str());
    SetWindowTextW(llm_base_edit_, Utf16(config_.llm_base_url).c_str());
    SetWindowTextW(llm_model_edit_, Utf16(config_.llm_model).c_str());
    SetWindowTextW(llm_key_edit_, Utf16(config_.llm_api_key).c_str());
    {
        int fsel = 0;
        for (int i = 0; i < static_cast<int>(std::size(kUiFontChoices)); ++i) {
            if (Utf8(std::wstring(kUiFontChoices[i])) == config_.ui_font_family) { fsel = i; break; }
        }
        int lsel = 0;
        for (int i = 0; i < static_cast<int>(std::size(kRefineLangCodes)); ++i) {
            if (config_.refine_language == kRefineLangCodes[i]) { lsel = i; break; }
        }
        SendMessageW(refine_lang_combo_, CB_SETCURSEL, static_cast<WPARAM>(lsel), 0);
        SendMessageW(polish_level_combo_, CB_SETCURSEL,
                     static_cast<WPARAM>(config_.polish_level == PolishLevel::kLight ? 0 : 1), 0);
        SendMessageW(polish_mode_combo_, CB_SETCURSEL,
                     static_cast<WPARAM>(config_.polish_mode == PolishMode::kAuto ? 0 : 1), 0);
        SendMessageW(ui_font_combo_, CB_SETCURSEL, static_cast<WPARAM>(fsel), 0);
        int ssel = 2;
        for (int i = 0; i < static_cast<int>(std::size(kUiFontScaleChoices)); ++i) {
            if (kUiFontScaleChoices[i] == config_.ui_font_scale_percent) { ssel = i; break; }
        }
        SendMessageW(ui_font_size_combo_, CB_SETCURSEL, static_cast<WPARAM>(ssel), 0);
    }

    SendMessageW(overlay_size_combo_, CB_SETCURSEL, static_cast<WPARAM>(config_.overlay_size), 0);

    {
        auto set_sel = [&](HWND combo, int percent) {
            int sel = 2;
            for (int i = 0; i < static_cast<int>(std::size(kMouseSensitivityPercents)); ++i) {
                if (kMouseSensitivityPercents[i] == percent) { sel = i; break; }
            }
            SendMessageW(combo, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
        };
        set_sel(mouse_sensitivity_x_combo_, config_.mouse_sensitivity_x_percent);
        set_sel(mouse_sensitivity_y_combo_, config_.mouse_sensitivity_y_percent);
    }

    {
        int sel = 0;
        for (int i = 0; i < static_cast<int>(std::size(kAudioCueVolumePercents)); ++i) {
            if (kAudioCueVolumePercents[i] == config_.audio_cue_volume_percent) { sel = i; break; }
        }
        SendMessageW(audio_volume_combo_, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
    }

    SendMessageW(debug_audio_check_, BM_SETCHECK, config_.debug_audio_cache ? BST_CHECKED : BST_UNCHECKED, 0);
    SetWindowTextW(debug_dir_edit_, config_.debug_audio_directory.c_str());

    UpdateProviderVisibility();
}

void SettingsDialog::SaveSettings() {
    config_.SetActiveApiKey(Utf8(GetWindowText(api_key_edit_)));
    AppConfig updated = AppConfig::Load();
    updated.asr_provider = config_.asr_provider;
    updated.voicestick_api_key = config_.voicestick_api_key;
    updated.openai_api_key = config_.openai_api_key;
    updated.asr_hotwords = ParseHotwordList(Utf8(GetWindowText(hotwords_edit_)));
    {
        const auto llm_base = Utf8(GetWindowText(llm_base_edit_));
        if (!llm_base.empty()) updated.llm_base_url = llm_base;
        const auto llm_model = Utf8(GetWindowText(llm_model_edit_));
        if (!llm_model.empty()) updated.llm_model = llm_model;
        updated.llm_api_key = Utf8(GetWindowText(llm_key_edit_));
    }
    {
        const auto fsel = SendMessageW(ui_font_combo_, CB_GETCURSEL, 0, 0);
        if (fsel >= 0 && fsel < static_cast<LPARAM>(std::size(kUiFontChoices))) {
            updated.ui_font_family = Utf8(std::wstring(kUiFontChoices[fsel]));
        }
        const auto lsel = SendMessageW(refine_lang_combo_, CB_GETCURSEL, 0, 0);
        if (lsel >= 0 && lsel < static_cast<LPARAM>(std::size(kRefineLangCodes))) {
            updated.refine_language = kRefineLangCodes[lsel];
        }
        const auto plsel = SendMessageW(polish_level_combo_, CB_GETCURSEL, 0, 0);
        updated.polish_level = plsel == 0 ? PolishLevel::kLight : PolishLevel::kStandard;
        const auto pmsel = SendMessageW(polish_mode_combo_, CB_GETCURSEL, 0, 0);
        updated.polish_mode = pmsel == 0 ? PolishMode::kAuto : PolishMode::kManual;
        const auto ssel = SendMessageW(ui_font_size_combo_, CB_GETCURSEL, 0, 0);
        if (ssel >= 0 && ssel < static_cast<LPARAM>(std::size(kUiFontScaleChoices))) {
            updated.ui_font_scale_percent = kUiFontScaleChoices[ssel];
        }
    }
    updated.button_gestures = config_.button_gestures;
    updated.tilt_gestures = config_.tilt_gestures;

    const auto overlay_size = SendMessageW(overlay_size_combo_, CB_GETCURSEL, 0, 0);
    if (overlay_size >= 0 && overlay_size <= static_cast<LPARAM>(OverlaySize::kExtraLarge)) {
        updated.overlay_size = static_cast<OverlaySize>(overlay_size);
    }

    const auto sens_x = SendMessageW(mouse_sensitivity_x_combo_, CB_GETCURSEL, 0, 0);
    if (sens_x >= 0 && sens_x < static_cast<LPARAM>(std::size(kMouseSensitivityPercents))) {
        updated.mouse_sensitivity_x_percent = kMouseSensitivityPercents[sens_x];
    }
    const auto sens_y = SendMessageW(mouse_sensitivity_y_combo_, CB_GETCURSEL, 0, 0);
    if (sens_y >= 0 && sens_y < static_cast<LPARAM>(std::size(kMouseSensitivityPercents))) {
        updated.mouse_sensitivity_y_percent = kMouseSensitivityPercents[sens_y];
    }
    const auto vol_sel = SendMessageW(audio_volume_combo_, CB_GETCURSEL, 0, 0);
    if (vol_sel >= 0 && vol_sel < static_cast<LPARAM>(std::size(kAudioCueVolumePercents))) {
        updated.audio_cue_volume_percent = kAudioCueVolumePercents[vol_sel];
    }

    updated.agent_alerts_enabled =
        SendMessageW(agent_alerts_check_, BM_GETCHECK, 0, 0) == BST_CHECKED;
    {
        wchar_t port_text[32] = {};
        GetWindowTextW(agent_alerts_port_edit_, port_text, 32);
        int port = _wtoi(port_text);
        if (port >= 1024 && port <= 65535) updated.agent_alerts_port = port;
    }
    updated.agent_notify_agents = config_.agent_notify_agents;

    updated.debug_audio_cache = SendMessageW(debug_audio_check_, BM_GETCHECK, 0, 0) == BST_CHECKED;

    auto dir = GetWindowText(debug_dir_edit_);
    if (!dir.empty()) updated.debug_audio_directory = dir;

    try {
        updated.Save();
    } catch (const std::exception& error) {
        MessageBoxW(hwnd_, Utf16(error.what()).c_str(), L"无法保存设置", MB_ICONERROR | MB_OK);
        return;
    }
    config_ = std::move(updated);
    EndDialog(hwnd_, IDOK);
    if (on_config_changed) on_config_changed(config_);
}

void SettingsDialog::ScanLocalAgents() {
    const auto agents = DetectLocalAgents();
    if (agents.empty()) {
        MessageBoxW(hwnd_, L"未在本机发现 Claude Desktop、Claude Code、DeepSeek Harness、UMACode 或 ChatGPT（含 Codex）。",
                    L"扫描 Agent", MB_OK | MB_ICONINFORMATION);
        return;
    }
    int added = 0;
    for (const auto& agent : agents) {
        if (std::find(config_.agent_notify_agents.begin(), config_.agent_notify_agents.end(),
                      agent.id) != config_.agent_notify_agents.end()) {
            continue;
        }
        std::wstring message = L"发现 " + agent.name + L"\n\n" + agent.path +
                               L"\n\n是否为它添加完成通知？\nUMACode 和 ChatGPT（含 Codex）会在本机读取新增会话事件，仅发送应用名和完成提示。";
        if (MessageBoxW(hwnd_, message.c_str(), L"扫描 Agent",
                        MB_YESNO | MB_ICONQUESTION) == IDYES) {
            config_.agent_notify_agents.push_back(agent.id);
            ++added;
        }
    }
    MessageBoxW(hwnd_, (L"扫描完成，已添加 " + std::to_wstring(added) + L" 个 Agent。").c_str(),
                L"扫描 Agent", MB_OK | MB_ICONINFORMATION);
}

void SettingsDialog::ShowButtonGestures() {
    ButtonGestureDialog dialog(instance_, hwnd_, config_.button_gestures, config_.tilt_gestures);
    dialog.on_saved = [this](ButtonGestureConfig gestures, TiltGestureConfig tilt) {
        config_.button_gestures = gestures;
        config_.tilt_gestures = tilt;
    };
    dialog.Show();
}

void SettingsDialog::UpdateProviderVisibility() {
    const bool is_cloud = config_.asr_provider == AsrProvider::kVoiceStickCloud;
    const bool api_key_empty = GetWindowText(api_key_edit_).empty();
    const bool show_trial_button = is_cloud && api_key_empty;
    ShowWindow(apply_trial_button_, show_trial_button ? SW_SHOW : SW_HIDE);
    if (api_key_edit_) {
        const int ctrl_w = Dp(kClientWidth - 170);
        const int apply_btn_w = Dp(102);
        const int api_key_w = show_trial_button ? ctrl_w - apply_btn_w - Dp(8) : ctrl_w;
        SetWindowPos(api_key_edit_, nullptr, 0, 0, api_key_w, Dp(24),
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void SettingsDialog::ApplyTrialApiKey() {
    if (config_.asr_provider != AsrProvider::kVoiceStickCloud) return;

    EnableWindow(apply_trial_button_, FALSE);
    SetWindowTextW(apply_trial_button_, L"正在领取…");
    UpdateWindow(apply_trial_button_);

    const std::string device_id = config_.paired_device_ids.empty()
                                      ? std::string()
                                      : config_.paired_device_ids.front();
    auto result = ApplyVoiceStickCloudTrialApiKey(config_.voicestick_cloud_url, device_id);

    SetWindowTextW(apply_trial_button_, L"领取试用");
    EnableWindow(apply_trial_button_, TRUE);

    if (!result.api_key.empty()) {
        SetWindowTextW(api_key_edit_, Utf16(result.api_key).c_str());
        UpdateProviderVisibility();
        return;
    }

    if (!result.url.empty()) {
        const auto wide_url = Utf16(result.url);
        auto* shell_result = ShellExecuteW(hwnd_, L"open", wide_url.c_str(),
                                           nullptr, nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(shell_result) <= 32) {
            MessageBoxW(hwnd_, L"无法打开 VoiceStick 云端注册页面。",
                        L"无法领取试用激活码", MB_ICONERROR | MB_OK);
        }
        UpdateProviderVisibility();
        return;
    }

    MessageBoxW(hwnd_, Utf16(result.error.empty()
                             ? "无法领取试用激活码。"
                             : result.error).c_str(),
                L"无法领取试用激活码", MB_ICONERROR | MB_OK);
    UpdateProviderVisibility();
}

void SettingsDialog::ChooseDebugDirectory() {
    IFileDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL,
                                IID_IFileDialog, reinterpret_cast<void**>(&dialog)))) {
        return;
    }
    dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);

    auto current_dir = GetWindowText(debug_dir_edit_);
    if (!current_dir.empty()) {
        IShellItem* folder = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(current_dir.c_str(), nullptr,
                                                  IID_IShellItem, reinterpret_cast<void**>(&folder)))) {
            dialog->SetFolder(folder);
            folder->Release();
        }
    }

    if (SUCCEEDED(dialog->Show(hwnd_))) {
        IShellItem* result = nullptr;
        if (SUCCEEDED(dialog->GetResult(&result))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                SetWindowTextW(debug_dir_edit_, path);
                CoTaskMemFree(path);
            }
            result->Release();
        }
    }
    dialog->Release();
}

bool SettingsDialog::IsLabelControl(HWND control) const {
    return std::find(label_controls_.begin(), label_controls_.end(), control) !=
           label_controls_.end();
}

int SettingsDialog::Dp(int px) const {
    return voicestick::ScalePx(px, dpi_);
}

ButtonGestureDialog::ButtonGestureDialog(HINSTANCE instance, HWND parent,
                                         ButtonGestureConfig gestures, TiltGestureConfig tilt)
    : instance_(instance), parent_(parent), gestures_(gestures), tilt_(tilt) {}

ButtonGestureDialog::~ButtonGestureDialog() {
    if (hwnd_) DestroyWindow(hwnd_);
    if (ui_font_) {
        DeleteObject(ui_font_);
        ui_font_ = nullptr;
    }
}

void ButtonGestureDialog::Show() {
    DialogBoxIndirectParamW(instance_, BuildDialogTemplate(), parent_,
                            ButtonGestureDialog::DialogProc,
                            reinterpret_cast<LPARAM>(this));
}

INT_PTR CALLBACK ButtonGestureDialog::DialogProc(HWND hwnd, UINT message, WPARAM w_param,
                                                  LPARAM l_param) {
    auto* dialog = reinterpret_cast<ButtonGestureDialog*>(
        GetWindowLongPtrW(hwnd, DWLP_USER));
    if (message == WM_INITDIALOG) {
        dialog = reinterpret_cast<ButtonGestureDialog*>(l_param);
        SetWindowLongPtrW(hwnd, DWLP_USER, reinterpret_cast<LONG_PTR>(dialog));
        dialog->hwnd_ = hwnd;
        dialog->dpi_ = GetDpiForHwnd(hwnd);
        ApplyDarkTitleBar(hwnd);
        dialog->RebuildUi();

        RECT window_rect{};
        GetWindowRect(hwnd, &window_rect);
        const int window_width = window_rect.right - window_rect.left;
        const int window_height = window_rect.bottom - window_rect.top;
        RECT work_area = GetWorkAreaForWindow(hwnd);
        const int x = work_area.left + ((work_area.right - work_area.left) - window_width) / 2;
        const int y = work_area.top + ((work_area.bottom - work_area.top) - window_height) / 2;
        SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        return TRUE;
    }
    return dialog ? dialog->HandleMessage(message, w_param, l_param) : FALSE;
}

INT_PTR ButtonGestureDialog::HandleMessage(UINT message, WPARAM w_param, LPARAM l_param) {
    switch (message) {
    case WM_COMMAND:
        switch (LOWORD(w_param)) {
        case kIdSave:
            SaveSettings();
            return TRUE;
        case kIdCancel:
            EndDialog(hwnd_, IDCANCEL);
            return TRUE;
        }
        break;
    case WM_CLOSE:
        EndDialog(hwnd_, IDCANCEL);
        return TRUE;
    case WM_DPICHANGED: {
        const UINT new_dpi = HIWORD(w_param);
        if (new_dpi != 0 && new_dpi != dpi_) {
            dpi_ = new_dpi;
            auto* rect = reinterpret_cast<const RECT*>(l_param);
            SetWindowPos(hwnd_, nullptr, rect->left, rect->top,
                         rect->right - rect->left, rect->bottom - rect->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            RebuildUi();
        }
        return TRUE;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORBTN:
        return HandleClientThemeCtlColor(message, w_param, l_param);
    case WM_ERASEBKGND:
        return HandleClientThemeErase(hwnd_, w_param);
    case WM_DESTROY:
        hwnd_ = nullptr;
        primary_combos_[0] = primary_combos_[1] = primary_combos_[2] = primary_combos_[3] = nullptr;
        secondary_combos_[0] = secondary_combos_[1] = secondary_combos_[2] = secondary_combos_[3] = nullptr;
        all_controls_.clear();
        label_controls_.clear();
        return TRUE;
    default:
        break;
    }
    return FALSE;
}

LPCDLGTEMPLATE ButtonGestureDialog::BuildDialogTemplate() {
    dialog_template_.clear();
    AlignDialogData(&dialog_template_, 4);

    DLGTEMPLATE dialog_template{};
    dialog_template.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_SETFONT;
    dialog_template.dwExtendedStyle = WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE;
    dialog_template.cdit = 0;
    dialog_template.cx = 300;
    dialog_template.cy = 150;

    AppendDialogData(&dialog_template_, &dialog_template, sizeof(dialog_template));
    AppendDialogWord(&dialog_template_, 0);
    AppendDialogWord(&dialog_template_, 0);
    AppendDialogWideString(&dialog_template_, L"按键手势");
    AppendDialogWord(&dialog_template_, 9);
    AppendDialogWideString(&dialog_template_, L"Microsoft YaHei UI");
    return reinterpret_cast<LPCDLGTEMPLATE>(dialog_template_.data());
}

void ButtonGestureDialog::RebuildUi() {
    DestroyControls();

    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_STYLE));
    const DWORD ex_style = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_EXSTYLE));
    RECT desired{0, 0, Dp(kClientWidth), Dp(kClientHeight)};
    AdjustWindowRectExForDpi(&desired, style, FALSE, ex_style, dpi_);
    SetWindowPos(hwnd_, nullptr, 0, 0, desired.right - desired.left,
                 desired.bottom - desired.top, SWP_NOMOVE | SWP_NOZORDER);

    BuildControls();
    LoadConfigIntoControls();
}

void ButtonGestureDialog::DestroyControls() {
    for (HWND control : all_controls_) {
        if (control && IsWindow(control)) DestroyWindow(control);
    }
    all_controls_.clear();
    label_controls_.clear();
    for (auto& combo : primary_combos_) combo = nullptr;
    for (auto& combo : secondary_combos_) combo = nullptr;
    for (auto& combo : tilt_combos_) combo = nullptr;
    tilt_enable_ = nullptr;
    if (ui_font_) {
        DeleteObject(ui_font_);
        ui_font_ = nullptr;
    }
}

void ButtonGestureDialog::BuildControls() {
    ui_font_ = CreateUiFont(dpi_);
    const HFONT font = ui_font_;

    auto remember = [&](HWND control) {
        if (control) all_controls_.push_back(control);
        return control;
    };
    auto remember_label = [&](HWND control) {
        if (control) label_controls_.push_back(control);
        return remember(control);
    };

    const int label_w = Dp(150);
    const int primary_x = Dp(190);
    const int secondary_x = Dp(430);
    const int combo_w = Dp(215);
    const int row_h = Dp(36);
    int y = Dp(20);

    remember_label(CreateLeftLabel(hwnd_, L"手势", Dp(20), y, label_w, Dp(20), instance_));
    remember_label(CreateLeftLabel(hwnd_, L"主按键（正面）", primary_x, y, combo_w,
                                   Dp(20), instance_));
    remember_label(CreateLeftLabel(hwnd_, L"副按键（侧面）", secondary_x, y, combo_w,
                                   Dp(20), instance_));
    y += Dp(28);

    const wchar_t* row_labels[] = {L"单击", L"双击", L"三击", L"长按"};
    const UINT primary_ids[] = {kIdPrimarySingle, kIdPrimaryDouble, kIdPrimaryTriple, kIdPrimaryLong};
    const UINT secondary_ids[] = {kIdSecondarySingle, kIdSecondaryDouble, kIdSecondaryTriple,
                                  kIdSecondaryLong};
    for (int index = 0; index < 4; ++index) {
        remember_label(CreateLeftLabel(hwnd_, row_labels[index], Dp(20), y + Dp(3), label_w,
                                       Dp(20), instance_));
        auto make_fixed = [&](int x, const wchar_t* text) {
            remember_label(CreateLeftLabel(hwnd_, text, x, y + Dp(6), combo_w, Dp(20), instance_));
        };
        auto make_combo = [&](int x, UINT id) -> HWND {
            HWND c = remember(CreateCombo(hwnd_, x, y, combo_w, Dp(200), id, instance_));
            FillActionCombo(c);
            return c;
        };
        if (index == 0) {
            make_fixed(primary_x, L"开始 / 停止录音（固定）");
            secondary_combos_[index] = make_combo(secondary_x, secondary_ids[index]);
        } else if (index == 1) {
            /* Primary double-click = left double-click while in mouse mode. */
            make_fixed(primary_x, L"鼠标模式：左键双击（固定）");
            secondary_combos_[index] = make_combo(secondary_x, secondary_ids[index]);
        } else if (index == 2) {
            /* Primary triple-click toggles the mouse-like focus mode. */
            make_fixed(primary_x, L"鼠标模式切换（固定）");
            make_fixed(secondary_x, L"暂不支持");
        } else if (index == 3) {
            make_fixed(primary_x, L"取消 / 恢复上次输入（固定）");
            secondary_combos_[index] = make_combo(secondary_x, secondary_ids[index]);
        } else {
            primary_combos_[index] = make_combo(primary_x, primary_ids[index]);
            secondary_combos_[index] = make_combo(secondary_x, secondary_ids[index]);
        }
        y += row_h;
    }

    y += Dp(6);
    remember_label(CreateLeftLabel(hwnd_,
        L"注：主键单击/三击/长按固定（录音、鼠标模式切换、取消/恢复）；双击=鼠标左键双击（仅鼠标模式）；",
        Dp(20), y, Dp(kClientWidth - 40), Dp(18), instance_));
    y += Dp(20);
    remember_label(CreateLeftLabel(hwnd_,
        L"其余按钮手势（侧键单击/双击/长按）可在此设置；侧键三击暂不支持。",
        Dp(20), y, Dp(kClientWidth - 40), Dp(18), instance_));
    y += Dp(24);

    /* ---- Tilt ("attitude") control ---- */
    remember_label(CreateLeftLabel(hwnd_, L"姿态控制（6 轴倾斜触发）", Dp(20), y,
                                   Dp(kClientWidth - 40), Dp(20), instance_));
    y += Dp(24);
    tilt_enable_ = remember(CreateWindowExW(
        0, L"BUTTON", L"启用姿态控制（默认关闭；开启后持续采样 IMU，较耗电）",
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, Dp(20), y, Dp(kClientWidth - 40), Dp(22),
        hwnd_, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(kIdTiltEnable)), instance_, nullptr));
    if (tilt_enable_) SendMessageW(tilt_enable_, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    y += Dp(28);
    const wchar_t* tilt_labels[] = {L"左倾", L"右倾", L"前倾", L"后倾"};
    const UINT tilt_ids[] = {kIdTiltLeft, kIdTiltRight, kIdTiltForward, kIdTiltBack};
    for (int index = 0; index < 4; ++index) {
        remember_label(CreateLeftLabel(hwnd_, tilt_labels[index], Dp(20), y + Dp(3), label_w,
                                       Dp(20), instance_));
        tilt_combos_[index] = remember(CreateCombo(hwnd_, Dp(190), y, combo_w, Dp(200),
                                                   tilt_ids[index], instance_));
        FillActionCombo(tilt_combos_[index]);
        y += row_h;
    }
    y += Dp(16);

    const int btn_w = Dp(90);
    const int btn_h = Dp(30);
    remember(CreateButton(hwnd_, L"保存", Dp(kClientWidth - 210), y, btn_w, btn_h,
                          kIdSave, instance_));
    remember(CreateButton(hwnd_, L"取消", Dp(kClientWidth - 110), y, btn_w, btn_h,
                          kIdCancel, instance_));

    for (HWND control : all_controls_) {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
}

void ButtonGestureDialog::LoadConfigIntoControls() {
    /* Primary single/long are fixed (no combo). Only load the editable combos. */
    if (primary_combos_[1]) {
        SendMessageW(primary_combos_[1], CB_SETCURSEL,
                     static_cast<WPARAM>(ComboIndexForAction(gestures_.primary_double)), 0);
    }
    if (primary_combos_[2]) {
        SendMessageW(primary_combos_[2], CB_SETCURSEL,
                     static_cast<WPARAM>(ComboIndexForAction(gestures_.primary_triple)), 0);
    }
    const ButtonAction secondary_actions[] = {
        gestures_.secondary_single, gestures_.secondary_double,
        gestures_.secondary_triple, gestures_.secondary_long,
    };
    for (int index = 0; index < 4; ++index) {
        if (secondary_combos_[index]) {
            SendMessageW(secondary_combos_[index], CB_SETCURSEL,
                         static_cast<WPARAM>(ComboIndexForAction(secondary_actions[index])), 0);
        }
    }
    if (tilt_enable_) {
        SendMessageW(tilt_enable_, BM_SETCHECK, tilt_.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    const ButtonAction tilt_actions[] = {tilt_.left, tilt_.right, tilt_.forward, tilt_.back};
    for (int index = 0; index < 4; ++index) {
        if (tilt_combos_[index]) {
            SendMessageW(tilt_combos_[index], CB_SETCURSEL,
                         static_cast<WPARAM>(ComboIndexForAction(tilt_actions[index])), 0);
        }
    }
}

void ButtonGestureDialog::SaveSettings() {
    /* Primary single/long are firmware-fixed; leave them unchanged. */
    if (primary_combos_[1]) gestures_.primary_double = ActionFromCombo(primary_combos_[1]);
    if (primary_combos_[2]) gestures_.primary_triple = ActionFromCombo(primary_combos_[2]);
    if (secondary_combos_[0]) gestures_.secondary_single = ActionFromCombo(secondary_combos_[0]);
    if (secondary_combos_[1]) gestures_.secondary_double = ActionFromCombo(secondary_combos_[1]);
    if (secondary_combos_[2]) gestures_.secondary_triple = ActionFromCombo(secondary_combos_[2]);
    if (secondary_combos_[3]) gestures_.secondary_long = ActionFromCombo(secondary_combos_[3]);
    if (tilt_enable_) {
        tilt_.enabled = SendMessageW(tilt_enable_, BM_GETCHECK, 0, 0) == BST_CHECKED;
    }
    if (tilt_combos_[0]) tilt_.left = ActionFromCombo(tilt_combos_[0]);
    if (tilt_combos_[1]) tilt_.right = ActionFromCombo(tilt_combos_[1]);
    if (tilt_combos_[2]) tilt_.forward = ActionFromCombo(tilt_combos_[2]);
    if (tilt_combos_[3]) tilt_.back = ActionFromCombo(tilt_combos_[3]);
    EndDialog(hwnd_, IDOK);
    if (on_saved) on_saved(gestures_, tilt_);
}

bool ButtonGestureDialog::IsLabelControl(HWND control) const {
    return std::find(label_controls_.begin(), label_controls_.end(), control) !=
           label_controls_.end();
}

int ButtonGestureDialog::Dp(int px) const {
    return voicestick::ScalePx(px, dpi_);
}

} // namespace voicestick
