#include "input_injector_win.h"

#include "log.h"

#include <timeapi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

namespace voicestick {

namespace {

INPUT Key(WORD key, DWORD flags = 0) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = key;
    input.ki.dwFlags = flags;
    return input;
}

HWND FocusedControl(HWND window) {
    const auto thread = GetWindowThreadProcessId(window, nullptr);
    GUITHREADINFO info{sizeof(info)};
    if (!thread || !GetGUIThreadInfo(thread, &info)) return nullptr;
    const HWND focus = info.hwndFocus;
    return focus && GetAncestor(focus, GA_ROOT) == window ? focus : nullptr;
}

/* Temporary click-through frame drawn around the newly focused input field, so
 * the user can see where "find / switch input field" moved the caret. */
constexpr wchar_t kInputHighlightClass[] = L"VoiceStickInputHighlight";
constexpr COLORREF kInputHighlightKey = RGB(255, 0, 255);
constexpr COLORREF kInputHighlightBorder = RGB(40, 150, 255);

LRESULT CALLBACK InputHighlightProc(HWND hwnd, UINT message, WPARAM w_param, LPARAM l_param) {
    switch (message) {
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        HBRUSH key = CreateSolidBrush(kInputHighlightKey);
        FillRect(dc, &rc, key);
        DeleteObject(key);
        HPEN pen = CreatePen(PS_SOLID, 3, kInputHighlightBorder);
        HGDIOBJ old_pen = SelectObject(dc, pen);
        HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, 2, 2, rc.right - 2, rc.bottom - 2);
        SelectObject(dc, old_brush);
        SelectObject(dc, old_pen);
        DeleteObject(pen);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_TIMER:
        KillTimer(hwnd, static_cast<UINT_PTR>(w_param));
        ShowWindow(hwnd, SW_HIDE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    default:
        break;
    }
    return DefWindowProcW(hwnd, message, w_param, l_param);
}

void ShowFieldHighlight(const RECT& bounds) {
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    if (width <= 0 || height <= 0) return;

    static HWND highlight = nullptr;
    if (!highlight) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = InputHighlightProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kInputHighlightClass;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        RegisterClassExW(&wc);
        highlight = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
            kInputHighlightClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
        if (!highlight) return;
        SetLayeredWindowAttributes(highlight, kInputHighlightKey, 0, LWA_COLORKEY);
    }
    const int pad = 4;
    SetWindowPos(highlight, HWND_TOPMOST, bounds.left - pad, bounds.top - pad,
                 width + pad * 2, height + pad * 2, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(highlight, nullptr, TRUE);
    SetTimer(highlight, 1, 900, nullptr);
}

std::wstring LowerWide(std::wstring value) {
    if (!value.empty()) CharLowerBuffW(value.data(), static_cast<DWORD>(value.size()));
    return value;
}

std::wstring ProcessImageBaseName(DWORD pid) {
    if (pid == 0) return {};
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    wchar_t path[MAX_PATH]{};
    DWORD size = static_cast<DWORD>(std::size(path));
    std::wstring name;
    if (QueryFullProcessImageNameW(process, 0, path, &size)) {
        std::wstring full(path, size);
        const auto slash = full.find_last_of(L"\\/");
        name = (slash == std::wstring::npos) ? full : full.substr(slash + 1);
    }
    CloseHandle(process);
    return LowerWide(name);
}

bool IsClaudeDesktopWindow(HWND hwnd, DWORD pid) {
    const std::wstring exe = ProcessImageBaseName(pid);
    if (exe == L"claude.exe" || exe.find(L"claude") != std::wstring::npos) {
        return true;
    }
    wchar_t title[256]{};
    GetWindowTextW(hwnd, title, static_cast<int>(std::size(title)));
    return LowerWide(title).find(L"claude") != std::wstring::npos;
}

std::string Utf8FromWide(const std::wstring& wide) {
    if (wide.empty()) return {};
    const int need = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()),
                                         nullptr, 0, nullptr, nullptr);
    if (need <= 0) return {};
    std::string result(static_cast<std::size_t>(need), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), result.data(), need,
                        nullptr, nullptr);
    return result;
}

std::string AppPathForWindow(HWND window) {
    DWORD pid = 0;
    if (!window || !GetWindowThreadProcessId(window, &pid) || pid == GetCurrentProcessId()) return {};
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    wchar_t path[32768]{};
    DWORD size = static_cast<DWORD>(std::size(path));
    std::string result;
    if (QueryFullProcessImageNameW(process, 0, path, &size)) {
        result = Utf8FromWide(std::wstring(path, size));
    }
    CloseHandle(process);
    return result;
}

} // namespace

bool InputInjectorWin::Paste(const std::string& text, bool press_enter) {
    const auto target = target_;
    // Without an identifiable focused control/element the Ctrl+V would land
    // nowhere yet still look like success, silently dropping the draft. Treat it
    // as failure so the caller can keep the text and offer the retry prompt.
    if (!target.window || (!target.field && !target.control)) return false;
    return PasteTo(target, text, press_enter, FocusPolicy::kWindow);
}

bool InputInjectorWin::FocusNextInputField() {
    IUIAutomation* automation = Automation();
    if (!automation) return false;

    HWND window = GetForegroundWindow();
    DWORD pid = 0;
    if (!window || !GetWindowThreadProcessId(window, &pid) || pid == GetCurrentProcessId()) {
        window = last_external_.window;  // our overlay is foreground; use last external
    }
    if (!window) return false;

    /* Make sure the target window is foreground before walking UIA; otherwise
     * some apps return incomplete/empty trees. */
    if (GetForegroundWindow() != window) {
        SetForegroundWindow(window);
        Sleep(30);
    }

    Microsoft::WRL::ComPtr<IUIAutomationElement> root;
    if (FAILED(automation->ElementFromHandle(window, &root)) || !root) return false;

    /* Match Edit controls first. Browser and Electron apps expose their text
     * inputs as Document elements instead, so a second pass accepts those too --
     * but every candidate still has to be enabled, writable and focusable, which
     * filters out page containers that are not real inputs. */
    auto collect = [&](long control_type) {
        VARIANT type_value{};
        type_value.vt = VT_I4;
        type_value.lVal = control_type;
        Microsoft::WRL::ComPtr<IUIAutomationCondition> condition;
        if (FAILED(automation->CreatePropertyCondition(UIA_ControlTypePropertyId, type_value,
                                                       &condition)) ||
            !condition) {
            return Microsoft::WRL::ComPtr<IUIAutomationElementArray>{};
        }
        Microsoft::WRL::ComPtr<IUIAutomationElementArray> array;
        for (int attempt = 0; attempt < 3; ++attempt) {
            array.Reset();
            if (SUCCEEDED(root->FindAll(TreeScope_Descendants, condition.Get(), &array)) && array) {
                int length = 0;
                array->get_Length(&length);
                if (length > 0) break;
            }
            Sleep(20);
        }
        return array;
    };

    Microsoft::WRL::ComPtr<IUIAutomationElementArray> found = collect(UIA_EditControlTypeId);
    int count = 0;
    if (found) found->get_Length(&count);
    if (count == 0) {
        found = collect(UIA_DocumentControlTypeId);
        if (found) found->get_Length(&count);
    }

    std::vector<Microsoft::WRL::ComPtr<IUIAutomationElement>> fields;
    for (int i = 0; i < count; ++i) {
        Microsoft::WRL::ComPtr<IUIAutomationElement> element;
        if (FAILED(found->GetElement(i, &element)) || !element) continue;
        BOOL enabled = FALSE;
        if (FAILED(element->get_CurrentIsEnabled(&enabled)) || !enabled) continue;
        VARIANT read_only_value{};
        bool read_only = false;
        if (SUCCEEDED(element->GetCurrentPropertyValue(UIA_ValueIsReadOnlyPropertyId, &read_only_value))) {
            read_only = (read_only_value.vt == VT_BOOL && read_only_value.boolVal == VARIANT_TRUE);
        }
        VariantClear(&read_only_value);
        if (read_only) continue;
        VARIANT focusable_value{};
        bool keyboard_focusable = false;
        if (SUCCEEDED(element->GetCurrentPropertyValue(UIA_IsKeyboardFocusablePropertyId, &focusable_value))) {
            keyboard_focusable = (focusable_value.vt == VT_BOOL && focusable_value.boolVal == VARIANT_TRUE);
        }
        VariantClear(&focusable_value);
        if (keyboard_focusable) fields.push_back(std::move(element));
    }
    if (fields.empty()) return false;

    int start = 0;
    Microsoft::WRL::ComPtr<IUIAutomationElement> focused;
    if (SUCCEEDED(automation->GetFocusedElement(&focused)) && focused) {
        for (int i = 0; i < static_cast<int>(fields.size()); ++i) {
            BOOL equal = FALSE;
            if (SUCCEEDED(automation->CompareElements(fields[i].Get(), focused.Get(), &equal)) && equal) {
                start = (i + 1) % static_cast<int>(fields.size());
                break;
            }
        }
    }
    if (GetForegroundWindow() != window) {
        SetForegroundWindow(window);
        Sleep(20);
    }
    for (int offset = 0; offset < static_cast<int>(fields.size()); ++offset) {
        auto& element = fields[(start + offset) % fields.size()];
        if (SUCCEEDED(element->SetFocus())) {
            RECT bounds{};
            if (SUCCEEDED(element->get_CurrentBoundingRectangle(&bounds))) {
                ShowFieldHighlight(bounds);
            }
            return true;
        }
    }

    /* Fallback: some apps expose no usable UIA Edit elements (or deny SetFocus).
     * A plain Tab still moves to the next focusable input in most programs. */
    if (!fields.empty() || count == 0) {
        if (GetForegroundWindow() != window) {
            SetForegroundWindow(window);
            Sleep(20);
        }
        std::array<INPUT, 2> tab{Key(VK_TAB), Key(VK_TAB, KEYEVENTF_KEYUP)};
        SendInput(static_cast<UINT>(tab.size()), tab.data(), sizeof(INPUT));
        return true;
    }
    return false;
}

IUIAutomation* InputInjectorWin::Automation() {
    if (!automation_ && SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation8), nullptr,
            CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation_)))) {
        automation_->put_ConnectionTimeout(200);
        automation_->put_TransactionTimeout(200);
    }
    return automation_.Get();
}

InputInjectorWin::Target InputInjectorWin::ForegroundTarget() {
    Target target;
    target.window = GetForegroundWindow();
    if (!GetWindowThreadProcessId(target.window, &target.process) ||
        target.process == GetCurrentProcessId()) return {};
    target.control = FocusedControl(target.window);
    if (auto* automation = Automation()) {
        Microsoft::WRL::ComPtr<IUIAutomationElement> element;
        int process = 0;
        CONTROLTYPEID type = 0;
        VARIANT text_pattern{};
        if (SUCCEEDED(automation->GetFocusedElement(&element)) && element &&
            SUCCEEDED(element->get_CurrentProcessId(&process)) &&
            static_cast<DWORD>(process) == target.process &&
            SUCCEEDED(element->get_CurrentControlType(&type))) {
            if (type == UIA_EditControlTypeId ||
                (SUCCEEDED(element->GetCurrentPropertyValue(UIA_IsTextPatternAvailablePropertyId,
                                                            &text_pattern)) &&
                 text_pattern.vt == VT_BOOL && text_pattern.boolVal == VARIANT_TRUE)) {
                target.field = std::move(element);
            }
        }
        VariantClear(&text_pattern);
    }
    return GetForegroundWindow() == target.window ? target : Target{};
}

std::optional<AppConfig::SavedApp> InputInjectorWin::CaptureApp() {
    /* Deliberately not ForegroundTarget(): that helper requires the window to be
     * foreground *after* probing UIA and bails out otherwise, which made many apps
     * (Explorer, terminals, UWP hosts) unrecordable when the tray menu had focus.
     * Capturing only needs "which exe is in front", so query it directly. */
    HWND window = GetForegroundWindow();
    DWORD window_pid = 0;
    const bool own_window =
        !window || !GetWindowThreadProcessId(window, &window_pid) ||
        window_pid == GetCurrentProcessId();
    if (own_window) {
        /* The tray menu made VoiceStick foreground, so fall back to the window
         * that was in front before it opened. No age limit: the snapshot is
         * refreshed every time the menu opens, and a stale-but-alive window is
         * still a far better answer than failing outright. */
        if (last_external_.window && IsWindow(last_external_.window)) {
            window = last_external_.window;
        } else if (last_external_ms_ == 0) {
            return std::nullopt;
        }
    }
    if (!window || window == GetShellWindow() || window == GetDesktopWindow()) {
        LogApp("capture app: no usable foreground window");
        return std::nullopt;
    }
    auto path = AppPathForWindow(window);
    if (path.empty()) {
        LogApp("capture app: path query failed, using title fallback");
        /* Elevated processes deny PROCESS_QUERY_LIMITED_INFORMATION. Fall back to
         * a title-derived key so the app can still be listed and matched, even
         * though it cannot be re-activated reliably. */
        wchar_t title[512]{};
        GetWindowTextW(window, title, static_cast<int>(std::size(title)));
        const auto title_utf8 = Utf8FromWide(title);
        if (title_utf8.empty()) return std::nullopt;
        path = "title:" + title_utf8;
    }

    Target target;
    target.window = window;
    if (!GetWindowThreadProcessId(window, &target.process) ||
        target.process == GetCurrentProcessId()) {
        LogApp("capture app: window belongs to VoiceStick itself");
        return std::nullopt;
    }
    target.control = FocusedControl(window);
    /* Record a field id only when the focused element is an actual text input.
     * Web/Electron apps often report containers such as "RootWebArea" as the
     * focused element; saving those made a later switch focus a non-editable
     * container and land in the wrong place. */
    std::string field_id;
    if (auto* automation = Automation()) {
        Microsoft::WRL::ComPtr<IUIAutomationElement> element;
        int process = 0;
        CONTROLTYPEID type = 0;
        if (SUCCEEDED(automation->GetFocusedElement(&element)) && element &&
            SUCCEEDED(element->get_CurrentProcessId(&process)) &&
            static_cast<DWORD>(process) == target.process &&
            SUCCEEDED(element->get_CurrentControlType(&type))) {
            VARIANT text_pattern{};
            const bool is_text =
                type == UIA_EditControlTypeId || type == UIA_DocumentControlTypeId ||
                (SUCCEEDED(element->GetCurrentPropertyValue(UIA_IsTextPatternAvailablePropertyId,
                                                            &text_pattern)) &&
                 text_pattern.vt == VT_BOOL && text_pattern.boolVal == VARIANT_TRUE);
            VariantClear(&text_pattern);
            if (is_text) {
                BSTR id = nullptr;
                if (SUCCEEDED(element->get_CurrentAutomationId(&id)) && id) field_id = Utf8FromWide(id);
                SysFreeString(id);
                target.field = std::move(element);
            }
        }
    }
    app_targets_[path] = std::move(target);
    return AppConfig::SavedApp{path, field_id};
}

void InputInjectorWin::ForgetApp(const std::string& path) {
    app_targets_.erase(path);
    if (last_switched_ == path) last_switched_.clear();
}

std::optional<std::string> InputInjectorWin::SwitchApp(const std::vector<AppConfig::SavedApp>& apps) {
    if (apps.empty()) return std::nullopt;
    const auto front = AppPathForWindow(GetForegroundWindow());
    std::map<std::string, HWND> windows;
    struct EnumContext {
        std::map<std::string, HWND>* found;
    } context{&windows};
    EnumWindows([](HWND window, LPARAM param) -> BOOL {
        auto* found = reinterpret_cast<EnumContext*>(param)->found;
        if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) ||
            (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) ||
            window == GetShellWindow()) {
            return TRUE;
        }
        auto path = AppPathForWindow(window);
        if (path.empty()) return TRUE;
        /* Multi-window apps (browsers, chat clients) expose several top-level
         * windows per exe. Prefer the largest one: that is the main window the
         * user expects to land in, not whichever the enumerator happened to
         * report first. */
        auto area = [](HWND handle) -> long long {
            RECT bounds{};
            if (!GetWindowRect(handle, &bounds)) return 0;
            return static_cast<long long>(bounds.right - bounds.left) *
                   static_cast<long long>(bounds.bottom - bounds.top);
        };
        const auto existing = found->find(path);
        if (existing == found->end() || area(window) > area(existing->second)) {
            found->insert_or_assign(std::move(path), window);
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&context));

    std::vector<std::string> running;
    for (const auto& app : apps) {
        const auto it = app_targets_.find(app.path);
        if (it != app_targets_.end() && IsWindowVisible(it->second.window)) {
            /* Entries captured with the "title:" fallback cannot be verified by
             * exe path, so accept the remembered window while it still exists. */
            const bool title_keyed = app.path.rfind("title:", 0) == 0;
            if (title_keyed || AppPathForWindow(it->second.window) == app.path) {
                windows[app.path] = it->second.window;
            }
        }
        if (windows.contains(app.path)) running.push_back(app.path);
    }
    const auto next = NextSavedApp(running, front, last_switched_);
    if (next.empty()) return std::nullopt;
    auto& target = app_targets_[next];
    const HWND window = windows.at(next);
    DWORD pid = 0;
    if (!GetWindowThreadProcessId(window, &pid)) return std::nullopt;
    if (target.window != window || target.process != pid) {
        /* The remembered window is gone or belongs to another process now; keep
         * the cached field element only when it still belongs to this window. */
        target = Target{window, nullptr, pid, nullptr};
    }
    if (IsIconic(window)) ShowWindowAsync(window, SW_RESTORE);
    if (!RestoreFocus(target) && GetForegroundWindow() != window) {
        /* Windows denies foreground activation to a background tray process, so
         * fall back to a UI Automation focus request. */
        auto* automation = Automation();
        Microsoft::WRL::ComPtr<IUIAutomationElement> root;
        if (!automation || FAILED(automation->ElementFromHandle(window, &root)) || !root ||
            FAILED(root->SetFocus()) || GetForegroundWindow() != window) {
            return std::nullopt;
        }
        RestoreFocus(target);
    }
    if (GetForegroundWindow() != window) return std::nullopt;
    /* If we remembered a concrete text field for this app, restore the caret to
     * it; otherwise the window is simply brought forward. */
    const auto saved = std::find_if(apps.begin(), apps.end(),
        [&](const AppConfig::SavedApp& item) { return item.path == next; });
    if (saved != apps.end() && !saved->field_id.empty()) {
        auto* automation = Automation();
        Microsoft::WRL::ComPtr<IUIAutomationElement> root;
        Microsoft::WRL::ComPtr<IUIAutomationElement> field;
        if (automation && SUCCEEDED(automation->ElementFromHandle(window, &root)) && root) {
            VARIANT value{};
            value.vt = VT_BSTR;
            value.bstrVal = SysAllocString(Utf16FromUtf8(saved->field_id).c_str());
            Microsoft::WRL::ComPtr<IUIAutomationCondition> condition;
            const auto created = automation->CreatePropertyCondition(
                UIA_AutomationIdPropertyId, value, &condition);
            VariantClear(&value);
            if (SUCCEEDED(created) && condition) {
                root->FindFirst(TreeScope_Descendants, condition.Get(), &field);
            }
        }
        if (field) {
            target.field = field;
            RestoreFocus(target);
        }
    }
    last_switched_ = next;
    return next;
}

void InputInjectorWin::CaptureForegroundTarget() {
    target_ = ForegroundTarget();
}

void InputInjectorWin::CaptureConfirmationTarget() {
    if (!target_.window) {
        CaptureForegroundTarget();
        return;
    }
    if (target_.window && GetForegroundWindow() == target_.window) {
        const auto current = ForegroundTarget();
        if (current.window == target_.window && current.process == target_.process) target_ = current;
    }
}

void InputInjectorWin::SwitchTask() {
    // One Alt+Tab: switch to the previous/next background window.
    std::array<INPUT, 4> sequence{Key(VK_MENU), Key(VK_TAB), Key(VK_TAB, KEYEVENTF_KEYUP),
                                  Key(VK_MENU, KEYEVENTF_KEYUP)};
    SendInput(static_cast<UINT>(sequence.size()), sequence.data(), sizeof(INPUT));
}

void InputInjectorWin::TaskSwitchBegin() {
    // Hold Alt down and tap Tab once: the switcher appears and STAYS because Alt
    // is still held. While the button is held the user can press Tab on the real
    // keyboard to cycle; releasing the button (TaskSwitchEnd) commits.
    std::array<INPUT, 3> sequence{Key(VK_MENU), Key(VK_TAB), Key(VK_TAB, KEYEVENTF_KEYUP)};
    SendInput(static_cast<UINT>(sequence.size()), sequence.data(), sizeof(INPUT));
}

void InputInjectorWin::TaskSwitchEnd() {
    std::array<INPUT, 1> sequence{Key(VK_MENU, KEYEVENTF_KEYUP)};
    SendInput(static_cast<UINT>(sequence.size()), sequence.data(), sizeof(INPUT));
}

void InputInjectorWin::TaskSwitchStep(bool forward) {
    // Alt is already held (switcher open): just Tab / Shift+Tab to move selection.
    std::vector<INPUT> sequence;
    if (!forward) sequence.push_back(Key(VK_SHIFT));
    sequence.push_back(Key(VK_TAB));
    sequence.push_back(Key(VK_TAB, KEYEVENTF_KEYUP));
    if (!forward) sequence.push_back(Key(VK_SHIFT, KEYEVENTF_KEYUP));
    SendInput(static_cast<UINT>(sequence.size()), sequence.data(), sizeof(INPUT));
}

void InputInjectorWin::TaskSwitchQuick(bool forward) {
    // Direct switch to next/previous window: Alt(+Shift)+Tab.
    std::vector<INPUT> sequence;
    sequence.push_back(Key(VK_MENU));
    if (!forward) sequence.push_back(Key(VK_SHIFT));
    sequence.push_back(Key(VK_TAB));
    sequence.push_back(Key(VK_TAB, KEYEVENTF_KEYUP));
    if (!forward) sequence.push_back(Key(VK_SHIFT, KEYEVENTF_KEYUP));
    sequence.push_back(Key(VK_MENU, KEYEVENTF_KEYUP));
    SendInput(static_cast<UINT>(sequence.size()), sequence.data(), sizeof(INPUT));
}

InputInjectorWin::~InputInjectorWin() {
    mouse_pump_run_ = false;
    if (mouse_pump_.joinable()) mouse_pump_.join();
}

void InputInjectorWin::MousePumpLoop() {
    timeBeginPeriod(1);
    /* One Euro filter (Casiez et al., CHI 2012) applied to the pointer position:
     * adaptive low-pass -- strong smoothing at low speed (kills jitter), weak
     * smoothing at high speed (low lag). Runs at 1 kHz so output is continuous. */
    const double kMinCutoff = 1.2;  /* Hz: base smoothing when nearly still */
    const double kBeta = 0.05;      /* speed coefficient for cutoff (per px/s) */
    const double kDcutoff = 1.0;    /* Hz: derivative low-pass */
    const double kMaxStep = 60.0;   /* safety clamp px per 1ms tick */
    const double dt = 0.001;
    auto alpha = [dt](double fc) {
        const double tau = 1.0 / (2.0 * 3.14159265358979323846 * fc);
        return 1.0 / (1.0 + tau / dt);
    };
    const double ad = alpha(kDcutoff);
    bool init = false;
    double smx = 0, smy = 0, ptx = 0, pty = 0, dhx = 0, dhy = 0, outx = 0, outy = 0;
    while (mouse_pump_run_) {
        Sleep(1);
        int ix = 0, iy = 0;
        {
            std::lock_guard lock(mouse_mutex_);
            const double tx = mouse_pend_x_;  /* target position (accumulated) */
            const double ty = mouse_pend_y_;
            if (!init) { smx = tx; smy = ty; ptx = tx; pty = ty; outx = tx; outy = ty; init = true; }
            const double rawhx = (tx - ptx) / dt;
            const double rawhy = (ty - pty) / dt;
            ptx = tx; pty = ty;
            dhx = ad * rawhx + (1.0 - ad) * dhx;
            dhy = ad * rawhy + (1.0 - ad) * dhy;
            const double cutx = kMinCutoff + kBeta * std::fabs(dhx);
            const double cuty = kMinCutoff + kBeta * std::fabs(dhy);
            const double ax = alpha(cutx);
            const double ay = alpha(cuty);
            smx = ax * tx + (1.0 - ax) * smx;
            smy = ay * ty + (1.0 - ay) * smy;
            double stepx = smx - outx;
            double stepy = smy - outy;
            if (stepx > kMaxStep) stepx = kMaxStep; else if (stepx < -kMaxStep) stepx = -kMaxStep;
            if (stepy > kMaxStep) stepy = kMaxStep; else if (stepy < -kMaxStep) stepy = -kMaxStep;
            ix = static_cast<int>(stepx);
            iy = static_cast<int>(stepy);
            outx += ix;
            outy += iy;
        }
        if (ix != 0 || iy != 0) {
            INPUT in{};
            in.type = INPUT_MOUSE;
            in.mi.dx = ix;
            in.mi.dy = iy;
            in.mi.dwFlags = MOUSEEVENTF_MOVE;
            SendInput(1, &in, sizeof(INPUT));
        }
    }
    timeEndPeriod(1);
}

void InputInjectorWin::MouseMove(int dx, int dy) {
    if (dx == 0 && dy == 0) return;
    {
        std::lock_guard lock(mouse_mutex_);
        const unsigned long long now = GetTickCount64();
        if (mouse_last_ms_ != 0) {
            double dt = static_cast<double>(now - mouse_last_ms_);
            if (dt < 1.0) dt = 1.0;
            const double inst_x = dx / dt;  /* px per ms */
            const double inst_y = dy / dt;
            mouse_vel_x_ = mouse_vel_x_ * 0.6 + inst_x * 0.4;
            mouse_vel_y_ = mouse_vel_y_ * 0.6 + inst_y * 0.4;
        }
        mouse_last_ms_ = now;
        mouse_pend_x_ += dx;
        mouse_pend_y_ += dy;
    }
    if (!mouse_pump_started_) {
        mouse_pump_started_ = true;
        mouse_pump_run_ = true;
        mouse_pump_ = std::thread(&InputInjectorWin::MousePumpLoop, this);
    }
}

void InputInjectorWin::MouseButton(bool right) {
    INPUT seq[2]{};
    seq[0].type = INPUT_MOUSE;
    seq[0].mi.dwFlags = right ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN;
    seq[1].type = INPUT_MOUSE;
    seq[1].mi.dwFlags = right ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP;
    SendInput(2, seq, sizeof(INPUT));
}

void InputInjectorWin::MouseWheelAtCursor(int tips) {
    if (tips == 0) return;
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.mouseData = static_cast<DWORD>(tips * WHEEL_DELTA);
    in.mi.dwFlags = MOUSEEVENTF_WHEEL;
    SendInput(1, &in, sizeof(INPUT));
}

void InputInjectorWin::MouseWheel(int tips) {
    if (tips == 0) return;
    /* Scroll the window that owns the keyboard focus (the current input box's
     * window), not whatever happens to be under the mouse cursor. */
    HWND target = GetForegroundWindow();
    if (!target) return;
    const DWORD tid = GetWindowThreadProcessId(target, nullptr);
    GUITHREADINFO gi{};
    gi.cbSize = sizeof(gi);
    if (tid != 0 && GetGUIThreadInfo(tid, &gi) && gi.hwndFocus && IsWindow(gi.hwndFocus)) {
        target = gi.hwndFocus;
    }
    POINT pt{};
    RECT rc{};
    if (GetWindowRect(target, &rc)) {
        pt.x = (rc.left + rc.right) / 2;
        pt.y = (rc.top + rc.bottom) / 2;
    } else if (!GetCursorPos(&pt)) {
        return;
    }
    const WPARAM wparam = MAKEWPARAM(0, static_cast<WORD>((short)(tips * WHEEL_DELTA)));
    const LPARAM lparam = MAKELPARAM(static_cast<short>(pt.x), static_cast<short>(pt.y));
    PostMessageW(target, WM_MOUSEWHEEL, wparam, lparam);
}

void InputInjectorWin::MouseLeftDown() {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    SendInput(1, &in, sizeof(INPUT));
}

void InputInjectorWin::MouseLeftUp() {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(1, &in, sizeof(INPUT));
}

void InputInjectorWin::PressEnter() {
    std::array<INPUT, 2> sequence{Key(VK_RETURN), Key(VK_RETURN, KEYEVENTF_KEYUP)};
    SendInput(static_cast<UINT>(sequence.size()), sequence.data(), sizeof(INPUT));
}

void InputInjectorWin::NoteForeground() {
    // Cheap (no UIA/COM) snapshot of the focused control in the current external
    // foreground window. Lets a later manual paste recover the window the user
    // clicked into even if our overlay has since become the foreground window.
    const HWND fg = GetForegroundWindow();
    if (!fg) return;
    DWORD pid = 0;
    if (!GetWindowThreadProcessId(fg, &pid) || pid == 0 || pid == GetCurrentProcessId()) return;
    last_external_.window = fg;
    last_external_.process = pid;
    last_external_.control = FocusedControl(fg);
    last_external_.field.Reset();
    last_external_ms_ = GetTickCount64();
}

bool InputInjectorWin::IsTargetFocused(const Target& target) {
    if (GetForegroundWindow() != target.window) return false;
    if (target.field) {
        Microsoft::WRL::ComPtr<IUIAutomationElement> current;
        BOOL equal = FALSE;
        return automation_ && SUCCEEDED(automation_->GetFocusedElement(&current)) && current &&
               SUCCEEDED(automation_->CompareElements(target.field.Get(), current.Get(), &equal)) && equal &&
               GetForegroundWindow() == target.window;
    }
    return !target.control || FocusedControl(target.window) == target.control;
}

bool InputInjectorWin::RestoreFocus(const Target& target) {
    if (GetForegroundWindow() != target.window) {
        SetForegroundWindow(target.window);
        for (int i = 0; i < 4 && GetForegroundWindow() != target.window; ++i) Sleep(25);
        if (GetForegroundWindow() != target.window) return false;
    }
    if (IsTargetFocused(target)) return true;
    auto field = target.field;
    if (!field && target.control && IsChild(target.window, target.control)) {
        if (auto* automation = Automation()) automation->ElementFromHandle(target.control, &field);
    }
    if (!field || GetForegroundWindow() != target.window || FAILED(field->SetFocus())) return false;
    for (int i = 0; i < 4 && GetForegroundWindow() == target.window; ++i) {
        if (IsTargetFocused(target)) return true;
        Sleep(25);
    }
    return IsTargetFocused(target);
}

bool InputInjectorWin::PasteConfirmation(const std::string& text, bool press_enter, bool use_current_field,
                                        const std::function<void()>& conceal) {
    Target target;
    FocusPolicy focus;
    if (use_current_field) {
        target = ForegroundTarget();
        focus = FocusPolicy::kCurrentField;
        if (!target.window) {
            // Our own overlay is the foreground window (e.g. the user just clicked
            // the paste/send button). Fall back to the last external window the
            // user had focused and paste there, restoring focus first.
            target = last_external_;
            focus = FocusPolicy::kOriginalField;
        }
    } else {
        target = target_;
        focus = FocusPolicy::kOriginalField;
    }
    if (!target.window || text.empty()) return false;
    // Require a real editable control (or UIA edit element); otherwise do not
    // pretend the paste worked -- keep the draft and let the caller show the
    // "click an input box, then paste here" retry.
    if (!target.field && !target.control) return false;
    if (conceal) conceal();
    return PasteTo(target, text, press_enter, focus);
}

bool InputInjectorWin::PasteTo(const Target& target, const std::string& text, bool press_enter,
                               FocusPolicy focus) {
    const std::wstring wide = Utf16FromUtf8(text);
    const HWND destination = target.window;
    DWORD process_id = 0;
    if (wide.empty() || !GetWindowThreadProcessId(destination, &process_id) ||
        process_id != target.process || process_id == GetCurrentProcessId()) return false;
    if (focus == FocusPolicy::kOriginalField && !RestoreFocus(target)) return false;
    if (focus == FocusPolicy::kCurrentField && !IsTargetFocused(target)) return false;
    if (GetForegroundWindow() != destination) {
        if (focus != FocusPolicy::kWindow) return false;
        SetForegroundWindow(destination);
        if (GetForegroundWindow() != destination) return false;
    }

    const SIZE_T bytes = (wide.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) return false;
    void* buffer = GlobalLock(memory);
    if (!buffer) {
        GlobalFree(memory);
        return false;
    }
    memcpy(buffer, wide.c_str(), bytes);
    GlobalUnlock(memory);

    // Opening with a window associates it with the clipboard after EmptyClipboard.
    if (!OpenClipboard(clipboard_owner_)) {
        GlobalFree(memory);
        return false;
    }
    const bool copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory);
    CloseClipboard();
    if (!copied) {
        GlobalFree(memory);
        return false;
    }

    const auto still_focused = [&] {
        return focus == FocusPolicy::kWindow ? GetForegroundWindow() == destination : IsTargetFocused(target);
    };
    if (!still_focused()) return false;
    std::array paste{Key(VK_CONTROL), Key('V'), Key('V', KEYEVENTF_KEYUP),
                     Key(VK_CONTROL, KEYEVENTF_KEYUP)};
    if (SendInput(static_cast<UINT>(paste.size()), paste.data(), sizeof(INPUT)) != paste.size()) {
        return false;
    }
    if (press_enter) {
        Sleep(120);
        if (still_focused()) {
            if (IsClaudeDesktopWindow(destination, process_id)) {
                /* Claude Desktop: send with Ctrl+Enter instead of plain Enter. */
                std::array ctrl_enter{Key(VK_CONTROL), Key(VK_RETURN),
                                      Key(VK_RETURN, KEYEVENTF_KEYUP),
                                      Key(VK_CONTROL, KEYEVENTF_KEYUP)};
                SendInput(static_cast<UINT>(ctrl_enter.size()), ctrl_enter.data(), sizeof(INPUT));
            } else {
                std::array enter{Key(VK_RETURN), Key(VK_RETURN, KEYEVENTF_KEYUP)};
                SendInput(static_cast<UINT>(enter.size()), enter.data(), sizeof(INPUT));
            }
        }
    }
    target_ = target;
    return true;
}

std::wstring InputInjectorWin::Utf16FromUtf8(const std::string& text) {
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
    return wide;
}

} // namespace voicestick