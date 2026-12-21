#include "app_config.h"

#include "ble_protocol.h"
#include "toml.hpp"

#include <Windows.h>
#include <ShlObj.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>

namespace voicestick {

namespace {


std::filesystem::path KnownFolder(REFKNOWNFOLDERID folder_id, const wchar_t* fallback_env) {
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(folder_id, 0, nullptr, &path)) && path != nullptr) {
        std::filesystem::path result(path);
        CoTaskMemFree(path);
        return result;
    }
    wchar_t buffer[MAX_PATH] = {};
    const DWORD len = GetEnvironmentVariableW(fallback_env, buffer, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return std::filesystem::path(buffer);
    }
    return std::filesystem::current_path();
}

std::string Trim(std::string value) {
    auto is_space = [](unsigned char c) { return std::isspace(c) != 0; };
    value.erase(value.begin(), std::find_if_not(value.begin(), value.end(), is_space));
    value.erase(std::find_if_not(value.rbegin(), value.rend(), is_space).base(), value.end());
    return value;
}

std::string Unquote(std::string value) {
    value = Trim(std::move(value));
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
        value = value.substr(1, value.size() - 2);
    }
    std::string out;
    out.reserve(value.size());
    bool escaped = false;
    for (char ch : value) {
        if (escaped) {
            out.push_back(ch);
            escaped = false;
        } else if (ch == '\\') {
            escaped = true;
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

bool BoolValue(const std::string& value, bool fallback) {
    std::string lower = value;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (lower == "true" || lower == "yes" || lower == "1" || lower == "on") return true;
    if (lower == "false" || lower == "no" || lower == "0" || lower == "off") return false;
    return fallback;
}

std::string TomlEscape(std::string_view value) {
    std::string out;
    out.reserve(value.size());
    for (char ch : value) {
        if (ch == '\\' || ch == '"') out.push_back('\\');
        out.push_back(ch);
    }
    return out;
}

std::optional<std::string> TomlString(const toml::table& table, std::string_view key) {
    return table[key].value<std::string>();
}

std::optional<bool> TomlBool(const toml::table& table, std::string_view key) {
    return table[key].value<bool>();
}

std::vector<std::string> TomlStringArray(const toml::table& table, std::string_view key) {
    std::vector<std::string> values;
    const auto* array = table[key].as_array();
    if (!array) return values;
    for (const auto& node : *array) {
        if (auto value = node.value<std::string>()) {
            values.push_back(*value);
        }
    }
    return values;
}

template <typename Value>
std::map<std::string, Value> ParseDeviceValueMap(
    std::string_view text,
    std::function<Value(std::string_view)> parse_value) {
    std::map<std::string, Value> result;
    std::size_t start = 0;
    while (start <= text.size()) {
        const auto comma = text.find(',', start);
        const auto part = comma == std::string_view::npos
            ? text.substr(start)
            : text.substr(start, comma - start);
        const auto colon = part.find(':');
        if (colon != std::string_view::npos) {
            auto device_id = BleProtocol::NormalizeDeviceId(part.substr(0, colon));
            auto value = Trim(std::string(part.substr(colon + 1)));
            std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            if (device_id.size() == 4 && !value.empty()) {
                result[device_id] = parse_value(value);
            }
        }
        if (comma == std::string_view::npos) break;
        start = comma + 1;
    }
    return result;
}

template <typename Value>
std::string FormatDeviceValueMap(const std::map<std::string, Value>& values,
                                 const std::vector<std::string>& paired_device_ids,
                                 Value default_value,
                                 std::function<std::string(Value)> format_value) {
    std::ostringstream out;
    bool first = true;
    for (const auto& [device_id, value] : values) {
        if (value == default_value) continue;
        if (std::find(paired_device_ids.begin(), paired_device_ids.end(), device_id) ==
            paired_device_ids.end()) {
            continue;
        }
        if (!first) out << ",";
        first = false;
        out << device_id << ":" << format_value(value);
    }
    return out.str();
}

} // namespace

std::filesystem::path AppConfig::ConfigDirectory() {
    return KnownFolder(FOLDERID_RoamingAppData, L"APPDATA") / L"VoiceStick";
}

std::filesystem::path AppConfig::ConfigPath() {
    return ConfigDirectory() / L"config.toml";
}

std::filesystem::path AppConfig::DefaultDebugAudioDirectory() {
    return KnownFolder(FOLDERID_LocalAppData, L"LOCALAPPDATA") / L"VoiceStick" / L"DebugAudio";
}

std::string NextSavedApp(const std::vector<std::string>& running, const std::string& front,
                         const std::string& last) {
    if (running.empty()) return {};
    const auto current = std::find(running.begin(), running.end(), front);
    if (current != running.end()) {
        if (running.size() == 1) return {};
        const auto next = std::next(current);
        return next == running.end() ? running.front() : *next;
    }
    return std::find(running.begin(), running.end(), last) != running.end() ? last : running.front();
}

AppConfig AppConfig::Defaults() {
    AppConfig config;
    config.debug_audio_directory = DefaultDebugAudioDirectory();
    return config;
}

namespace {

PairedDeviceEntry ParsePairedDeviceEntry(std::string_view line) {
    PairedDeviceEntry entry;
    // Format: device_id,bluetooth_address_hex,address_kind,name[,hardware,firmware_version]
    std::size_t start = 0;
    auto next_field = [&]() -> std::string {
        if (start > line.size()) return {};
        auto comma = line.find(',', start);
        auto part = (comma == std::string_view::npos)
                        ? line.substr(start)
                        : line.substr(start, comma - start);
        start = (comma == std::string_view::npos) ? line.size() + 1 : comma + 1;
        return std::string(part);
    };
    entry.device_id = next_field();
    auto addr_str = next_field();
    if (!addr_str.empty()) {
        entry.bluetooth_address = std::strtoull(addr_str.c_str(), nullptr, 16);
    }
    auto kind_str = next_field();
    if (kind_str == "1") entry.address_kind = BluetoothAddressKind::kPublic;
    else if (kind_str == "2") entry.address_kind = BluetoothAddressKind::kRandom;
    entry.name = next_field();
    entry.hardware = next_field();
    entry.firmware_version = next_field();
    return entry;
}

std::string FormatPairedDeviceEntry(const PairedDeviceEntry& entry) {
    char addr_buf[17]{};
    snprintf(addr_buf, sizeof(addr_buf), "%012llX", static_cast<unsigned long long>(entry.bluetooth_address));
    return entry.device_id + "," + addr_buf + "," +
           std::to_string(static_cast<int>(entry.address_kind)) + "," + entry.name + "," +
           entry.hardware + "," + entry.firmware_version;
}

} // namespace

namespace {

void ApplyConfigValue(AppConfig& config, const std::string& key, const std::string& value) {
    if (key == "asr_provider") config.asr_provider = AsrProviderFromName(value);
    if (key == "voicestick_api_key") config.voicestick_api_key = value;
    if (key == "voicestick_cloud_url") config.voicestick_cloud_url = value;
    if (key == "openai_api_key") config.openai_api_key = value;
    if (key == "volcengine_api_key" || key == "api_key") config.volcengine_api_key = value;
    if (key == "llm_base_url") config.llm_base_url = value;
    if (key == "update_source") config.update_source = value;
    if (key == "llm_api_key") config.llm_api_key = value;
    if (key == "llm_model") config.llm_model = value;
    if (key == "interaction_mode") config.interaction_mode = InteractionModeFromName(value);
    if (key == "resource_id") config.resource_id = value;
    if (key == "asr_hotwords") config.asr_hotwords = ParseHotwordList(value);
    if (key == "paired_device_ids") config.paired_device_ids = ParseDeviceIdList(value);
    if (key == "device_theme_colors") {
        config.device_theme_colors = ParseDeviceValueMap<OverlayThemeColor>(value, OverlayThemeColorFromName);
    }
    if (key == "device_overlay_positions") {
        config.device_overlay_positions = ParseDeviceValueMap<OverlayPosition>(value, OverlayPositionFromName);
    }
    if (key == "overlay_size") config.overlay_size = OverlaySizeFromName(value);
    if (key == "output_target") config.default_output_profile.target = OutputTargetFromName(value);
    if (key == "text_transform") config.default_output_profile.transform = TextTransformFromName(value);
    if (key == "translation_target" && !value.empty()) config.default_output_profile.translation_target = value;
    if (key == "auto_enter") config.auto_enter = BoolValue(value, config.auto_enter);
    if (key == "mouse_use_wifi") config.mouse_use_wifi = BoolValue(value, config.mouse_use_wifi);
    if (key == "refine_language" && !value.empty()) config.refine_language = value;
    if (key == "polish_level") config.polish_level = PolishLevelFromName(value);
    if (key == "polish_mode") config.polish_mode = PolishModeFromName(value);
    if (key == "ui_font_family" && !value.empty()) config.ui_font_family = value;
    if (key == "audio_cue_volume_percent") {
        try { config.audio_cue_volume_percent = std::stoi(value); } catch (...) {}
        if (config.audio_cue_volume_percent < 0) config.audio_cue_volume_percent = 0;
        if (config.audio_cue_volume_percent > 100) config.audio_cue_volume_percent = 100;
    }
    if (key == "ui_font_scale_percent") {
        try { config.ui_font_scale_percent = std::stoi(value); } catch (...) {}
        if (config.ui_font_scale_percent < 70) config.ui_font_scale_percent = 70;
        if (config.ui_font_scale_percent > 200) config.ui_font_scale_percent = 200;
    }
    if (key == "mouse_sensitivity_x_percent" || key == "mouse_sensitivity_y_percent" ||
        key == "mouse_sensitivity_percent") {
        int v = 150;
        try { v = std::stoi(value); } catch (...) { v = 150; }
        if (v < 25) v = 25;
        if (v > 500) v = 500;
        if (key == "mouse_sensitivity_y_percent") config.mouse_sensitivity_y_percent = v;
        else if (key == "mouse_sensitivity_x_percent") config.mouse_sensitivity_x_percent = v;
        else { config.mouse_sensitivity_x_percent = v; config.mouse_sensitivity_y_percent = v; }
    }
    if (key == "debug_audio_cache") config.debug_audio_cache = BoolValue(value, config.debug_audio_cache);
    if (key == "agent_alerts_enabled") config.agent_alerts_enabled = BoolValue(value, config.agent_alerts_enabled);
    if (key == "agent_alerts_port") {
        try { config.agent_alerts_port = std::stoi(value); } catch (...) {}
        if (config.agent_alerts_port < 1024 || config.agent_alerts_port > 65535) config.agent_alerts_port = 17860;
    }
    if (key == "agent_notify_agents") config.agent_notify_agents = ParseHotwordList(value);
    if (key == "debug_audio_dir" && !value.empty()) config.debug_audio_directory = std::filesystem::path(value);
    if (key == "paired_device") {
        auto entry = ParsePairedDeviceEntry(value);
        if (!entry.device_id.empty()) config.paired_devices.push_back(entry);
    }
}

AppConfig LoadLegacyConfig(std::istream& input) {
    AppConfig config = AppConfig::Defaults();

    std::string line;
    while (std::getline(input, line)) {
        line = Trim(line);
        if (line.empty() || line.starts_with("#")) continue;
        const auto equals = line.find('=');
        if (equals == std::string::npos) continue;
        const auto key = Trim(line.substr(0, equals));
        const auto value = Unquote(line.substr(equals + 1));
        ApplyConfigValue(config, key, value);
    }
    return config;
}

/* Pre-schema-v2 configs used primary_* = none as a placeholder for the
 * firmware-hardcoded defaults. Their real meaning is this fixed table. */
void MigrateLegacyButtonGestures(ButtonGestureConfig& config) {
    if (config.primary_single == ButtonAction::kNone) config.primary_single = ButtonAction::kRecordToggle;
    if (config.primary_double == ButtonAction::kNone) config.primary_double = ButtonAction::kCancelRestore;
    if (config.primary_triple == ButtonAction::kNone) config.primary_triple = ButtonAction::kToggleMouseMode;
    if (config.primary_long == ButtonAction::kNone) config.primary_long = ButtonAction::kWheelMode;
}

void LoadButtonGestures(const toml::table& table, ButtonGestureConfig& config) {
    const auto* gestures = table["button_gestures"].as_table();
    if (!gestures) return;
    auto read = [gestures](const char* key, ButtonAction& target) {
        if (auto value = TomlString(*gestures, key)) target = ButtonActionFromName(*value);
    };
    read("primary_single", config.primary_single);
    read("primary_double", config.primary_double);
    read("primary_triple", config.primary_triple);
    read("primary_long", config.primary_long);
    read("secondary_single", config.secondary_single);
    read("secondary_double", config.secondary_double);
    read("secondary_triple", config.secondary_triple);
    read("secondary_long", config.secondary_long);
}

void LoadTiltGestures(const toml::table& table, TiltGestureConfig& config) {
    const auto* tilt = table["tilt_gestures"].as_table();
    if (!tilt) return;
    if (auto enabled = (*tilt)["enabled"].value<bool>()) config.enabled = *enabled;
    auto read = [tilt](const char* key, ButtonAction& target) {
        if (auto value = TomlString(*tilt, key)) target = ButtonActionFromName(*value);
    };
    read("left", config.left);
    read("right", config.right);
    read("forward", config.forward);
    read("back", config.back);
}

OutputProfile ParseOutputProfile(const toml::table& table, const OutputProfile& fallback, bool include_target) {
    OutputProfile profile = fallback;
    if (include_target) {
        if (auto value = TomlString(table, "target")) profile.target = OutputTargetFromName(*value);
    }
    if (auto value = TomlString(table, "transform")) profile.transform = TextTransformFromName(*value);
    if (auto value = TomlString(table, "translation_target"); value && !value->empty()) {
        profile.translation_target = Trim(*value);
        if (profile.translation_target.empty()) profile.translation_target = fallback.translation_target;
    }
    return profile;
}

} // namespace

AppConfig AppConfig::Load() {
    std::ifstream input(ConfigPath());
    return Read(input);
}

AppConfig AppConfig::Read(std::istream& input) {
    AppConfig config = Defaults();
    if (!input) return config;

    try {
        auto table = toml::parse(input, std::string("config"));

        if (auto value = TomlString(table, "asr_provider")) config.asr_provider = AsrProviderFromName(*value);
        if (auto value = TomlString(table, "voicestick_api_key")) config.voicestick_api_key = *value;
        if (auto value = TomlString(table, "voicestick_cloud_url")) config.voicestick_cloud_url = *value;
        if (auto value = TomlString(table, "openai_api_key")) config.openai_api_key = *value;
        if (auto value = TomlString(table, "volcengine_api_key")) config.volcengine_api_key = *value;
        if (auto value = TomlString(table, "api_key")) config.volcengine_api_key = *value;
        if (auto value = TomlString(table, "llm_base_url")) config.llm_base_url = *value;
        if (auto value = TomlString(table, "update_source")) config.update_source = *value;
        if (auto value = TomlString(table, "llm_api_key")) config.llm_api_key = *value;
        if (auto value = TomlString(table, "llm_model")) config.llm_model = *value;
        if (auto value = TomlString(table, "interaction_mode")) config.interaction_mode = InteractionModeFromName(*value);
        if (auto value = TomlString(table, "resource_id")) config.resource_id = *value;
        if (auto value = TomlString(table, "asr_hotwords")) config.asr_hotwords = ParseHotwordList(*value);
        if (auto value = TomlString(table, "paired_device_ids")) config.paired_device_ids = ParseDeviceIdList(*value);
        if (auto value = TomlString(table, "device_theme_colors")) {
            config.device_theme_colors = ParseDeviceValueMap<OverlayThemeColor>(*value, OverlayThemeColorFromName);
        }
        if (auto value = TomlString(table, "device_overlay_positions")) {
            config.device_overlay_positions = ParseDeviceValueMap<OverlayPosition>(*value, OverlayPositionFromName);
        }
        if (auto value = TomlString(table, "overlay_size")) config.overlay_size = OverlaySizeFromName(*value);
        LoadButtonGestures(table, config.button_gestures);
        const auto button_schema_version = table["button_schema_version"].value<std::int64_t>();
        if (!button_schema_version || *button_schema_version < 2) {
            MigrateLegacyButtonGestures(config.button_gestures);
        }
        LoadTiltGestures(table, config.tilt_gestures);
        if (auto value = TomlString(table, "output_target")) {
            config.default_output_profile.target = OutputTargetFromName(*value);
        }
        if (auto value = TomlString(table, "text_transform")) {
            config.default_output_profile.transform = TextTransformFromName(*value);
        }
        if (auto value = TomlString(table, "translation_target"); value && !value->empty()) {
            config.default_output_profile.translation_target = Trim(*value);
        }
        if (const auto* output = table["output"].as_table()) {
            config.default_output_profile = ParseOutputProfile(
                *output, config.default_output_profile, true);
        }
        if (const auto* devices = table["device"].as_table()) {
            for (const auto& [key, node] : *devices) {
                const auto device_id = BleProtocol::NormalizeDeviceId(std::string_view(key.str()));
                if (device_id.size() != 4) continue;
                const auto* device_table = node.as_table();
                if (!device_table) continue;
                const auto* output = (*device_table)["output"].as_table();
                if (!output) continue;
                config.device_output_profiles[device_id] = ParseOutputProfile(
                    *output, config.default_output_profile, false);
                config.device_output_profiles[device_id].target = config.default_output_profile.target;
            }
        }
        if (const auto value = table["send_confirmation_ms"].value<int>();
            value && std::ranges::find(send_confirmation_options_ms, *value) !=
                         std::end(send_confirmation_options_ms)) {
            config.send_confirmation_ms = *value;
        }
        config.voice_gesture_menu = TomlBool(table, "voice_gesture_menu").value_or(true);
        if (auto apps = table["saved_apps"].as_array()) {
            for (const auto& node : *apps) {
                const auto* app = node.as_table();
                if (!app) continue;
                auto path = TomlString(*app, "path");
                if (path && !path->empty()) {
                    config.saved_apps.push_back({*path, TomlString(*app, "field_id").value_or("")});
                }
            }
        }
        auto clamppct = [](int v) { return v < 25 ? 25 : (v > 500 ? 500 : v); };
        if (const auto v = table["mouse_sensitivity_x_percent"].value<int>(); v && *v >= 25 && *v <= 500) {
            config.mouse_sensitivity_x_percent = *v;
        }
        if (const auto v = table["mouse_sensitivity_y_percent"].value<int>(); v && *v >= 25 && *v <= 500) {
            config.mouse_sensitivity_y_percent = *v;
        }
        if (const auto v = table["mouse_sensitivity_percent"].value<int>(); v && *v >= 25 && *v <= 500) {
            config.mouse_sensitivity_x_percent = clamppct(*v);
            config.mouse_sensitivity_y_percent = clamppct(*v);
        }
        if (auto value = TomlBool(table, "mouse_use_wifi")) config.mouse_use_wifi = *value;
        if (auto value = TomlString(table, "refine_language"); value && !value->empty()) {
            config.refine_language = *value;
        }
        if (auto value = TomlString(table, "polish_level"); value && !value->empty()) {
            config.polish_level = PolishLevelFromName(*value);
        }
        if (auto value = TomlString(table, "polish_mode"); value && !value->empty()) {
            config.polish_mode = PolishModeFromName(*value);
        }
        if (auto value = TomlString(table, "ui_font_family"); value && !value->empty()) {
            config.ui_font_family = *value;
        }
        if (const auto v = table["ui_font_scale_percent"].value<int>(); v && *v >= 70 && *v <= 200) {
            config.ui_font_scale_percent = *v;
        }
        if (const auto v = table["audio_cue_volume_percent"].value<int>(); v && *v >= 0 && *v <= 100) {
            config.audio_cue_volume_percent = *v;
        }
        if (auto value = TomlBool(table, "auto_enter")) config.auto_enter = *value;
        if (auto value = TomlBool(table, "debug_audio_cache")) config.debug_audio_cache = *value;
        if (auto value = TomlBool(table, "agent_alerts_enabled")) config.agent_alerts_enabled = *value;
        if (const auto v = table["agent_alerts_port"].value<int>(); v && *v >= 1024 && *v <= 65535) {
            config.agent_alerts_port = *v;
        }
        config.agent_notify_agents = TomlStringArray(table, "agent_notify_agents");
        if (auto value = TomlString(table, "debug_audio_dir"); value && !value->empty()) {
            config.debug_audio_directory = std::filesystem::path(*value);
        }
        for (const auto& value : TomlStringArray(table, "paired_device")) {
            auto entry = ParsePairedDeviceEntry(value);
            if (!entry.device_id.empty()) config.paired_devices.push_back(entry);
        }
        return config;
    } catch (const toml::parse_error&) {
        input.clear();
        input.seekg(0);
        return LoadLegacyConfig(input);
    }
    return config;
}

void AppConfig::Save() const {
    std::filesystem::create_directories(ConfigDirectory());
    std::ofstream output(ConfigPath(), std::ios::trunc);
    if (!output) {
        throw std::runtime_error("failed to open config for writing");
    }
    Write(output);
    output.close();
    if (!output) throw std::runtime_error("failed to write config");
}

void AppConfig::Write(std::ostream& output) const {
    std::ostringstream paired;
    for (std::size_t i = 0; i < paired_device_ids.size(); ++i) {
        if (i != 0) paired << ",";
        paired << paired_device_ids[i];
    }
    output << "asr_provider = \"" << AsrProviderName(asr_provider) << "\"\n";
    output << "voicestick_api_key = \"" << TomlEscape(voicestick_api_key) << "\"\n";
    output << "voicestick_cloud_url = \"" << TomlEscape(voicestick_cloud_url) << "\"\n";
    output << "openai_api_key = \"" << TomlEscape(openai_api_key) << "\"\n";
    output << "volcengine_api_key = \"" << TomlEscape(volcengine_api_key) << "\"\n";
    output << "llm_base_url = \"" << TomlEscape(llm_base_url) << "\"\n";
    output << "update_source = \"" << TomlEscape(update_source) << "\"\n";
    output << "llm_api_key = \"" << TomlEscape(llm_api_key) << "\"\n";
    output << "llm_model = \"" << TomlEscape(llm_model) << "\"\n";
    output << "interaction_mode = \"" << InteractionModeName(interaction_mode) << "\"\n";
    output << "button_schema_version = 2\n";
    output << "resource_id = \"" << TomlEscape(resource_id) << "\"\n";
    std::ostringstream hotwords;
    for (std::size_t i = 0; i < asr_hotwords.size(); ++i) {
        if (i != 0) hotwords << ",";
        hotwords << asr_hotwords[i];
    }
    output << "asr_hotwords = \"" << TomlEscape(hotwords.str()) << "\"\n";
    output << "paired_device_ids = \"" << paired.str() << "\"\n";
    output << "device_theme_colors = \"" << TomlEscape(FormatDeviceValueMap<OverlayThemeColor>(
        device_theme_colors, paired_device_ids, OverlayThemeColor::kWhite, OverlayThemeColorName)) << "\"\n";
    output << "device_overlay_positions = \"" << TomlEscape(FormatDeviceValueMap<OverlayPosition>(
        device_overlay_positions, paired_device_ids, OverlayPosition::kCenter, OverlayPositionName)) << "\"\n";
    output << "overlay_size = \"" << OverlaySizeName(overlay_size) << "\"\n";
    output << "send_confirmation_ms = " << send_confirmation_ms << "\n";
    output << "voice_gesture_menu = " << (voice_gesture_menu ? "true" : "false") << "\n";
    toml::array saved_apps_array;
    for (const auto& app : saved_apps) {
        toml::table entry{{"path", app.path}, {"field_id", app.field_id}};
        entry.is_inline(true);
        saved_apps_array.push_back(std::move(entry));
    }
    output << "saved_apps = " << saved_apps_array << "\n";
    output << "mouse_use_wifi = " << (mouse_use_wifi ? "true" : "false") << "\n";
    output << "refine_language = \"" << TomlEscape(refine_language) << "\"\n";
    output << "polish_level = \"" << PolishLevelName(polish_level) << "\"\n";
    output << "polish_mode = \"" << PolishModeName(polish_mode) << "\"\n";
    output << "ui_font_family = \"" << TomlEscape(ui_font_family) << "\"\n";
    output << "ui_font_scale_percent = " << ui_font_scale_percent << "\n";
    output << "audio_cue_volume_percent = " << audio_cue_volume_percent << "\n";
    output << "mouse_sensitivity_x_percent = " << mouse_sensitivity_x_percent << "\n";
    output << "mouse_sensitivity_y_percent = " << mouse_sensitivity_y_percent << "\n";
    output << "auto_enter = " << (auto_enter ? "true" : "false") << "\n";
    output << "debug_audio_cache = " << (debug_audio_cache ? "true" : "false") << "\n";
    output << "agent_alerts_enabled = " << (agent_alerts_enabled ? "true" : "false") << "\n";
    output << "agent_alerts_port = " << agent_alerts_port << "\n";
    output << "agent_notify_agents = [";
    for (std::size_t i = 0; i < agent_notify_agents.size(); ++i) {
        if (i) output << ", ";
        output << "\"" << TomlEscape(agent_notify_agents[i]) << "\"";
    }
    output << "]\n";
    output << "debug_audio_dir = \"" << TomlEscape(debug_audio_directory.string()) << "\"\n";
    if (!paired_devices.empty()) {
        output << "paired_device = [\n";
        for (const auto& entry : paired_devices) {
            output << "  \"" << TomlEscape(FormatPairedDeviceEntry(entry)) << "\",\n";
        }
        output << "]\n";
    }
    output << "\n[output]\n";
    output << "target = \"" << OutputTargetName(default_output_profile.target) << "\"\n";
    output << "transform = \"" << TextTransformName(default_output_profile.transform) << "\"\n";
    output << "translation_target = \"" << TomlEscape(default_output_profile.translation_target) << "\"\n";
    for (const auto& [device_id, profile] : device_output_profiles) {
        if (std::find(paired_device_ids.begin(), paired_device_ids.end(), device_id) == paired_device_ids.end()) {
            continue;
        }
        OutputProfile comparable = profile;
        comparable.target = default_output_profile.target;
        OutputProfile default_comparable = default_output_profile;
        if (comparable == default_comparable) continue;
        output << "\n[device." << device_id << ".output]\n";
        output << "transform = \"" << TextTransformName(profile.transform) << "\"\n";
        output << "translation_target = \"" << TomlEscape(profile.translation_target) << "\"\n";
    }
    output << "\n[button_gestures]\n";
    output << "primary_single = \"" << ButtonActionName(button_gestures.primary_single) << "\"\n";
    output << "primary_double = \"" << ButtonActionName(button_gestures.primary_double) << "\"\n";
    output << "primary_triple = \"" << ButtonActionName(button_gestures.primary_triple) << "\"\n";
    output << "primary_long = \"" << ButtonActionName(button_gestures.primary_long) << "\"\n";
    output << "secondary_single = \"" << ButtonActionName(button_gestures.secondary_single) << "\"\n";
    output << "secondary_double = \"" << ButtonActionName(button_gestures.secondary_double) << "\"\n";
    output << "secondary_triple = \"" << ButtonActionName(button_gestures.secondary_triple) << "\"\n";
    output << "secondary_long = \"" << ButtonActionName(button_gestures.secondary_long) << "\"\n";

    output << "\n[tilt_gestures]\n";
    output << "enabled = " << (tilt_gestures.enabled ? "true" : "false") << "\n";
    output << "left = \"" << ButtonActionName(tilt_gestures.left) << "\"\n";
    output << "right = \"" << ButtonActionName(tilt_gestures.right) << "\"\n";
    output << "forward = \"" << ButtonActionName(tilt_gestures.forward) << "\"\n";
    output << "back = \"" << ButtonActionName(tilt_gestures.back) << "\"\n";
}

std::string AppConfig::ActiveApiKey() const {
    if (asr_provider == AsrProvider::kOpenAI) return Trim(openai_api_key);
    return voicestick_api_key;
}

void AppConfig::SetActiveApiKey(std::string key) {
    switch (asr_provider) {
    case AsrProvider::kOpenAI: openai_api_key = std::move(key); break;
    case AsrProvider::kVoiceStickCloud: voicestick_api_key = std::move(key); break;
    }
}

std::string AppConfig::ActiveWebsocketUrl() const {
    if (asr_provider == AsrProvider::kOpenAI) return "wss://api.openai.com/v1/realtime?intent=transcription";
    auto url = Trim(voicestick_cloud_url);
    return url.empty() ? AppConfig{}.voicestick_cloud_url : url;
}

void AppConfig::SavePairedDevice(const PairedDeviceEntry& entry) {
    bool found = false;
    for (auto& existing : paired_devices) {
        if (existing.device_id == entry.device_id) {
            existing = entry;
            found = true;
            break;
        }
    }
    if (!found) {
        paired_devices.push_back(entry);
    }
    if (std::find(paired_device_ids.begin(), paired_device_ids.end(), entry.device_id) == paired_device_ids.end()) {
        paired_device_ids.push_back(entry.device_id);
    }
    Save();
}

void AppConfig::SavePairedDeviceInfo(const std::string& device_id,
                                     const std::string& hardware,
                                     const std::string& firmware_version) {
    bool found = false;
    for (auto& existing : paired_devices) {
        if (existing.device_id == device_id) {
            if (!hardware.empty()) existing.hardware = hardware;
            if (!firmware_version.empty()) existing.firmware_version = firmware_version;
            found = true;
            break;
        }
    }
    if (!found) {
        PairedDeviceEntry entry;
        entry.device_id = device_id;
        entry.hardware = hardware;
        entry.firmware_version = firmware_version;
        paired_devices.push_back(entry);
    }
    if (std::find(paired_device_ids.begin(), paired_device_ids.end(), device_id) == paired_device_ids.end()) {
        paired_device_ids.push_back(device_id);
    }
    Save();
}

void AppConfig::RemovePairedDevice(const std::string& device_id) {
    paired_devices.erase(
        std::remove_if(paired_devices.begin(), paired_devices.end(),
                       [&](const PairedDeviceEntry& e) { return e.device_id == device_id; }),
        paired_devices.end());
    paired_device_ids.erase(
        std::remove(paired_device_ids.begin(), paired_device_ids.end(), device_id),
        paired_device_ids.end());
    device_theme_colors.erase(device_id);
    device_overlay_positions.erase(device_id);
    device_output_profiles.erase(device_id);
    Save();
}

OutputProfile AppConfig::OutputProfileForDevice(const std::optional<std::string>& device_id) const {
    if (!device_id.has_value()) return default_output_profile;
    const auto normalized = BleProtocol::NormalizeDeviceId(*device_id);
    auto it = device_output_profiles.find(normalized);
    if (it == device_output_profiles.end()) return default_output_profile;
    OutputProfile profile = it->second;
    profile.target = default_output_profile.target;
    return profile;
}

std::string AsrProviderName(AsrProvider provider) {
    if (provider == AsrProvider::kOpenAI) return "openai";
    return "voicestick_cloud";
}

std::string AsrProviderDisplayName(AsrProvider provider) {
    if (provider == AsrProvider::kOpenAI) return "OpenAI 实时";
    return "VoiceStick 云端";
}

AsrProvider AsrProviderFromName(std::string_view name) {
    if (name == "openai") return AsrProvider::kOpenAI;
    return AsrProvider::kVoiceStickCloud;
}

std::string InteractionModeName(InteractionMode mode) {
    return mode == InteractionMode::kClickToTalk ? "click_to_talk" : "hold_to_talk";
}

InteractionMode InteractionModeFromName(std::string_view name) {
    return name == "click_to_talk" ? InteractionMode::kClickToTalk : InteractionMode::kHoldToTalk;
}

std::string OverlayThemeColorName(OverlayThemeColor color) {
    switch (color) {
    case OverlayThemeColor::kPink: return "pink";
    case OverlayThemeColor::kGreen: return "green";
    case OverlayThemeColor::kYellow: return "yellow";
    case OverlayThemeColor::kBlue: return "blue";
    case OverlayThemeColor::kPurple: return "purple";
    case OverlayThemeColor::kWhite:
    default:
        return "white";
    }
}

OverlayThemeColor OverlayThemeColorFromName(std::string_view name) {
    if (name == "pink") return OverlayThemeColor::kPink;
    if (name == "green") return OverlayThemeColor::kGreen;
    if (name == "yellow") return OverlayThemeColor::kYellow;
    if (name == "blue") return OverlayThemeColor::kBlue;
    if (name == "purple") return OverlayThemeColor::kPurple;
    return OverlayThemeColor::kWhite;
}

std::string OverlayThemeColorDisplayName(OverlayThemeColor color) {
    switch (color) {
    case OverlayThemeColor::kPink: return "粉色";
    case OverlayThemeColor::kGreen: return "绿色";
    case OverlayThemeColor::kYellow: return "黄色";
    case OverlayThemeColor::kBlue: return "蓝色";
    case OverlayThemeColor::kPurple: return "紫色";
    case OverlayThemeColor::kWhite:
    default:
        return "白色";
    }
}

std::string OverlayPositionName(OverlayPosition position) {
    switch (position) {
    case OverlayPosition::kTopLeft: return "top_left";
    case OverlayPosition::kTopRight: return "top_right";
    case OverlayPosition::kBottomLeft: return "bottom_left";
    case OverlayPosition::kBottomRight: return "bottom_right";
    case OverlayPosition::kCenter:
    default:
        return "center";
    }
}

OverlayPosition OverlayPositionFromName(std::string_view name) {
    if (name == "top_left") return OverlayPosition::kTopLeft;
    if (name == "top_right") return OverlayPosition::kTopRight;
    if (name == "bottom_left") return OverlayPosition::kBottomLeft;
    if (name == "bottom_right") return OverlayPosition::kBottomRight;
    return OverlayPosition::kCenter;
}

std::string OverlayPositionDisplayName(OverlayPosition position) {
    switch (position) {
    case OverlayPosition::kTopLeft: return "左上";
    case OverlayPosition::kTopRight: return "右上";
    case OverlayPosition::kBottomLeft: return "左下";
    case OverlayPosition::kBottomRight: return "右下";
    case OverlayPosition::kCenter:
    default:
        return "居中";
    }
}

std::string OverlaySizeName(OverlaySize size) {
    switch (size) {
    case OverlaySize::kTiny: return "tiny";
    case OverlaySize::kSmall: return "small";
    case OverlaySize::kLarge: return "large";
    case OverlaySize::kExtraLarge: return "extra_large";
    case OverlaySize::kStandard:
    default:
        return "standard";
    }
}

OverlaySize OverlaySizeFromName(std::string_view name) {
    if (name == "tiny") return OverlaySize::kTiny;
    if (name == "small") return OverlaySize::kSmall;
    if (name == "large") return OverlaySize::kLarge;
    if (name == "extra_large") return OverlaySize::kExtraLarge;
    return OverlaySize::kStandard;
}

std::string OverlaySizeDisplayName(OverlaySize size) {
    switch (size) {
    case OverlaySize::kTiny: return "特小";
    case OverlaySize::kSmall: return "小";
    case OverlaySize::kLarge: return "大";
    case OverlaySize::kExtraLarge: return "特大";
    case OverlaySize::kStandard:
    default:
        return "标准";
    }
}

int OverlaySizeScalePercent(OverlaySize size) {
    switch (size) {
    case OverlaySize::kTiny: return 70;
    case OverlaySize::kSmall: return 85;
    case OverlaySize::kLarge: return 125;
    case OverlaySize::kExtraLarge: return 150;
    case OverlaySize::kStandard:
    default:
        return 100;
    }
}

std::string OutputTargetName(OutputTarget target) {
    return target == OutputTarget::kSubtitle ? "subtitle" : "focused_app";
}

OutputTarget OutputTargetFromName(std::string_view name) {
    return name == "subtitle" ? OutputTarget::kSubtitle : OutputTarget::kFocusedApp;
}

std::string OutputTargetDisplayName(OutputTarget target) {
    return target == OutputTarget::kSubtitle ? "字幕" : "当前应用";
}

std::string TextTransformName(TextTransform transform) {
    if (transform == TextTransform::kRefine) return "polish";
    return transform == TextTransform::kTranslate ? "translate" : "original";
}

TextTransform TextTransformFromName(std::string_view name) {
    if (name == "refine" || name == "polish") return TextTransform::kRefine;
    return name == "translate" ? TextTransform::kTranslate : TextTransform::kOriginal;
}

std::string TextTransformDisplayName(TextTransform transform) {
    if (transform == TextTransform::kRefine) return "润色";
    return transform == TextTransform::kTranslate ? "翻译" : "原文";
}

std::string PolishLevelName(PolishLevel level) {
    return level == PolishLevel::kLight ? "light" : "standard";
}

PolishLevel PolishLevelFromName(std::string_view name) {
    return name == "light" ? PolishLevel::kLight : PolishLevel::kStandard;
}

std::string PolishLevelDisplayName(PolishLevel level) {
    return level == PolishLevel::kLight ? "轻度清理（本地）" : "标准润色（LLM）";
}

std::string PolishModeName(PolishMode mode) {
    return mode == PolishMode::kAuto ? "auto" : "manual";
}

PolishMode PolishModeFromName(std::string_view name) {
    return name == "manual" ? PolishMode::kManual : PolishMode::kAuto;
}

std::string PolishModeDisplayName(PolishMode mode) {
    return mode == PolishMode::kAuto ? "自动（按内容）" : "手动（按档位）";
}

std::vector<std::string> ParseDeviceIdList(std::string_view text) {
    std::vector<std::string> ids;
    std::size_t start = 0;
    while (start <= text.size()) {
        const auto comma = text.find(',', start);
        const auto part = text.substr(start, comma == std::string_view::npos ? text.size() - start : comma - start);
        auto id = BleProtocol::NormalizeDeviceId(part);
        if (!id.empty() && std::find(ids.begin(), ids.end(), id) == ids.end()) {
            ids.push_back(id);
        }
        if (comma == std::string_view::npos) break;
        start = comma + 1;
    }
    return ids;
}

std::vector<std::string> ParseHotwordList(std::string_view text) {
    std::vector<std::string> hotwords;
    std::set<std::string> seen_lower;
    auto lower = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    std::size_t start = 0;
    while (start <= text.size()) {
        auto end = text.find_first_of(",\r\n\t ", start);
        const auto part = text.substr(start, end == std::string_view::npos ? text.size() - start : end - start);
        auto hotword = Trim(std::string(part));
        if (!hotword.empty() && seen_lower.insert(lower(hotword)).second) {
            hotwords.push_back(std::move(hotword));
        }
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return hotwords;
}

} // namespace voicestick
namespace voicestick {
static std::string g_update_source = "Hkydzt/voicestick-air";
void SetUpdateSourceRuntime(const std::string& source) { g_update_source = source; }
std::string UpdateSourceRepo() {
    std::string s = g_update_source;
    while (!s.empty() && (s.back() == '/' || s.back() == ' ')) s.pop_back();
    if (s.rfind("http://", 0) == 0 || s.rfind("https://", 0) == 0) {
        const auto p = s.find("github.com/");
        if (p == std::string::npos) return "";  /* 非 github URL = 自定义 manifest 地址 */
        s = s.substr(p + 11);
    }
    if (s.size() > 4 && s.substr(s.size() - 4) == ".git") s.resize(s.size() - 4);
    const auto slash = s.find('/');
    if (slash == std::string::npos) return "";
    const auto rest = s.find('/', slash + 1);
    if (rest != std::string::npos) s.resize(rest);
    return s;
}
std::string UpdateSourceManifestUrl() {
    std::string s = g_update_source;
    if (s.rfind("http://", 0) == 0 || s.rfind("https://", 0) == 0) {
        if (s.find("github.com/") == std::string::npos) return s;  /* 直接 manifest URL */
    }
    return "https://github.com/" + UpdateSourceRepo() + "/releases/latest/download/manifest.json";
}
}
