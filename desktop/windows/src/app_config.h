#pragma once

#include "../../shared/button_gesture_detector.h"

#include <cstdint>
#include <iosfwd>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace voicestick {

/* Picks the next app in a fixed whitelist cycle: after the front app if it is in
 * the list, otherwise the last used one, otherwise the first. Returns empty when
 * no candidate is available. */
std::string NextSavedApp(const std::vector<std::string>& running, const std::string& front,
                         const std::string& last);

enum class AsrProvider {
    kVoiceStickCloud,
    kOpenAI,
};

enum class InteractionMode {
    kHoldToTalk,
    kClickToTalk,
};

enum class OverlayThemeColor {
    kWhite,
    kPink,
    kGreen,
    kYellow,
    kBlue,
    kPurple,
};

enum class OverlayPosition {
    kCenter,
    kTopLeft,
    kTopRight,
    kBottomLeft,
    kBottomRight,
};

enum class OverlaySize {
    kTiny,
    kSmall,
    kStandard,
    kLarge,
    kExtraLarge,
};

enum class OutputTarget {
    kFocusedApp,
    kSubtitle,
};

enum class TextTransform {
    kOriginal,
    kTranslate,
    kRefine,
};

enum class PolishLevel {
    kLight,
    kStandard,
};

enum class PolishMode {
    kManual,
    kAuto,
};

enum class BluetoothAddressKind : std::uint8_t {
    kUnspecified = 0,
    kPublic = 1,
    kRandom = 2,
};

struct PairedDeviceEntry {
    std::string device_id;
    std::uint64_t bluetooth_address = 0;
    BluetoothAddressKind address_kind = BluetoothAddressKind::kUnspecified;
    std::string name;
    std::string hardware;
    std::string firmware_version;
};

struct OutputProfile {
    OutputTarget target = OutputTarget::kFocusedApp;
    TextTransform transform = TextTransform::kOriginal;
    std::string translation_target = "en";

    bool operator==(const OutputProfile& other) const = default;
};

struct AppConfig {
    static constexpr std::string_view minimum_compatible_firmware_version = "0.5.0";

    AsrProvider asr_provider = AsrProvider::kVoiceStickCloud;
    std::string voicestick_api_key;
    std::string voicestick_cloud_url = "wss://api.xiaozhi.me/voicestick/asr/";
    std::string volcengine_api_key;
    std::string openai_api_key;
    std::string llm_base_url = "https://api.openai.com/v1";
    /* 更新源: owner/repo (如 Hkydzt/voicestick-air) 或完整 URL (https://github.com/... 或直接 manifest.json 地址) */
    std::string update_source = "Hkydzt/voicestick-air";
    std::string llm_api_key;
    std::string llm_model = "gpt-5.5";
    InteractionMode interaction_mode = InteractionMode::kHoldToTalk;
    std::string resource_id = "volc.seedasr.sauc.duration";
    std::vector<std::string> asr_hotwords;
    std::vector<std::string> paired_device_ids;
    std::vector<PairedDeviceEntry> paired_devices;
    std::map<std::string, OverlayThemeColor> device_theme_colors;
    std::map<std::string, OverlayPosition> device_overlay_positions;
    OverlaySize overlay_size = OverlaySize::kStandard;
    ButtonGestureConfig button_gestures;
    TiltGestureConfig tilt_gestures;
    OutputProfile default_output_profile;
    std::map<std::string, OutputProfile> device_output_profiles;
    static constexpr int send_confirmation_options_ms[] = {0, 1000, 2000, 3000, 5000, 10000, 15000, -1};
    static constexpr wchar_t games_url[] = L"https://78.github.io/voicestick-games/";
    std::vector<std::string> authorized_motion_origins;
    int send_confirmation_ms = 1000;
    bool voice_gesture_menu = true;
    /* Applications the "Switch App (whitelist)" button action cycles through.
     * Order defines the cycle order; only running ones participate. */
    struct SavedApp {
        std::string path;
        std::string field_id;
        bool operator==(const SavedApp& other) const = default;
    };
    std::vector<SavedApp> saved_apps;
    bool auto_enter = true;
    int mouse_sensitivity_x_percent = 150;  /* horizontal air-mouse gain % */
    int mouse_sensitivity_y_percent = 150;  /* vertical air-mouse gain % */
    bool mouse_use_wifi = false;            /* false=BLE (default), true=WiFi UDP */
    PolishLevel polish_level = PolishLevel::kStandard; /* manual level: light local cleanup or standard LLM */
    PolishMode polish_mode = PolishMode::kAuto;         /* auto: content-based router; manual: use polish_level */
    std::string refine_language = "auto";   /* polish output language: auto/zh/zh-Hant/en/ja/ko */
    std::string ui_font_family = "Microsoft YaHei UI";
    int ui_font_scale_percent = 100;
    int audio_cue_volume_percent = 80;  /* device cue volume 0..100 */
    bool debug_audio_cache = false;
    std::filesystem::path debug_audio_directory;
    bool agent_alerts_enabled = false;
    int agent_alerts_port = 17860;
    std::vector<std::string> agent_notify_agents;

    static std::filesystem::path ConfigDirectory();
    static std::filesystem::path ConfigPath();
    static std::filesystem::path DefaultDebugAudioDirectory();
    static AppConfig Defaults();
    static AppConfig Load();
    /* Stream variants so tests and callers can round-trip a config without
     * touching %APPDATA%. Load()/Save() are thin wrappers around these. */
    static AppConfig Read(std::istream& input);
    void Write(std::ostream& output) const;

    void Save() const;
    void SavePairedDevice(const PairedDeviceEntry& entry);
    void SavePairedDeviceInfo(const std::string& device_id,
                              const std::string& hardware,
                              const std::string& firmware_version);
    void RemovePairedDevice(const std::string& device_id);
    std::string ActiveApiKey() const;
    void SetActiveApiKey(std::string key);
    std::string ActiveWebsocketUrl() const;
    OutputProfile OutputProfileForDevice(const std::optional<std::string>& device_id) const;
};

std::string AsrProviderName(AsrProvider provider);
std::string AsrProviderDisplayName(AsrProvider provider);
AsrProvider AsrProviderFromName(std::string_view name);
std::string InteractionModeName(InteractionMode mode);
InteractionMode InteractionModeFromName(std::string_view name);
std::string OverlayThemeColorName(OverlayThemeColor color);
OverlayThemeColor OverlayThemeColorFromName(std::string_view name);
std::string OverlayThemeColorDisplayName(OverlayThemeColor color);
std::string OverlayPositionName(OverlayPosition position);
OverlayPosition OverlayPositionFromName(std::string_view name);
std::string OverlayPositionDisplayName(OverlayPosition position);
std::string OverlaySizeName(OverlaySize size);
OverlaySize OverlaySizeFromName(std::string_view name);
std::string OverlaySizeDisplayName(OverlaySize size);
int OverlaySizeScalePercent(OverlaySize size);
std::string OutputTargetName(OutputTarget target);
OutputTarget OutputTargetFromName(std::string_view name);
std::string OutputTargetDisplayName(OutputTarget target);
void SetUpdateSourceRuntime(const std::string& source);
std::string UpdateSourceRepo();
std::string UpdateSourceManifestUrl();
std::string TextTransformName(TextTransform transform);
TextTransform TextTransformFromName(std::string_view name);
std::string TextTransformDisplayName(TextTransform transform);
std::string PolishLevelName(PolishLevel level);
PolishLevel PolishLevelFromName(std::string_view name);
std::string PolishLevelDisplayName(PolishLevel level);
std::string PolishModeName(PolishMode mode);
PolishMode PolishModeFromName(std::string_view name);
std::string PolishModeDisplayName(PolishMode mode);
std::vector<std::string> ParseDeviceIdList(std::string_view text);
std::vector<std::string> ParseHotwordList(std::string_view text);

} // namespace voicestick