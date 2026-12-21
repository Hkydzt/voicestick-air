#include "voice_stick_coordinator.h"
#include "mouse_udp.h"
#include "device_history.h"

#include <ctime>
#include <fstream>
#include <opus.h>
#include <cmath>

#include "log.h"
#include "version.h"
#include "../../shared/button_routing.h"

#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <format>
#include <chrono>
#include <utility>

namespace voicestick {

namespace {

void LogCoordinatorLine(const std::string& message) {
    LogCoordinator(message);
}

bool IsFirmwareManifestCompatible(const DeviceFirmwareInfo& info, const FirmwareManifest& manifest) {
    return IsFirmwareHardwareCompatible(info.hardware, info.current_version, manifest.hardware);
}

std::string NewConfirmationId() {
    std::array<unsigned char, 16> bytes{};
    if (BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        return {};
    }
    bytes[6] = (bytes[6] & 0x0f) | 0x40;
    bytes[8] = (bytes[8] & 0x3f) | 0x80;
    return std::format("{:02X}{:02X}{:02X}{:02X}-{:02X}{:02X}-{:02X}{:02X}-"
                       "{:02X}{:02X}-{:02X}{:02X}{:02X}{:02X}{:02X}{:02X}",
                       bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5],
                       bytes[6], bytes[7], bytes[8], bytes[9], bytes[10], bytes[11],
                       bytes[12], bytes[13], bytes[14], bytes[15]);
}

std::uint64_t SteadyNowMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

std::string AsrStartFailureMessage(const AsrClient& asr) {
    const auto message = asr.LastStartError();
    return message.empty() ? "语音识别启动失败" : message;
}

// Removes the last phrase from a draft. Chinese punctuation is the primary
// boundary for dictation; ASCII punctuation and newlines are accepted as well.
// The last remaining phrase (no preceding boundary) is cleared as well, so the
// draft can be shaken empty; an empty draft simply stops trimming.
bool TrimLastPhrase(std::string& text) {
    const auto trim_right = [](std::string& value) {
        const auto pos = value.find_last_not_of(" \t\r\n");
        if (pos == std::string::npos) {
            value.clear();
        } else {
            value.erase(pos + 1);
        }
    };
    trim_right(text);
    if (text.empty()) return false;

    static constexpr std::string_view kBoundaries[] = {
        "。", "！", "？", "；", "，", "、", "\n", "!", "?", ";", ",",
    };
    const auto view = std::string_view(text);

    // Skip the terminator of the final phrase. What remains before it is the
    // phrase to delete; the preceding boundary is what stays in the draft.
    std::size_t content_end = text.size();
    while (content_end > 0) {
        bool stripped = false;
        for (const auto boundary : kBoundaries) {
            if (content_end >= boundary.size() &&
                view.substr(content_end - boundary.size(), boundary.size()) == boundary) {
                content_end -= boundary.size();
                stripped = true;
                break;
            }
        }
        if (!stripped) break;
    }
    if (content_end == 0) return false;

    std::size_t boundary_end = 0;
    for (const auto boundary : kBoundaries) {
        const auto pos = view.rfind(boundary, content_end - 1);
        if (pos != std::string_view::npos && pos + boundary.size() <= content_end) {
            boundary_end = std::max(boundary_end, pos + boundary.size());
        }
    }
    if (boundary_end == 0) {
        // The last phrase is also the first one (no preceding boundary): clear
        // the whole draft so the first sentence can be deleted too.
        text.clear();
        return true;
    }

    text.erase(boundary_end);
    trim_right(text);
    return true;
}

// Strip surrounding whitespace + trailing punctuation so a stored deleted
// phrase can still be matched when ASR punctuation changes later.
std::string StripEdges(std::string text) {
    std::size_t begin = 0, end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' || text[begin] == '\n')) ++begin;
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' || text[end - 1] == '\n')) --end;
    text = text.substr(begin, end - begin);
    static const std::string kPunct[] = {"。", "，", "！", "？", "；", "、", "…", ".", ",", "!", "?", ";", ":"};
    bool stripped = true;
    while (stripped && !text.empty()) {
        stripped = false;
        for (const auto& p : kPunct) {
            if (text.size() >= p.size() && text.compare(text.size() - p.size(), p.size(), p) == 0) {
                text.erase(text.size() - p.size());
                stripped = true;
                break;
            }
        }
    }
    return text;
}

} // namespace

VoiceStickCoordinator::VoiceStickCoordinator(AppConfig config,
                                             std::shared_ptr<BleCentral> ble,
                                             std::unique_ptr<AsrClient> asr,
                                             VoiceStickUi* ui,
                                             InputInjector* input_injector,
                                             std::function<std::unique_ptr<AsrClient>(const AppConfig&)> asr_factory,
                                             std::function<void(std::function<void()>)> post_to_ui)
    : config_(std::move(config)),
      ble_(std::move(ble)),
      asr_(std::move(asr)),
      asr_factory_(std::move(asr_factory)),
      translator_(config_),
      post_to_ui_(std::move(post_to_ui)),
      ui_(ui),
      input_injector_(input_injector),
      debug_audio_recorder_(config_.debug_audio_cache, config_.debug_audio_directory),
      paired_device_ids_(config_.paired_device_ids) {
    for (const auto& entry : config_.paired_devices) {
        if (entry.device_id.empty()) continue;
        auto& info = firmware_info_by_device_id_[entry.device_id];
        info.hardware = entry.hardware;
        info.current_version = entry.firmware_version;
    }
}

VoiceStickCoordinator::~VoiceStickCoordinator() {
    alive_->store(false);
    heartbeat_run_ = false;
    if (heartbeat_thread_.joinable()) heartbeat_thread_.join();
    Shutdown();
    for (auto& [_, feed] : firmware_feeds_) {
        if (feed.worker.joinable()) feed.worker.join();
    }
    if (firmware_download_thread_.joinable()) {
        firmware_download_thread_.join();
    }
}

void VoiceStickCoordinator::HeartbeatWatchdogLoop() {
    int tick = 0;
    while (alive_->load() && heartbeat_run_) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        if (!alive_->load() || !heartbeat_run_) break;
        if (++tick < 5) continue;
        tick = 0;
        const std::uint64_t now = SteadyNowMs();
        std::lock_guard lock(heartbeat_mutex_);
        for (const auto& [device_id, last] : heartbeat_last_ms_) {
            if (heartbeat_missing_.count(device_id) != 0) continue;
            if (now - last > 15000) {
                heartbeat_missing_.insert(device_id);
                DeviceHistoryAppend(device_id, "unresponsive",
                                    "设备无响应: 超过15秒未收到心跳(可能死机/卡住)");
            }
        }
    }
}

static void TrimHistoryFile(const std::filesystem::path& path, std::size_t max_lines);

void VoiceStickCoordinator::Start() {
    TrimHistoryFile(AppConfig::ConfigDirectory() / L"history.tsv", 10);
    ble_->on_connection_change = [this](std::vector<ConnectedDevice> devices) {
        if (is_shutdown_) return;
        const auto is_disconnected = [&devices](const std::string& id) {
            return std::none_of(devices.begin(), devices.end(), [&id](const ConnectedDevice& device) {
                return device.id == id;
            });
        };
        {
            std::lock_guard lock(firmware_mutex_);
            for (auto& [device_id, info] : firmware_info_by_device_id_) {
                if (is_disconnected(device_id)) {
                    info.reported_on_connection = false;
                    info.buttons.reset();
                }
            }
        }
        {
            std::lock_guard lock(button_gesture_mutex_);
            std::erase_if(button_gesture_detectors_, [&](const auto& entry) { return is_disconnected(entry.first); });
        }
        std::erase_if(active_capture_utterance_, [&](const auto& entry) { return is_disconnected(entry.first); });
        if (gesture_device_ && is_disconnected(*gesture_device_)) EndGesture();
        std::erase_if(armed_hold_, is_disconnected);
        std::erase_if(game_primary_down_, is_disconnected);
        std::erase_if(device_imu_caps_, [&](const auto& entry) { return is_disconnected(entry.first); });
        if (shake_device_id_ && is_disconnected(*shake_device_id_)) {
            StopShakeConfirmation();
        }
        {
            std::lock_guard lock(heartbeat_mutex_);
            for (auto it = heartbeat_last_ms_.begin(); it != heartbeat_last_ms_.end();) {
                if (is_disconnected(it->first)) {
                    heartbeat_missing_.erase(it->first);
                    it = heartbeat_last_ms_.erase(it);
                } else {
                    ++it;
                }
            }
        }
        ui_->SetConnectedDevices(devices);
        HandleDisconnectedCaptures();
        RefreshFirmwareAvailability();
        if (session_state_ == SessionState::kPausedConfirmation && active_device_id_) {
            if (ble_->IsConnected(*active_device_id_)) RefreshDeviceUiState(*active_device_id_);
        } else if (session_state_ == SessionState::kReady) {
            ui_->SetStatus(paired_device_ids_.empty() ? "请配对 VoiceStick" : "就绪");
        }
    };
    ble_->on_connection_error = [this](std::string device_id, std::string message) {
        if (is_shutdown_) return;
        ui_->SetPairingError(device_id, message);
    };
    ble_->on_scan_error = [this](std::string message) {
        if (is_shutdown_) return;
        LogCoordinatorLine("BLE scan error: " + message);
        ui_->SetStatus("请打开蓝牙");
    };
    ble_->on_device_info = [this](std::string device_id, DeviceInfoResult info) {
        if (is_shutdown_) return;
        HandleDeviceInfo(info, device_id);
    };
    ble_->on_device_ready = [this](std::string device_id, DeviceInfoResult info) {
        if (is_shutdown_) return;
        HandleDeviceReady(info, device_id);
    };
    ble_->on_legacy_device_info = [this](std::string device_id, LegacyDeviceInfo info) {
        if (is_shutdown_) return;
        HandleLegacyDeviceInfo(info, device_id);
    };
    ble_->on_battery_changed = [this](std::string device_id, DeviceBatteryStatus battery) {
        if (is_shutdown_) return;
        ui_->SetDeviceBatteryStatus(device_id, battery);
    };
    ble_->on_heartbeat = [this](std::string device_id) {
        if (is_shutdown_) return;
        {
            std::lock_guard lock(heartbeat_mutex_);
            heartbeat_last_ms_[device_id] = SteadyNowMs();
            if (heartbeat_missing_.erase(device_id) > 0) {
                DeviceHistoryAppend(device_id, "heartbeat", "设备心跳恢复");
            }
        }
        if (!heartbeat_run_.exchange(true)) {
            heartbeat_thread_ = std::thread(&VoiceStickCoordinator::HeartbeatWatchdogLoop, this);
        }
    };
    ble_->on_button_event = [this](std::string device_id, std::string button, bool is_down, std::uint32_t timestamp_ms) {
        if (is_shutdown_) return;
        HandleButtonEvent(device_id, button, is_down, timestamp_ms);
    };
    ble_->on_button_gesture = [this](std::string device_id, std::string button, std::string gesture) {
        if (is_shutdown_) return;
        HandleButtonGesture(device_id, button, gesture);
    };
    ble_->on_tilt_gesture = [this](std::string device_id, std::string direction) {
        if (is_shutdown_) return;
        HandleTiltGesture(device_id, direction);
    };
    ble_->on_mouse_confirm = [this](std::string) {
        if (is_shutdown_) return;
        if (input_injector_) input_injector_->MouseButton(false);  // primary = left click
    };
    ble_->on_mouse_double = [this](std::string) {
        if (is_shutdown_) return;
        if (input_injector_) {
            input_injector_->MouseButton(false);
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            input_injector_->MouseButton(false);
        }
    };
    ble_->on_mouse_next = [this](std::string) {
        if (is_shutdown_) return;
        if (input_injector_) input_injector_->MouseButton(true);   // secondary = right click
    };
    ble_->on_mouse_prev = [this](std::string) {
        if (is_shutdown_) return;
        if (input_injector_) input_injector_->MouseWheelAtCursor(1);  // mouse mode: cursor-based
    };
    ble_->on_mouse_wheel = [this](std::string, int delta) {
        if (is_shutdown_) return;
        if (input_injector_) {
            /* Mouse mode scrolls wherever the cursor is; the normal-mode wheel
             * mode (hold primary) scrolls the focused input's window. */
            if (mouse_mode_) input_injector_->MouseWheelAtCursor(delta);
            else input_injector_->MouseWheel(delta);
        }
    };
    ble_->on_power_stats = [this](std::string, int ma, double mah, int pct, std::string state) {
        if (is_shutdown_) return;
        if (ui_) ui_->SetPowerStats(ma, mah, pct, state);
    };
    ble_->on_mouse_down = [this](std::string) {
        if (is_shutdown_) return;
        if (input_injector_) input_injector_->MouseLeftDown();
    };
    ble_->on_mouse_up = [this](std::string) {
        if (is_shutdown_) return;
        if (input_injector_) input_injector_->MouseLeftUp();
    };
    ble_->on_mouse_move = [this](std::string, int dx, int dy) {
        if (is_shutdown_) return;
        /* Apply user sensitivity (percent) with sub-pixel carry. */
        const double sx = (config_.mouse_sensitivity_x_percent > 0
                                ? config_.mouse_sensitivity_x_percent : 100) / 100.0;
        const double sy = (config_.mouse_sensitivity_y_percent > 0
                                ? config_.mouse_sensitivity_y_percent : 100) / 100.0;
        mouse_acc_x_ += dx * sx;
        mouse_acc_y_ += dy * sy;
        const int ox = static_cast<int>(mouse_acc_x_);
        const int oy = static_cast<int>(mouse_acc_y_);
        mouse_acc_x_ -= ox;
        mouse_acc_y_ -= oy;
        if ((ox != 0 || oy != 0) && input_injector_) input_injector_->MouseMove(ox, oy);
    };
    ble_->on_mouse_mode = [this](std::string device_id, bool on) {
        if (is_shutdown_) return;
        mouse_mode_ = on;
        if (on) {
            StopShakeConfirmation();  /* drop any accel-only stream, force gyro */
            StartShakeConfirmation(device_id, "accel_gyro", 100);
            /* BLE transport only. */
            if (mouse_udp_) mouse_udp_->Stop();
            ble_->SetMouseNet(device_id, "", 0);
        } else {
            StopShakeConfirmation();
            if (mouse_udp_) mouse_udp_->Stop();
        }
        mouse_acc_x_ = 0.0;
        mouse_acc_y_ = 0.0;
        LogCoordinatorLine(on ? "mouse mode ON" : "mouse mode OFF");
    };
    ble_->on_input_gap = [this](std::string device_id) {
        if (is_shutdown_) return;
        if (gesture_device_ == device_id) EndGesture();
        if (game_primary_down_.erase(device_id)) RestoreVoiceMode(device_id);
        std::lock_guard lock(button_gesture_mutex_);
        button_gesture_detectors_.erase(device_id);
    };
    ble_->on_audio_frame = [this](std::string device_id, AudioStreamFrame frame) {
        if (is_shutdown_) return;
        HandleAudioFrame(frame, device_id);
    };
    ble_->on_imu_frame = [this](std::string device_id, ImuStreamFrame frame) {
        if (is_shutdown_) return;
        HandleImuFrame(frame, device_id);
    };
    ble_->on_imu_closed = [this](const std::string& id) {
        if (gesture_device_ == id) EndGesture();
        if (shake_device_id_ == id) StopShakeConfirmation();
        if (!is_shutdown_ && armed_hold_.erase(id) && ble_->IsConnected(id)) SyncGesture(id);
    };
    ble_->on_stream_closed = [this](std::string device_id, std::uint16_t stream_id, std::string reason) {
        if (is_shutdown_) return;
        HandleStreamClosed(device_id, stream_id, reason);
    };
    ConfigureAsrCallbacks();
    ble_->Start();
    CheckFirmwareUpdates();
}

void VoiceStickCoordinator::Shutdown() {
    if (is_shutdown_) return;
    is_shutdown_ = true;
    EndGesture();
    StopShakeConfirmation();
    ble_->on_connection_change = nullptr;
    ble_->on_connection_error = nullptr;
    ble_->on_scan_error = nullptr;
    ble_->on_device_info = nullptr;
    ble_->on_device_ready = nullptr;
    ble_->on_legacy_device_info = nullptr;
    ble_->on_battery_changed = nullptr;
    ble_->on_button_event = nullptr;
    ble_->on_button_gesture = nullptr;
    ble_->on_input_gap = nullptr;
    ble_->on_audio_frame = nullptr;
    ble_->on_imu_frame = nullptr;
    ble_->on_stream_closed = nullptr;
    ble_->on_imu_closed = nullptr;
    asr_->Cancel();
    for (auto& [_, cycle] : subtitle_cycles_) {
        if (cycle->asr) cycle->asr->Cancel();
        cycle->debug_audio_recorder.Discard();
    }
    subtitle_cycles_.clear();
    active_subtitle_sessions_.clear();
    active_capture_utterance_.clear();
    ui_->HideSubtitles();
    FinishRecognitionCycle();
    active_session_id_.reset();
    active_device_id_.reset();
    pending_paste_state_ = {};
    debug_audio_recorder_.Discard();
    ble_->Shutdown();
}

void VoiceStickCoordinator::UpdateConfig(AppConfig config) {
    EndGesture();
    const bool was_recognizing = asr_started_ || active_session_id_.has_value() ||
                                 !pending_paste_state_.IsIdle() || !subtitle_cycles_.empty();
    if (was_recognizing) {
        StopShakeConfirmation();
        asr_->Cancel();
        for (auto& [_, cycle] : subtitle_cycles_) {
            if (cycle->asr) cycle->asr->Cancel();
            cycle->debug_audio_recorder.Discard();
        }
        subtitle_cycles_.clear();
        active_subtitle_sessions_.clear();
        active_capture_utterance_.clear();
        ui_->HideSubtitles();
        active_session_id_.reset();
        pending_paste_state_ = {};
        debug_audio_recorder_.Discard();
        FinishRecognitionCycle();
        EnterReady("config_update_cancel");
    }

    const bool interaction_changed = config_.interaction_mode != config.interaction_mode ||
        config_.voice_gesture_menu != config.voice_gesture_menu;
    config_ = std::move(config);
    {
        std::lock_guard lock(button_gesture_mutex_);
        button_gesture_detectors_.clear();
    }
    translator_ = LLMTranslationClient(config_);
    if (interaction_changed || was_recognizing) {
        for (const auto& device_id : ble_->ConnectedReadyDeviceIds()) {
            RestoreVoiceMode(device_id);
        }
    }
    debug_audio_recorder_ = DebugAudioRecorder(config_.debug_audio_cache, config_.debug_audio_directory);
    if (asr_factory_) {
        asr_ = asr_factory_(config_);
        ConfigureAsrCallbacks();
    }
    if (paired_device_ids_ != config_.paired_device_ids) {
        paired_device_ids_ = config_.paired_device_ids;
        ui_->SetPairedDeviceIds(paired_device_ids_);
        ble_->UpdatePairedDeviceIds(paired_device_ids_);
        CheckFirmwareUpdates();
    }
    // Tilt gestures are detected on the firmware; the client must NOT keep an IMU
    // stream open just for tilt, otherwise the device stays "busy" forever (no
    // screen timeout) and wastes power. Only stop any leftover stream.
    if (!config_.tilt_gestures.enabled && session_state_ == SessionState::kReady) {
        StopShakeConfirmation();
    }
}

void VoiceStickCoordinator::ReconnectPairedDevices() {
    ble_->UpdatePairedDeviceIds(paired_device_ids_);
}

void VoiceStickCoordinator::ConnectPairedDevice(const std::string& device_id,
                                                std::uint64_t bluetooth_address,
                                                BluetoothAddressKind address_kind,
                                                const std::string& name) {
    ble_->ConnectPairedDevice(device_id, bluetooth_address, address_kind, name);
}

void VoiceStickCoordinator::PairDevice(const std::string& device_id,
                                       std::uint64_t bluetooth_address,
                                       BluetoothAddressKind address_kind,
                                       const std::string& name) {
    ble_->PairDevice(device_id, bluetooth_address, address_kind, name);
}

void VoiceStickCoordinator::CancelPendingConnect(const std::string& device_id) {
    ble_->CancelPendingConnect(device_id);
}

void VoiceStickCoordinator::ConfirmPairedDeviceIds(const std::vector<std::string>& device_ids,
                                                   const std::string& device_id) {
    paired_device_ids_ = device_ids;
    config_.paired_device_ids = device_ids;
    ui_->SetPairedDeviceIds(paired_device_ids_);
    ui_->SetStatus(paired_device_ids_.empty() ? "请配对 VoiceStick" : "就绪");
    std::string hardware;
    {
        std::lock_guard lock(firmware_mutex_);
        if (const auto info = firmware_info_by_device_id_.find(device_id); info != firmware_info_by_device_id_.end()) {
            hardware = info->second.hardware;
        }
    }
    if (hardware.empty()) {
        CheckFirmwareUpdates();
    } else {
        CheckFirmwareFeed(hardware, true);
        RefreshFirmwareAvailability();
    }
}

void VoiceStickCoordinator::RemovePairedDevice(const std::string& device_id) {
    auto it = std::find(paired_device_ids_.begin(), paired_device_ids_.end(), device_id);
    if (it == paired_device_ids_.end()) return;
    paired_device_ids_.erase(it);
    config_.paired_device_ids = paired_device_ids_;
    config_.device_output_profiles.erase(device_id);
    if (std::ranges::any_of(subtitle_cycles_, [&device_id](const auto& entry) {
            return entry.first.first == device_id;
        })) {
        CancelSubtitleCyclesForDevice(device_id, "forget_device");
    }
    if (last_recoverable_device_id_ == device_id) last_recoverable_device_id_.reset();
    {
        std::lock_guard lock(firmware_mutex_);
        firmware_info_by_device_id_.erase(device_id);
    }
    if (active_device_id_.has_value() && *active_device_id_ == device_id) {
        // The active recording cycle was tied to the device we just forgot;
        // reset transient session state so a stale frame can't run the rest
        // of the pipeline against a torn-down session.
        asr_->Cancel();
        debug_audio_recorder_.Discard();
        active_session_id_.reset();
        pending_paste_state_ = {};
        FinishRecognitionCycle();
        EnterReady("forget_active_device");
    }
    LogCoordinatorLine("forget paired device VS-" + device_id);
    ui_->SetPairedDeviceIds(paired_device_ids_);
    ble_->UpdatePairedDeviceIds(paired_device_ids_);
    RefreshFirmwareAvailability();
    ui_->SetStatus(paired_device_ids_.empty() ? "请配对 VoiceStick" : "就绪");
}

bool VoiceStickCoordinator::RestoreLastInputConfirmation() {
    return RestoreLastInputConfirmation(last_recoverable_device_id_);
}

bool VoiceStickCoordinator::IsIdleForFirmwareReminder() const {
    return !is_shutdown_ && !gesture_.Visible() && session_state_ == SessionState::kReady && !active_device_id_ &&
           pending_paste_state_.IsIdle() && subtitle_cycles_.empty();
}

void VoiceStickCoordinator::UpdateFirmwareFromFile(
    const std::string& device_id,
    ByteVector image,
    std::function<void(FirmwareUpdateProgress)> progress,
    std::function<void(bool, std::string)> completion) {
    if (!ble_->IsConnected(device_id)) {
        completion(false, "请先连接设备再更新固件。");
        return;
    }
    if (image.empty()) {
        completion(false, "固件文件为空。");
        return;
    }
    {
        std::lock_guard lock(firmware_transfer_mutex_);
        if (firmware_download_in_flight_) {
            completion(false, "固件更新已在进行中。");
            return;
        }
        firmware_download_in_flight_ = true;
    }
    LogCoordinatorLine("firmware local image bytes=" + std::to_string(image.size()));
    auto finish = [this, completion = std::move(completion)](bool ok, std::string message) mutable {
        {
            std::lock_guard lock(firmware_transfer_mutex_);
            firmware_download_in_flight_ = false;
        }
        completion(ok, std::move(message));
    };
    ble_->UpdateFirmware(std::move(image), device_id, std::move(progress), std::move(finish));
}

void VoiceStickCoordinator::UpdateFirmwareFromLatest(
    const std::string& device_id,
    std::function<void(FirmwareUpdateProgress)> progress,
    std::function<void(bool, std::string)> completion,
    bool allow_same_or_older) {
    std::optional<FirmwareManifest> manifest;
    DeviceFirmwareInfo device_info;
    std::string validation_error;
    {
        std::lock_guard lock(firmware_mutex_);
        const auto info = firmware_info_by_device_id_.find(device_id);
        if (info != firmware_info_by_device_id_.end()) {
            device_info = info->second;
            const auto url = FirmwareManifestClient::ManifestUrlForHardware(device_info.hardware);
            if (const auto feed = firmware_feeds_.find(url); feed != firmware_feeds_.end() &&
                !feed->second.is_checking && feed->second.error_message.empty()) {
                manifest = feed->second.manifest;
            }
        }
        if (!device_info.reported_on_connection) {
            validation_error = "请连接设备并等待其上报固件版本。";
        } else if (!manifest) {
            validation_error = "固件更新清单尚未加载。";
        } else if (!IsFirmwareManifestCompatible(device_info, *manifest) ||
                   (!allow_same_or_older &&
                    !FirmwareVersion::IsOlderThan(device_info.current_version, manifest->version))) {
            validation_error = "此设备没有更新的固件。";
        } else if (device_info.requires_input_firmware && FirmwareVersion::IsOlderThan(
                       manifest->version, AppConfig::minimum_compatible_firmware_version)) {
            validation_error = "暂时没有支持此版本 VoiceStick 的固件更新。";
        } else if (manifest->CheckWindowsAppVersion(VOICESTICK_VERSION_STR) ==
                   FirmwareAppCompatibility::kAppUpdateRequired) {
            validation_error = "请先将 VoiceStick 更新到 " + manifest->minimum_windows_app_version +
                               " 或更高版本，再更新固件。";
        }
    }
    if (!validation_error.empty()) {
        completion(false, std::move(validation_error));
        return;
    }
    if (!ble_->IsConnected(device_id)) {
        completion(false, "请先连接设备再更新固件。");
        return;
    }
    bool already_downloading = false;
    {
        std::lock_guard lock(firmware_transfer_mutex_);
        already_downloading = firmware_download_in_flight_;
        if (!already_downloading) {
            firmware_download_in_flight_ = true;
            firmware_download_cancelled_ = false;
        }
    }
    if (already_downloading) {
        completion(false, "固件下载已在进行中。");
        return;
    }
    if (firmware_download_thread_.joinable()) firmware_download_thread_.join();

    firmware_download_thread_ = std::thread([
        this, alive = alive_, device_id, device_info = std::move(device_info), manifest = std::move(*manifest),
        progress = std::move(progress), completion = std::move(completion)]() mutable {
        std::string error;
        FirmwareManifestClient client(FirmwareManifestClient::ManifestUrlForHardware(manifest.hardware));
        auto image = client.DownloadOtaSync(manifest, error);
        bool same_device = false;
        {
            std::lock_guard lock(firmware_mutex_);
            const auto current = firmware_info_by_device_id_.find(device_id);
            same_device = current != firmware_info_by_device_id_.end() && current->second.reported_on_connection &&
                          current->second.device_uuid == device_info.device_uuid &&
                          current->second.current_version == device_info.current_version &&
                          IsFirmwareManifestCompatible(current->second, manifest);
        }
        {
            std::lock_guard lock(firmware_transfer_mutex_);
            firmware_download_in_flight_ = false;
            if (!alive->load()) return;
            if (firmware_download_cancelled_) {
                error = "固件更新已取消。";
            } else if (!image) {
                if (error.empty()) error = "固件下载失败。";
            } else if (!same_device || !ble_->IsConnected(device_id)) {
                error = "固件下载期间设备发生变化或断开连接。";
            } else {
                ble_->UpdateFirmware(std::move(*image), device_id, std::move(progress), std::move(completion));
                return;
            }
        }
        completion(false, std::move(error));
    });
}

void VoiceStickCoordinator::UpdateFirmwareOverWifi(
    const std::string& device_id,
    const std::string& url,
    const std::string& sha256,
    std::uint32_t size,
    std::function<void(FirmwareUpdateProgress)> progress,
    std::function<void(bool, std::string)> completion) {
    if (!ble_->IsConnected(device_id)) {
        completion(false, "请先连接设备再更新固件。");
        return;
    }
    if (url.empty() || size == 0) {
        completion(false, "WiFi 固件更新参数无效。");
        return;
    }
    {
        std::lock_guard lock(firmware_transfer_mutex_);
        if (firmware_download_in_flight_) {
            completion(false, "固件更新已在进行中。");
            return;
        }
        firmware_download_in_flight_ = true;
        firmware_download_cancelled_ = false;
    }
    LogCoordinatorLine("firmware wifi url=" + url + " size=" + std::to_string(size));
    auto finish = [this, completion = std::move(completion)](bool ok, std::string message) mutable {
        {
            std::lock_guard lock(firmware_transfer_mutex_);
            firmware_download_in_flight_ = false;
        }
        completion(ok, std::move(message));
    };
    ble_->UpdateFirmwareOverWifi(device_id, url, sha256, size, std::move(progress), std::move(finish));
}

void VoiceStickCoordinator::CancelFirmwareUpdate() {
    {
        std::lock_guard lock(firmware_transfer_mutex_);
        if (firmware_download_in_flight_) firmware_download_cancelled_ = true;
    }
    ble_->CancelFirmwareUpdate();
}

void VoiceStickCoordinator::ConfigureAsrCallbacks() {
    asr_->on_partial = [this](std::string text) {
        if (session_state_ != SessionState::kRecording && !IsWaitingForFinalText()) return;
        if (!text.empty() && gesture_device_) EndGesture();
        const std::string display = UpdateLivePartial(text);
        ui_->ShowPartial(display, active_device_id_);
        if (ShouldSendPartialToDevice()) {
            SendUiStateForActiveDevice("thinking", display);
        }
    };
    asr_->on_segment = [this](AsrSegment segment) {
        HandleDefiniteSegment(segment);
    };
    asr_->on_final = [this](AsrFinalResult result) {
        if (gesture_.Visible()) return;
        FinishWithFinalText(result);
    };
    asr_->on_error = [this](std::string message, std::string partial_text) {
        std::lock_guard lock(audio_mutex_);
        if (is_shutdown_ || !asr_started_ || pasted_final_text_) return;
        FinishWithAsrError(message, partial_text);
    };
    asr_->on_upgrade_url = [this](std::string url, std::string message) {
        if (!is_showing_asr_error_) return;
        const auto device_id = active_device_id_;
        RecoverFromAsrError(false);
        ui_->ShowCloudUpgrade(message, url, device_id);
    };
}

void VoiceStickCoordinator::ConfigureSubtitleAsrCallbacks(SubtitleCycle* cycle) {
    if (!cycle || !cycle->asr) return;
    const auto device_id = cycle->device_id;
    const auto session_id = cycle->session_id;
    cycle->asr->on_partial = [this, device_id, session_id](std::string text) {
        auto* cycle = FindSubtitleCycle(device_id, session_id);
        if (!cycle || !CanUpdateOverlayForSubtitleCycle(device_id, session_id)) return;
        ui_->ShowPartial(text, device_id);
        if (ShouldSendSubtitlePartialToDevice(cycle)) {
            SendDisplayState("thinking", text, device_id);
        }
    };
    cycle->asr->on_segment = [this, device_id, session_id](AsrSegment segment) {
        if (!IsActiveSubtitleCycle(device_id, session_id)) return;
        HandleSubtitleDefiniteSegment(segment, device_id);
    };
    cycle->asr->on_final = [this, device_id, session_id](AsrFinalResult result) {
        FinishSubtitleCycleWithFinalText(device_id, session_id, result);
    };
    cycle->asr->on_error = [this, device_id, session_id](std::string message, std::string) {
        FinishSubtitleCycleWithError(device_id, session_id, message);
    };
    cycle->asr->on_upgrade_url = [this, device_id](std::string url, std::string message) {
        SendDisplayState("ready", "", device_id);
        ui_->ShowCloudUpgrade(message, url, device_id);
    };
}

void VoiceStickCoordinator::HandleDeviceInfo(const DeviceInfoResult& info, const std::string& device_id) {
    if (info.imu) {
        device_imu_caps_[device_id] = *info.imu;
    } else if (info.hardware == "stick_s3" || info.hardware == "m5stack_stick_s3" ||
               info.hardware == "magiclick_2p5") {
        /* Some firmware/OTA paths omit the imu block from device.info; these
         * boards have BMI270-class accel and still support shake-to-delete. */
        DeviceImuCapabilities fallback;
        fallback.accel_lsb_per_g = 8192;
        fallback.gyro_lsb_per_dps = 16.384;
        fallback.max_rate_hz = 100;
        fallback.has_gyro = true;
        device_imu_caps_[device_id] = fallback;
    } else {
        device_imu_caps_.erase(device_id);
    }
    if (info.battery) {
        ui_->SetDeviceBatteryStatus(device_id, *info.battery);
    }
    DeviceInfo device;
    {
        std::lock_guard lock(firmware_mutex_);
        auto& entry = firmware_info_by_device_id_[device_id];
        if (!info.hardware.empty()) entry.hardware = info.hardware;
        if (!info.firmware_version.empty()) entry.current_version = info.firmware_version;
        if (!info.device_uuid.empty()) entry.device_uuid = info.device_uuid;
        entry.reported_on_connection = true;
        entry.requires_input_firmware = !info.SupportsProtocolV2();
        if (entry.requires_input_firmware) {
            entry.buttons.reset();
        } else {
            entry.buttons = info.buttons;
        }
        device = DeviceInfo{device_id, entry.hardware, entry.current_version, entry.buttons};
    }
    ui_->SetDeviceInfo(device);
    if (!info.hardware.empty()) {
        CheckFirmwareFeed(info.hardware, false);
        RefreshFirmwareAvailability();
    }
}

void VoiceStickCoordinator::HandleLegacyDeviceInfo(const LegacyDeviceInfo& info, const std::string& device_id) {
    device_imu_caps_.erase(device_id);
    DeviceInfo device;
    {
        std::lock_guard lock(firmware_mutex_);
        auto& entry = firmware_info_by_device_id_[device_id];
        if (!info.hardware.empty()) entry.hardware = info.hardware;
        if (!info.firmware_version.empty()) entry.current_version = info.firmware_version;
        if (!info.device_uuid.empty()) entry.device_uuid = info.device_uuid;
        entry.reported_on_connection = true;
        entry.requires_input_firmware = true;
        entry.buttons.reset();
        device = DeviceInfo{device_id, entry.hardware, entry.current_version, std::nullopt};
    }
    ui_->SetDeviceInfo(device);
    if (!info.hardware.empty()) {
        CheckFirmwareFeed(info.hardware, false);
        RefreshFirmwareAvailability();
    }
}

void VoiceStickCoordinator::HandleDeviceReady(const DeviceInfoResult&, const std::string& device_id) {
    RestoreVoiceMode(device_id);
}

void VoiceStickCoordinator::RestoreVoiceMode(const std::string& device_id) {
    if (motion_bridge_ && motion_bridge_->OwnsDevice(device_id)) return;
    /* While an utterance is still being transcribed or polished the microphone
     * must stay closed, otherwise the device keeps streaming audio that ends up
     * in the next utterance. */
    if (session_state_ == SessionState::kFinalizing && active_device_id_ == device_id) {
        ble_->StopAudioIn(device_id);
        SendUiStateForActiveDevice("thinking");
        return;
    }
    if ((session_state_ == SessionState::kPendingConfirmation ||
         session_state_ == SessionState::kPausedConfirmation) &&
        active_device_id_ == device_id) {
        ble_->StopAudioIn(device_id);
        RefreshDeviceUiState(device_id);
        if (session_state_ == SessionState::kPausedConfirmation) {
            StartShakeConfirmation(device_id);
        }
        return;
    }
    ble_->StartAudioIn(device_id, config_.interaction_mode);
    SyncGesture(device_id);
    SendDisplayState("ready", "", device_id);
}

bool VoiceStickCoordinator::CanUseDeviceInput(const std::string& device_id) {
    std::lock_guard lock(firmware_mutex_);
    const auto info = firmware_info_by_device_id_.find(device_id);
    return info != firmware_info_by_device_id_.end() && info->second.reported_on_connection &&
           !info->second.requires_input_firmware;
}

void VoiceStickCoordinator::HandleButtonEvent(const std::string& device_id,
                                              const std::string& button,
                                              bool is_down,
                                              std::uint32_t timestamp_ms) {
    if (!CanUseDeviceInput(device_id)) return;
    if (motion_bridge_ && motion_bridge_->HandleButton(device_id, button, is_down, timestamp_ms)) return;
    if (gesture_.Visible() && gesture_device_ != device_id) return;
    if (gesture_device_ == device_id && gesture_.Visible()) {
        if (button == "primary" && !is_down) EndGesture(true);
        else if (button == "secondary" && is_down) EndGesture();
        return;
    }
    if (button == "primary") {
        // Press-type is detected in firmware; no client-side gesture timing.
        // Capture start/stop is the record_toggle action and now goes through
        // the single ButtonRouter (audio.capture_toggle RPC) on button.gesture.
        if (is_down) {
            if (HandleFrontButtonDuringPendingPaste(device_id)) return;
            if (session_state_ != SessionState::kReady && !active_capture_utterance_.contains(device_id)) {
                RefreshDeviceUiState(device_id);
            }
        }
    } else if (button == "secondary") {
        // Secondary button gestures now arrive from firmware via on_button_gesture.
    }
}

void VoiceStickCoordinator::HandleButtonGesture(const std::string& device_id,
                                                const std::string& button,
                                                const std::string& gesture) {
    if (motion_bridge_ && motion_bridge_->OwnsDevice(device_id)) return;
    if (is_shutdown_) return;
    // Pressing/handling the device tilts it; ignore tilt for a short window and
    // re-arm the tilt detector so button actions are not disturbed.
    tilt_suppress_until_ms_ = SteadyNowMs() + 900;
    tilt_detector_.Reset();
    if (gesture == "long_up") {
        if (task_switch_active_) {
            if (input_injector_) input_injector_->TaskSwitchEnd();
            task_switch_active_ = false;
            ble_->StopImu(device_id);
            task_switch_device_.clear();
            task_switch_tracker_ = GestureTracker();
        }
        if (wheel_mode_active_) {
            ble_->SetWheelMode(device_id, false);
            wheel_mode_active_ = false;
        }
        return;
    }
    std::optional<ButtonId> id;
    if (button == "primary") {
        id = ButtonId::kPrimary;
    } else if (button == "secondary") {
        id = ButtonId::kSecondary;
    }
    if (!id) return;

    std::optional<ButtonGesture> g;
    if (gesture == "single") {
        g = ButtonGesture::kSingleClick;
    } else if (gesture == "double") {
        g = ButtonGesture::kDoubleClick;
    } else if (gesture == "triple") {
        g = ButtonGesture::kTripleClick;
    } else if (gesture == "long_start" || gesture == "long") {
        g = ButtonGesture::kLongPress;
    } else {
        return;  // long_up and unknown gestures are ignored
    }

    ButtonGestureEvent event;
    event.button = *id;
    event.gesture = *g;
    DispatchButtonGesture(device_id, event);
}

void VoiceStickCoordinator::FeedButtonGesture(const std::string& device_id, ButtonId button, bool is_down) {
    const auto now = SteadyNowMs();
    std::optional<ButtonGestureEvent> emitted;
    {
        std::lock_guard lock(button_gesture_mutex_);
        auto& detector = button_gesture_detectors_[device_id];
        if (is_down) {
            detector.Press(button, now, &emitted);
        } else {
            emitted = detector.Release(button, now);
        }
    }
    if (emitted) DispatchButtonGesture(device_id, *emitted);
}

void VoiceStickCoordinator::PollButtonGestures(std::uint64_t now_ms) {
    const auto now = now_ms == 0 ? SteadyNowMs() : now_ms;
    std::vector<std::pair<std::string, ButtonGestureEvent>> emitted;
    {
        std::lock_guard lock(button_gesture_mutex_);
        for (auto& [device_id, detector] : button_gesture_detectors_) {
            while (auto event = detector.Tick(now)) {
                emitted.emplace_back(device_id, *event);
            }
        }
    }
    for (const auto& [device_id, event] : emitted) {
        DispatchButtonGesture(device_id, event);
    }
}

void VoiceStickCoordinator::DispatchButtonGesture(const std::string& device_id,
                                                   const ButtonGestureEvent& event) {
    const ButtonContext context = pending_paste_state_.IsIdle()
                                      ? ButtonContext::kNormal
                                      : ButtonContext::kConfirmation;
    const auto action = ResolveButtonGesture(context, config_.button_gestures, event.button, event.gesture);
    if (action == ButtonAction::kNone) return;
    LogCoordinatorLine("button route " + std::string(ButtonContextName(context)) + " " +
                       std::string(ButtonGestureName(event.gesture)) + " -> " + ButtonActionName(action));
    ExecuteButtonAction(device_id, action, event.gesture);
}

void VoiceStickCoordinator::ExecuteButtonAction(const std::string& device_id, ButtonAction action,
                                                ButtonGesture gesture) {
    switch (action) {
    case ButtonAction::kCancelRestore:
        HandleSecondaryButtonClick(device_id);
        break;
    case ButtonAction::kRestoreLastInput:
        RestoreLastInputConfirmation(device_id);
        break;
    case ButtonAction::kOpenSettings:
    case ButtonAction::kToggleInteractionMode:
        if (on_button_gesture_action) on_button_gesture_action(action, device_id);
        break;
    case ButtonAction::kFocusNextInput:
        if (input_injector_) input_injector_->FocusNextInputField();
        break;
    case ButtonAction::kSwitchTask:
        if (input_injector_) {
            if (gesture == ButtonGesture::kLongPress) {
                input_injector_->TaskSwitchBegin();  // hold: switcher stays until release
                task_switch_active_ = true;
                task_switch_device_ = device_id;
                task_switch_tracker_ = GestureTracker();
                task_switch_tracker_.OpenNow();
                task_switch_renew_ms_ = 0;
                /* 手势菜单同款陀螺仪转角检测（50Hz 6axis IMU）替代固件倾角 */
                ble_->StartImu(device_id, "6axis", 50, 5000);
            } else {
                input_injector_->SwitchTask();       // quick switch for click gestures
            }
        }
        break;
    case ButtonAction::kSaveApp:
        /* Capture happens here, on a gesture, while the user's real app is
         * foreground. The tray menu cannot do this: opening it steals focus. */
        if (on_save_app) on_save_app(device_id);
        break;
    case ButtonAction::kSwitchApp: {
        /* Whitelist cycling: activate the next running app from saved_apps.
         * Unlike kSwitchTask this never touches the OS Alt+Tab stack. */
        if (!input_injector_ || config_.saved_apps.empty()) {
            LogCoordinatorLine("switch_app skipped: no saved apps configured");
            break;
        }
        if (auto switched = input_injector_->SwitchApp(config_.saved_apps)) {
            LogCoordinatorLine("switch_app -> " + *switched);
        } else {
            LogCoordinatorLine("switch_app found no running target");
        }
        break;
    }
    case ButtonAction::kTaskNext:
        /* Always a bare Tab: moves to the next focusable item / tab in the app,
         * or the next entry when an Alt-held task switcher is open. */
        if (input_injector_) input_injector_->TaskSwitchStep(true);
        break;
    case ButtonAction::kTaskPrev:
        /* Always a bare Shift+Tab. */
        if (input_injector_) input_injector_->TaskSwitchStep(false);
        break;
    case ButtonAction::kRecordToggle:
        ble_->ToggleAudioCapture(device_id);
        break;
    case ButtonAction::kConfirmPaste:
        suppress_reopen_until_ms_ = SteadyNowMs() + 700;
        ConfirmPendingPaste();
        break;
    case ButtonAction::kDismissConfirmation:
        suppress_reopen_until_ms_ = SteadyNowMs() + 700;
        DismissPendingConfirmation();
        break;
    case ButtonAction::kToggleMouseMode:
        ble_->SetMouseMode(device_id, !mouse_mode_);
        break;
    case ButtonAction::kWheelMode:
        if (gesture == ButtonGesture::kLongPress) {
            wheel_mode_active_ = true;
            ble_->SetWheelMode(device_id, true);
        }
        break;
    case ButtonAction::kGestureMenu:
        ArmGesture(device_id);
        break;
    case ButtonAction::kNone:
        break;
    }
}

void VoiceStickCoordinator::ExecuteTiltAction(const std::string& device_id, TiltDirection direction) {
    ButtonAction action = ButtonAction::kNone;
    switch (direction) {
    case TiltDirection::kLeft: action = config_.tilt_gestures.left; break;
    case TiltDirection::kRight: action = config_.tilt_gestures.right; break;
    case TiltDirection::kForward: action = config_.tilt_gestures.forward; break;
    case TiltDirection::kBack: action = config_.tilt_gestures.back; break;
    }
    if (action == ButtonAction::kNone) return;
    LogCoordinatorLine("tilt -> " + std::string(ButtonActionName(action)));
    ExecuteButtonAction(device_id, action, ButtonGesture::kSingleClick);
}

void VoiceStickCoordinator::HandleTiltGesture(const std::string& device_id, const std::string& direction) {
    if (!config_.tilt_gestures.enabled) return;
    if (session_state_ != SessionState::kReady) return;
    std::optional<TiltDirection> d;
    if (direction == "left") {
        d = TiltDirection::kLeft;
    } else if (direction == "right") {
        d = TiltDirection::kRight;
    } else if (direction == "forward") {
        d = TiltDirection::kForward;
    } else if (direction == "back") {
        d = TiltDirection::kBack;
    } else {
        return;
    }
    ExecuteTiltAction(device_id, *d);
}

void VoiceStickCoordinator::HandleSecondaryButtonClick(const std::string& device_id) {
    if (const auto active = active_subtitle_sessions_.find(device_id); active != active_subtitle_sessions_.end()) {
        CancelSubtitleCycle(device_id, active->second, "secondary_cancel");
        return;
    }
    if (std::any_of(subtitle_cycles_.begin(), subtitle_cycles_.end(),
                    [&](const auto& entry) { return entry.first.first == device_id; })) {
        CancelSubtitleCyclesForDevice(device_id, "secondary_cancel");
        return;
    }
    CancelPendingPaste(device_id);
}

void VoiceStickCoordinator::HandlePrimaryButtonDown(std::uint32_t session_id, const std::string& device_id,
                                                   std::uint32_t start_timestamp_ms) {
    if (config_.default_output_profile.target == OutputTarget::kSubtitle) {
        HandleSubtitlePrimaryButtonDown(session_id, device_id, start_timestamp_ms);
        return;
    }
    if (is_showing_asr_error_) RecoverFromAsrError();
    if (session_state_ == SessionState::kRecording && active_device_id_ == device_id) {
        // The device can only send a new START after ending its previous capture.
        CancelRecognitionInProgress();
    }
    if (session_state_ != SessionState::kReady || active_device_id_.has_value()) {
        RefreshDeviceUiState(device_id);
        return;
    }
    {
        std::lock_guard lock(audio_mutex_);
        active_session_id_ = session_id;
        active_device_id_ = device_id;
        capture_clock_ = CaptureClock{start_timestamp_ms};
        received_audio_frames_ = 0;
        last_audio_seq_.reset();
        buffered_ogg_chunks_.clear();
        asr_started_ = false;
        sent_final_audio_chunk_ = false;
        pasted_final_text_ = false;
        pending_paste_state_ = {};
        is_showing_asr_error_ = false;
        ResetLivePartial();
        ogg_muxer_.Reset();
        debug_audio_recorder_.Start(device_id, session_id);
        SetSessionState(SessionState::kRecording, "primary_down");
    }
    meter_.reset(opus_decoder_create(16000, 1, nullptr), opus_decoder_destroy);
    ui_->ShowListening(OutputProfileForDevice(active_device_id_), active_device_id_);
    SendUiStateForActiveDevice("recording");
    // Keep the IMU stream alive while the user is speaking so a shake can
    // remove the current last phrase before the final transcript arrives.
    StartShakeConfirmation(device_id);
}

void VoiceStickCoordinator::HandleCaptureStop(std::uint32_t session_id, const std::string& device_id,
                                              std::string_view reason, std::optional<std::uint32_t> timestamp_ms) {
    if (auto* cycle = FindSubtitleCycle(device_id, session_id)) {
        if (cycle->waiting_for_audio_end || cycle->sent_final_audio_chunk) return;
        cycle->capture_clock.Stop(timestamp_ms);
        BeginWaitingForSubtitleAudioEnd(cycle, reason);
        if (config_.interaction_mode == InteractionMode::kHoldToTalk) {
            FinishSubtitleAudioInput(cycle);
        }
        return;
    }
    std::lock_guard lock(audio_mutex_);
    if (session_state_ != SessionState::kRecording ||
        active_session_id_ != session_id || active_device_id_ != device_id) return;
    capture_clock_.Stop(timestamp_ms);
    BeginWaitingForAudioEnd(reason);
}

void VoiceStickCoordinator::HandleAudioFrame(const AudioStreamFrame& frame, const std::string& device_id) {
    if (!CanUseDeviceInput(device_id)) return;
    if (motion_bridge_ && motion_bridge_->OwnsDevice(device_id)) return;
    if (gesture_.Visible() || game_primary_down_.contains(device_id)) return;
    if (frame.IsEnd() && gesture_device_ == device_id) EndGesture();
    const auto t0 = std::chrono::steady_clock::now();

    if (frame.IsStart()) {
        if (!pending_paste_state_.IsIdle()) return;
        std::uint32_t utterance_id = next_utterance_id_++;
        if (next_utterance_id_ == 0) next_utterance_id_ = 1;
        active_capture_utterance_[device_id] = utterance_id;
        HandlePrimaryButtonDown(utterance_id, device_id, frame.timestamp_ms);
        if (frame.payload.empty() && !frame.IsEnd()) return;
    }

    const auto it = active_capture_utterance_.find(device_id);
    if (it == active_capture_utterance_.end()) return;
    const std::uint32_t utterance_id = it->second;
    if (frame.IsEnd()) {
        active_capture_utterance_.erase(it);
    }

    if (FindSubtitleCycle(device_id, utterance_id)) {
        HandleSubtitleAudioFrame(frame, utterance_id, device_id);
        return;
    }
    std::lock_guard lock(audio_mutex_);
    if (!active_session_id_.has_value() || utterance_id != *active_session_id_ || active_device_id_ != device_id) {
        return;
    }
    capture_clock_.Observe(frame.timestamp_ms);
    const double duration = capture_clock_.Duration();
    if (frame.IsEnd() && frame.payload.empty()) {
        SendFinalOggChunkIfNeeded(duration);
        return;
    }
    if (frame.payload.empty()) return;
    if (last_audio_seq_.has_value() && frame.seq != *last_audio_seq_ + 1) {
        LogCoordinatorLine("audio seq gap dev=VS-" + device_id +
                           " session=" + std::to_string(*active_session_id_) +
                           " expected=" + std::to_string(*last_audio_seq_ + 1) +
                           " got=" + std::to_string(frame.seq));
    }
    last_audio_seq_ = frame.seq;
    ++received_audio_frames_;
    MeterAudio(frame);
    auto ogg_chunk = ogg_muxer_.Append(frame.payload, frame.IsEnd());
    debug_audio_recorder_.Append(ogg_chunk);
    SendOrBufferOggChunk(
        ogg_chunk,
        frame.IsEnd(),
        duration >= kMinimumRecordingDurationSeconds &&
            (!waiting_for_audio_end_.load() || frame.IsEnd()));
    if (frame.IsEnd()) {
        if (active_session_id_ != utterance_id) return;
        CancelAudioEndTimeout();
        sent_final_audio_chunk_ = true;
        if (!asr_started_ && duration < kMinimumRecordingDurationSeconds) {
            CancelShortRecording();
            return;
        }
        active_session_id_.reset();
        debug_audio_recorder_.Finish();
        EnterFinalizing("audio_end");
    }
    const auto elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - t0).count();
    if (elapsed_us > 1000) {
        LogCoordinatorLine("audio frame slow dev=VS-" + device_id +
                           " seq=" + std::to_string(frame.seq) +
                           " elapsed_us=" + std::to_string(elapsed_us));
    }
}

bool VoiceStickCoordinator::CanArmGesture(const std::string& id) const {
    const auto it = device_imu_caps_.find(id);
    if (motion_bridge_ && motion_bridge_->OwnsDevice(id)) return false;
    return config_.voice_gesture_menu && on_gesture_menu &&
           config_.default_output_profile.target != OutputTarget::kSubtitle &&
           it != device_imu_caps_.end() && it->second.has_gyro &&
           it->second.gyro_lsb_per_dps > 0 && it->second.accel_lsb_per_g;
}

void VoiceStickCoordinator::SyncGesture(const std::string& id) {
    if (CanArmGesture(id) && device_imu_caps_.at(id).button_hold) {
        ble_->StartImu(id, "6axis", 50, 0, true);
        armed_hold_.insert(id);
    } else if (armed_hold_.erase(id)) {
        ble_->StopImu(id);
    }
}

void VoiceStickCoordinator::ArmGesture(const std::string& id) {
    if (gesture_device_ || !CanArmGesture(id)) return;
    gesture_device_ = id;
    gesture_ = {};
    gesture_renew_ms_ = 0;
    if (!device_imu_caps_.at(id).button_hold) ble_->StartImu(id, "6axis", 50, 5000);
}

void VoiceStickCoordinator::EndGesture(bool execute) {
    if (!gesture_device_) return;
    auto id = *gesture_device_;
    gesture_device_.reset();
    auto action = gesture_.Selected();
    bool visible = gesture_.Visible();
    gesture_ = {};
    if (!armed_hold_.contains(id)) ble_->StopImu(id);
    if (!visible) return;
    if (on_hide_gesture_menu) on_hide_gesture_menu();
    if (is_shutdown_ || !ble_->IsConnected(id)) return;
    ui_->SetStatus("就绪");
    SendDisplayState("ready", "", id);
    if (!execute) return;
    switch (action) {
    case GestureAction::Cancel: break;
    case GestureAction::Restore: RestoreLastInputConfirmation(id); break;
    case GestureAction::Switch: {
        if (!input_injector_ || config_.saved_apps.empty()) {
            LogCoordinatorLine("gesture switch: no saved apps configured");
            break;
        }
        if (auto switched = input_injector_->SwitchApp(config_.saved_apps)) {
            LogCoordinatorLine("gesture switch -> " + *switched);
        }
        break;
    }
    case GestureAction::Pin:
        if (on_save_app) on_save_app(id);
        break;
    case GestureAction::Chrome:
        if (on_gesture_action) on_gesture_action(action, id);
        break;
    default: if (on_gesture_action) on_gesture_action(action, id); break;
    }
}

void VoiceStickCoordinator::MeterAudio(const AudioStreamFrame& frame) {
    if (!meter_) return;
    opus_int16 pcm[1920];
    const int count = opus_decode(meter_.get(), frame.payload.data(), static_cast<opus_int32>(frame.payload.size()),
                                  pcm, 1920, 0);
    if (count <= 0) {
        if (received_audio_frames_ <= 5) LogCoordinatorLine("meter decode: count=" + std::to_string(count) + " bytes=" + std::to_string(frame.payload.size()));
        return;
    }
    if (received_audio_frames_ <= 3) return;
    double energy = 0;
    for (int i = 0; i < count; ++i) energy += double(pcm[i]) * pcm[i];
    const double rms = std::sqrt(energy / count);
    if (received_audio_frames_ <= 5 || received_audio_frames_ % 25 == 0)
        LogCoordinatorLine("meter: n=" + std::to_string(count) + " rms=" + std::to_string((int)rms));
    if (on_audio_level) on_audio_level(std::clamp((rms - 620.) / 2600., 0., 1.));
}

void VoiceStickCoordinator::SetMotionBridge(MotionBridge* bridge) {
    if (motion_bridge_) motion_bridge_->on_device_released = nullptr;
    motion_bridge_ = bridge;
    if (motion_bridge_) {
        motion_bridge_->on_device_released = [this](const std::string& id) { RestoreVoiceMode(id); };
    }
}

std::vector<MotionDevice> VoiceStickCoordinator::ConnectedMotionDevices() {
    std::vector<MotionDevice> devices;
    const auto ready = ble_->ConnectedReadyDeviceIds();
    std::lock_guard lock(firmware_mutex_);
    for (const auto& id : ready) {
        const auto cap = device_imu_caps_.find(id);
        const auto info = firmware_info_by_device_id_.find(id);
        if (cap == device_imu_caps_.end() || !cap->second.has_gyro || cap->second.gyro_lsb_per_dps <= 0 ||
            info == firmware_info_by_device_id_.end() || info->second.requires_input_firmware ||
            !info->second.reported_on_connection) continue;
        devices.push_back({id, MotionUuidForDevice(id), "VS-" + id, cap->second.gyro_lsb_per_dps, true});
    }
    return devices;
}

void VoiceStickCoordinator::HandleImuFrame(const ImuStreamFrame& frame, const std::string& device_id) {
    if (motion_bridge_) motion_bridge_->ReceiveImuFrame(device_id, frame);
    if (motion_bridge_ && motion_bridge_->OwnsDevice(device_id)) return;
    if (task_switch_active_ && device_id == task_switch_device_ && frame.gx && frame.gy && frame.gz) {
        const auto& ts_cap = device_imu_caps_.at(device_id);
        const double ts_a = ts_cap.accel_lsb_per_g, ts_g = ts_cap.gyro_lsb_per_dps;
        const int ts_before = static_cast<int>(task_switch_tracker_.Selected());
        task_switch_tracker_.Push(frame.timestamp_ms, frame.ax / ts_a, frame.ay / ts_a, frame.az / ts_a,
                                  *frame.gx / ts_g, *frame.gy / ts_g, *frame.gz / ts_g);
        const int ts_now = static_cast<int>(task_switch_tracker_.Selected());
        if (ts_now != ts_before && input_injector_) {
            const int n = std::abs(ts_now - ts_before);
            for (int i = 0; i < n; ++i) input_injector_->TaskSwitchStep(ts_now > ts_before);
        }
        if (frame.timestamp_ms - task_switch_renew_ms_ >= 2000) {
            ble_->RenewImu(device_id, 5000);
            task_switch_renew_ms_ = frame.timestamp_ms;
        }
    }
    if (gesture_device_ == device_id && !CanArmGesture(device_id)) EndGesture();
    if (gesture_device_ == device_id && frame.gx && frame.gy && frame.gz) {
        const auto& cap = device_imu_caps_.at(device_id);
        double a = cap.accel_lsb_per_g, g = cap.gyro_lsb_per_dps;
        if (!cap.button_hold && frame.timestamp_ms - gesture_renew_ms_ >= 2000) {
            ble_->RenewImu(device_id, 5000);
            gesture_renew_ms_ = frame.timestamp_ms;
        }
        const auto previous = gesture_.Selected();
        const bool visible = gesture_.Visible();
        gesture_.Push(frame.timestamp_ms, frame.ax / a, frame.ay / a, frame.az / a,
                      *frame.gx / g, *frame.gy / g, *frame.gz / g);
        if (gesture_.Visible()) {
            if (!visible) {
                active_capture_utterance_.erase(device_id);
                if (active_device_id_ == device_id) {
                    active_session_id_.reset();
                    asr_->Cancel();
                    debug_audio_recorder_.Discard();
                    FinishRecognitionCycle();
                    pasted_final_text_ = true;
                    SetSessionState(SessionState::kReady, "gesture_menu");
                    active_device_id_.reset();
                    ui_->HideOverlay();
                }
            }
            on_gesture_menu(gesture_.Selected(), gesture_.Pointer());
        }
        return;
    }
    if (mouse_mode_) {
        return;  /* IMU drives the air-mouse on the device, not shake */
    }
    if (shake_device_id_ != device_id) return;
    const auto it = device_imu_caps_.find(device_id);
    if (it == device_imu_caps_.end() || it->second.accel_lsb_per_g == 0) return;

    // Tilt ("attitude") control: only while idle/ready; independent of the
    // shake-to-delete detection below.
    // Tilt gestures are detected in firmware and arrive via on_tilt_gesture.
    // Here we only mirror the raw accel to the terminal monitor (~10 Hz).
    if (config_.tilt_gestures.enabled && session_state_ == SessionState::kReady) {
        const float lsb = it->second.accel_lsb_per_g > 0
                              ? static_cast<float>(it->second.accel_lsb_per_g)
                              : 8192.0f;
        const std::uint64_t now_ms = SteadyNowMs();
        if (now_ms - tilt_last_log_ms_ >= 100) {
            tilt_last_log_ms_ = now_ms;
            char raw[96];
            std::snprintf(raw, sizeof(raw), "TILTRAW ax=%.2f ay=%.2f az=%.2f",
                          frame.ax / lsb, frame.ay / lsb, frame.az / lsb);
            LogCoordinatorLine(raw);
        }
    }

    const auto now = std::chrono::steady_clock::now();
    if (now < shake_ignore_until_) return;

    const bool paused = pending_paste_state_.kind == PendingPasteKind::kPaused;
    /* Only live recording may trim; transcribing/finalizing (ASR + polish)
     * must ignore shake completely. Paused confirmation still trims. */
    const bool live = session_state_ == SessionState::kRecording && active_device_id_ == device_id;
    if (!paused && !live) return;
    if (live) {
        bool has_text = false;
        {
            std::lock_guard lock(live_text_mutex_);
            has_text = !live_partial_display_.empty();
        }
        if (!has_text) return;
    }
    if (!shake_detector_.Sample(frame.ax, frame.ay, frame.az, it->second.accel_lsb_per_g,
                                static_cast<std::int64_t>(frame.timestamp_ms) * 1000LL)) {
        return;
    }

    if (paused) {
        // The edited draft is authoritative: keep user edits made in the
        // confirmation window, then remove only its last phrase.
        const auto edited = ui_->EditedConfirmationText();
        std::string text = edited.value_or(pending_paste_state_.text);
        if (TrimLastPhrase(text)) {
            shake_detector_.Reset();
            shake_ignore_until_ = now + std::chrono::milliseconds(500);
            if (text.empty()) {
                LogCoordinatorLine("shake trim cleared draft; dismissing confirmation");
                ble_->PlayAudioCue(device_id, 5);
                DismissPendingConfirmation();
            } else {
                LogCoordinatorLine("shake trim dev=VS-" + device_id + " remaining_bytes=" +
                                   std::to_string(text.size()));
                ble_->PlayAudioCue(device_id, 4);
                EnterPausedConfirmation(text, "shake_trim");
            }
        }
        return;
    }

    // Recording/finalizing: allow shake delete, and remember the exact removed
    // phrase so later ASR partial/final text cannot bring it back.
    std::string display;
    {
        std::lock_guard lock(live_text_mutex_);
        display = live_partial_display_;
        const std::string before = display;
        if (!TrimLastPhrase(display)) return;
        live_partial_display_ = display;
        ++live_trim_count_;
        const std::string removed = StripEdges(before.substr(display.size()));
        if (!removed.empty()) live_deleted_phrases_.push_back(removed);
    }
    /* No audio cue while recording/finalizing: playing it can disrupt the
     * capture pipeline. Post-transcription confirmation still plays a cue. */
    LogCoordinatorLine("shake trim live dev=VS-" + device_id + " remaining_bytes=" +
                       std::to_string(display.size()));
    ui_->ShowPartial(display, device_id);
    if (ShouldSendPartialToDevice()) {
        SendUiStateForActiveDevice("thinking", display);
    }
    shake_detector_.Reset();
    shake_ignore_until_ = now + std::chrono::milliseconds(500);
}

void VoiceStickCoordinator::HandleStreamClosed(const std::string& device_id,
                                               std::uint16_t stream_id,
                                               const std::string& reason) {
    LogCoordinatorLine("stream closed dev=VS-" + device_id +
                       " stream_id=" + std::to_string(stream_id) +
                       " reason=" + reason);
    if (const auto it = active_capture_utterance_.find(device_id); it != active_capture_utterance_.end()) {
        const auto utterance_id = it->second;
        active_capture_utterance_.erase(it);
        HandleCaptureStop(utterance_id, device_id, "stream_closed");
    }
    if (gesture_device_ == device_id) EndGesture();
    if (shake_device_id_ == device_id && reason != "ota") {
        StopShakeConfirmation();
    }
}

std::string VoiceStickCoordinator::UpdateLivePartial(const std::string& text) {
    std::lock_guard lock(live_text_mutex_);
    std::string display;
    if (live_trim_count_ > 0 && !live_partial_raw_.empty() &&
        text.rfind(live_partial_raw_, 0) == 0) {
        // ASR partials are cumulative. Keep the user's deleted text out while
        // appending only the newly recognized suffix.
        display = live_partial_display_ + text.substr(live_partial_raw_.size());
    } else {
        display = text;
        bool removed_any = false;
        for (const auto& phrase : live_deleted_phrases_) {
            const auto pos = display.find(phrase);
            if (pos != std::string::npos) {
                display.erase(pos, phrase.size());
                removed_any = true;
            }
        }
        if (!removed_any && live_trim_count_ > 0) {
            for (int i = 0; i < live_trim_count_; ++i) {
                if (!TrimLastPhrase(display)) break;
            }
        }
    }
    live_partial_raw_ = text;
    live_partial_display_ = display;
    return display;
}

std::string VoiceStickCoordinator::FinalLiveText(const std::string& text) const {
    std::lock_guard lock(live_text_mutex_);
    if (live_trim_count_ == 0) return text;
    if (!live_partial_raw_.empty() && text.rfind(live_partial_raw_, 0) == 0) {
        return live_partial_display_ + text.substr(live_partial_raw_.size());
    }
    std::string result = text;
    bool removed_any = false;
    for (const auto& phrase : live_deleted_phrases_) {
        const auto pos = result.find(phrase);
        if (pos != std::string::npos) {
            result.erase(pos, phrase.size());
            removed_any = true;
        }
    }
    if (!removed_any) {
        for (int i = 0; i < live_trim_count_; ++i) {
            if (!TrimLastPhrase(result)) break;
        }
    }
    return result;
}

void VoiceStickCoordinator::ResetLivePartial() {
    std::lock_guard lock(live_text_mutex_);
    live_partial_raw_.clear();
    live_partial_display_.clear();
    live_trim_count_ = 0;
    live_deleted_phrases_.clear();
}

void VoiceStickCoordinator::StartShakeConfirmation(const std::string& device_id,
                                                     const char* axes, int rate_hz) {
    const auto it = device_imu_caps_.find(device_id);
    if (it == device_imu_caps_.end() || it->second.accel_lsb_per_g == 0) return;
    if (shake_device_id_ == device_id) {
        /* Same device: refresh the lease without stopping the active stream
         * (stopping here would break the recording -> confirmation handoff). */
        shake_detector_.Reset();
        ble_->RenewImu(device_id, 3000);
        return;
    }
    StopShakeConfirmation();
    shake_device_id_ = device_id;
    shake_detector_.Reset();
    tilt_detector_.ResetBaseline();
    shake_ignore_until_ = {};
    const auto generation = shake_renew_generation_.fetch_add(1) + 1;
    ble_->StartImu(device_id, axes, rate_hz, 3000);
    std::thread([this, alive = alive_, generation, device_id] {
        while (alive->load() && shake_renew_generation_.load() == generation) {
            std::this_thread::sleep_for(std::chrono::milliseconds(800));
            if (!alive->load() || shake_renew_generation_.load() != generation) return;
            auto renew = [this, alive, generation, device_id] {
                if (!alive->load() || shake_renew_generation_.load() != generation) return;
                if (shake_device_id_ == device_id) {
                    ble_->RenewImu(device_id, 3000);
                }
            };
            if (post_to_ui_) post_to_ui_(std::move(renew));
            else renew();
        }
    }).detach();
}

void VoiceStickCoordinator::StopShakeConfirmation() {
    shake_renew_generation_.fetch_add(1);
    if (shake_device_id_) {
        const auto device_id = *shake_device_id_;
        shake_device_id_.reset();
        shake_detector_.Reset();
        ble_->StopImu(device_id);
    }
}

void VoiceStickCoordinator::HandleSubtitlePrimaryButtonDown(std::uint32_t session_id,
                                                            const std::string& device_id,
                                                            std::uint32_t start_timestamp_ms) {
    if (auto active = active_subtitle_sessions_.find(device_id);
        (active != active_subtitle_sessions_.end() && active->second == session_id) ||
        subtitle_cycles_.contains({device_id, session_id})) {
        return;
    }
    if (auto* previous = FindActiveSubtitleCycle(device_id)) {
        if (!previous->waiting_for_audio_end && !previous->sent_final_audio_chunk) {
            CancelSubtitleCycle(device_id, previous->session_id, "superseded_capture");
        }
    }
    if (!asr_factory_) {
        ui_->ShowError("字幕语音识别不可用", device_id, [this, device_id] {
            SendDisplayState("ready", "", device_id);
        });
        return;
    }
    auto cycle = std::make_unique<SubtitleCycle>();
    cycle->device_id = device_id;
    cycle->session_id = session_id;
    cycle->capture_clock = CaptureClock{start_timestamp_ms};
    cycle->asr = asr_factory_(config_);
    cycle->debug_audio_recorder = DebugAudioRecorder(config_.debug_audio_cache, config_.debug_audio_directory);
    ConfigureSubtitleAsrCallbacks(cycle.get());
    cycle->debug_audio_recorder.Start(device_id, session_id);
    subtitle_cycles_[{device_id, session_id}] = std::move(cycle);
    active_subtitle_sessions_[device_id] = session_id;
    ui_->ShowListening(OutputProfileForDevice(device_id), device_id);
    SendDisplayState("recording", "", device_id);
}

void VoiceStickCoordinator::HandleSubtitleAudioFrame(const AudioStreamFrame& frame,
                                                     std::uint32_t utterance_id,
                                                     const std::string& device_id) {
    auto* cycle = FindSubtitleCycle(device_id, utterance_id);
    if (!cycle || cycle->sent_final_audio_chunk) return;
    cycle->capture_clock.Observe(frame.timestamp_ms);
    const double duration = cycle->capture_clock.Duration();
    if (frame.IsEnd() && frame.payload.empty()) {
        SendSubtitleFinalOggChunkIfNeeded(device_id, utterance_id, duration);
        return;
    }
    if (frame.payload.empty()) return;
    if (cycle->last_audio_seq.has_value() && frame.seq != *cycle->last_audio_seq + 1) {
        LogCoordinatorLine("subtitle audio seq gap dev=VS-" + device_id +
                           " session=" + std::to_string(cycle->session_id) +
                           " expected=" + std::to_string(*cycle->last_audio_seq + 1) +
                           " got=" + std::to_string(frame.seq));
    }
    cycle->last_audio_seq = frame.seq;
    ++cycle->received_audio_frames;
    auto ogg_chunk = cycle->ogg_muxer.Append(frame.payload, frame.IsEnd());
    cycle->debug_audio_recorder.Append(ogg_chunk);
    SendOrBufferSubtitleOggChunk(cycle, ogg_chunk, frame.IsEnd(),
                                 duration >= kMinimumRecordingDurationSeconds &&
                                     (!cycle->waiting_for_audio_end || frame.IsEnd()));
    if (frame.IsEnd()) {
        cycle = FindSubtitleCycle(device_id, utterance_id);
        if (!cycle) return;
        CancelSubtitleAudioEndTimeout(cycle);
        cycle->sent_final_audio_chunk = true;
        if (!cycle->asr_started && duration < kMinimumRecordingDurationSeconds) {
            CancelSubtitleCycle(device_id, utterance_id, "short_recording");
            return;
        }
        cycle->debug_audio_recorder.Finish();
        FinishSubtitleAudioInput(cycle);
    }
}

void VoiceStickCoordinator::BeginWaitingForSubtitleAudioEnd(SubtitleCycle* cycle, std::string_view reason) {
    if (!cycle || cycle->waiting_for_audio_end) return;
    cycle->waiting_for_audio_end = true;
    LogCoordinatorLine("waiting for subtitle audio END VS-" + cycle->device_id +
                       (reason.empty() ? std::string() : " reason=" + std::string(reason)));
    if (config_.interaction_mode != InteractionMode::kHoldToTalk) {
        ui_->SetStatus("处理中");
        SendDisplayState("thinking", "", cycle->device_id);
    }
    ScheduleSubtitleAudioEndTimeout(cycle->device_id, cycle->session_id);
}

void VoiceStickCoordinator::ScheduleSubtitleAudioEndTimeout(const std::string& device_id,
                                                            std::uint32_t session_id) {
    auto* cycle = FindSubtitleCycle(device_id, session_id);
    if (!cycle) return;
    const auto generation = ++cycle->audio_end_wait_generation;
    std::thread([this, alive = alive_, post_to_ui = post_to_ui_, device_id, session_id, generation] {
        std::this_thread::sleep_for(kAudioEndTimeout);
        if (!alive->load()) return;
        auto finalize = [this, alive, device_id, session_id, generation] {
            if (!alive->load()) return;
            auto* cycle = FindSubtitleCycle(device_id, session_id);
            if (!cycle || !cycle->waiting_for_audio_end ||
                cycle->audio_end_wait_generation != generation) return;
            LogCoordinatorLine("subtitle audio END timeout VS-" + device_id +
                               "; finalizing buffered audio");
            SendSubtitleFinalOggChunkIfNeeded(device_id, session_id, cycle->capture_clock.DurationWithoutEnd());
        };
        if (post_to_ui) post_to_ui(std::move(finalize));
        else finalize();
    }).detach();
}

void VoiceStickCoordinator::CancelSubtitleAudioEndTimeout(SubtitleCycle* cycle) {
    if (!cycle) return;
    cycle->waiting_for_audio_end = false;
    ++cycle->audio_end_wait_generation;
}

void VoiceStickCoordinator::FinishSubtitleAudioInput(SubtitleCycle* cycle) {
    if (!cycle || (HasActiveSubtitleSession(cycle->device_id) &&
                   !IsActiveSubtitleCycle(cycle->device_id, cycle->session_id))) return;
    if (config_.interaction_mode == InteractionMode::kHoldToTalk) {
        ClearActiveSubtitleSession(cycle->device_id, cycle->session_id);
        SendDisplayState("ready", "", cycle->device_id);
    } else {
        ui_->SetStatus("处理中");
        SendDisplayState("thinking", "", cycle->device_id);
    }
}

void VoiceStickCoordinator::SendSubtitleFinalOggChunkIfNeeded(const std::string& device_id,
                                                              std::uint32_t session_id, double duration) {
    auto* cycle = FindSubtitleCycle(device_id, session_id);
    if (!cycle) return;
    if (cycle->sent_final_audio_chunk) return;
    cycle->sent_final_audio_chunk = true;
    CancelSubtitleAudioEndTimeout(cycle);
    if (!cycle->asr_started && duration < kMinimumRecordingDurationSeconds) {
        CancelSubtitleCycle(device_id, session_id, "short_recording");
        return;
    }
    if (cycle->received_audio_frames == 0) {
        FinishSubtitleCycleWithError(device_id, session_id, "未收到设备的音频数据");
        return;
    }
    auto final_chunk = cycle->ogg_muxer.Finish();
    cycle->debug_audio_recorder.Append(final_chunk);
    cycle->debug_audio_recorder.Finish();
    SendOrBufferSubtitleOggChunk(cycle, final_chunk, true, true);
    if (auto* updated = FindSubtitleCycle(device_id, session_id)) {
        FinishSubtitleAudioInput(updated);
    }
}

void VoiceStickCoordinator::SendOrBufferSubtitleOggChunk(SubtitleCycle* cycle,
                                                         const ByteVector& chunk,
                                                         bool is_last,
                                                         bool can_start_asr) {
    if (!cycle || !cycle->asr) return;
    if (cycle->asr_started) {
        cycle->asr->SendOggOpusChunk(chunk, is_last);
        return;
    }
    cycle->buffered_ogg_chunks.push_back(chunk);
    const auto device_id = cycle->device_id;
    const auto session_id = cycle->session_id;
    if (can_start_asr && !StartSubtitleAsrAndFlushBufferedChunks(cycle, is_last)) {
        std::string message = "语音识别启动失败";
        if (auto* current_cycle = FindSubtitleCycle(device_id, session_id); current_cycle && current_cycle->asr) {
            message = AsrStartFailureMessage(*current_cycle->asr);
        }
        FinishSubtitleCycleWithError(device_id, session_id, message);
    }
}

bool VoiceStickCoordinator::StartSubtitleAsrAndFlushBufferedChunks(SubtitleCycle* cycle,
                                                                   bool last_chunk_is_final) {
    if (!cycle || !cycle->asr) return false;
    if (cycle->asr_started) return true;
    const auto options = SessionOptions(OutputProfileForDevice(cycle->device_id));
    const auto device_id = cycle->device_id;
    const auto session_id = cycle->session_id;
    auto* asr = cycle->asr.get();
    if (!asr->Start(options)) {
        if (auto* current_cycle = FindSubtitleCycle(device_id, session_id)) {
            current_cycle->buffered_ogg_chunks.clear();
        }
        return false;
    }
    cycle = FindSubtitleCycle(device_id, session_id);
    if (!cycle || cycle->asr.get() != asr) return false;
    cycle->asr_started = true;
    for (std::size_t i = 0; i < cycle->buffered_ogg_chunks.size(); ++i) {
        const bool is_last = (i + 1 == cycle->buffered_ogg_chunks.size()) && last_chunk_is_final;
        cycle->asr->SendOggOpusChunk(cycle->buffered_ogg_chunks[i], is_last);
    }
    cycle->buffered_ogg_chunks.clear();
    return true;
}

void VoiceStickCoordinator::SendFinalOggChunkIfNeeded(double recording_duration_seconds) {
    if (sent_final_audio_chunk_) return;
    sent_final_audio_chunk_ = true;
    CancelAudioEndTimeout();
    if (!asr_started_ && recording_duration_seconds < kMinimumRecordingDurationSeconds) {
        CancelShortRecording();
        return;
    }
    if (received_audio_frames_ == 0) {
        active_session_id_.reset();
        FinishWithAsrError("未收到设备的音频数据");
        return;
    }
    auto final_chunk = ogg_muxer_.Finish();
    debug_audio_recorder_.Append(final_chunk);
    debug_audio_recorder_.Finish();
    active_session_id_.reset();
    EnterFinalizing("final_audio_sent");
    SendOrBufferOggChunk(final_chunk, true, true);
}

void VoiceStickCoordinator::SendOrBufferOggChunk(const ByteVector& chunk, bool is_last, bool can_start_asr) {
    if (asr_started_) {
        asr_->SendOggOpusChunk(chunk, is_last);
        return;
    }
    buffered_ogg_chunks_.push_back(chunk);
    if (can_start_asr && !StartAsrAndFlushBufferedChunks(is_last)) {
        if (!is_showing_asr_error_) FinishWithAsrError(AsrStartFailureMessage(*asr_));
    }
}

bool VoiceStickCoordinator::StartAsrAndFlushBufferedChunks(bool last_chunk_is_final) {
    if (asr_started_) return true;
    const auto options = SessionOptions(OutputProfileForDevice(active_device_id_));
    if (!asr_->Start(options)) {
        buffered_ogg_chunks_.clear();
        return false;
    }
    asr_started_ = true;
    for (std::size_t i = 0; i < buffered_ogg_chunks_.size(); ++i) {
        const bool is_last = (i + 1 == buffered_ogg_chunks_.size()) && last_chunk_is_final;
        asr_->SendOggOpusChunk(buffered_ogg_chunks_[i], is_last);
    }
    buffered_ogg_chunks_.clear();
    return true;
}

void VoiceStickCoordinator::CancelShortRecording() {
    active_session_id_.reset();
    asr_->Cancel();
    debug_audio_recorder_.Discard();
    FinishRecognitionCycle();
    EnterReady("short_recording");
}

static void TrimHistoryFile(const std::filesystem::path& path, std::size_t max_lines) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) return;
        std::vector<std::string> lines;
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty()) lines.push_back(line);
        }
        in.close();
        if (lines.size() <= max_lines) return;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) return;
        for (std::size_t i = lines.size() - max_lines; i < lines.size(); ++i) out << lines[i] << '\n';
    } catch (...) {
    }
}

static void AppendHistoryLine(const std::string& device_id, const std::string& text) {
    if (text.empty()) return;
    try {
        std::error_code ec;
        const auto dir = AppConfig::ConfigDirectory();
        std::filesystem::create_directories(dir, ec);
        const auto path = dir / L"history.tsv";
        std::ofstream out(path, std::ios::app | std::ios::binary);
        if (!out) return;
        std::time_t t = std::time(nullptr);
        std::tm tmv{};
        localtime_s(&tmv, &t);
        char ts[32] = {0};
        std::strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmv);
        std::string clean = text;
        for (char& c : clean) { if (c == '\t' || c == '\n' || c == '\r') c = ' '; }
        out << ts << '\t' << device_id << '\t' << clean << '\n';
        out.close();
        TrimHistoryFile(path, 10);
    } catch (...) {
    }
}

static std::string RefineLocally(const std::string& in);

enum class PolishDecisionLevel { kNone, kLight, kStandard };
struct PolishDecision {
    PolishDecisionLevel level = PolishDecisionLevel::kNone;
    int score = 0;
    double confidence = 0.0;
    std::string tags;
};
static PolishDecision ClassifyPolishText(const std::string& text);
static const char* PolishDecisionLevelName(PolishDecisionLevel level);
static void AppendPolishDecisionLog(const std::string& device_id, const std::string& text,
                                    const PolishDecision& decision, const char* mode,
                                    const char* applied);

void VoiceStickCoordinator::FinishWithFinalText(const AsrFinalResult& final_result) {
    if (pasted_final_text_) return;
    pasted_final_text_ = true;
    const std::string text = FinalLiveText(final_result.text);
    AppendHistoryLine(active_device_id_.value_or(""), text);
    auto profile = OutputProfileForDevice(active_device_id_);
    if (final_result.handled_by_cloud) profile.transform = TextTransform::kOriginal;
    if (profile.target == OutputTarget::kSubtitle) {
        if (!text.empty() && active_device_id_.has_value()) {
            ShowSubtitleText(text, profile, *active_device_id_);
        }
        pending_paste_state_ = {};
        FinishRecognitionCycle();
        EnterReady("subtitle_final_done");
        return;
    }
    if (text.empty()) {
        pending_paste_state_ = {};
        FinishRecognitionCycle();
        ui_->HideOverlay();
        EnterReady("empty_final_done", false);
        return;
    }
    /* Make sure the device gets the final transcript even if no late partial
     * was sent (otherwise the Thinking page can stay empty until confirmation). */
    if (active_device_id_.has_value()) {
        SendUiStateForActiveDevice("thinking", text);
    }
    if (profile.transform != TextTransform::kOriginal) {
        if (profile.transform == TextTransform::kRefine) {
            PolishDecision decision;
            const char* policy = "manual";
            if (config_.polish_mode == PolishMode::kAuto) {
                decision = ClassifyPolishText(text);
                policy = "auto";
                LogCoordinatorLine("polish route=" + std::string(PolishDecisionLevelName(decision.level)) +
                                   " score=" + std::to_string(decision.score) +
                                   " tags=" + decision.tags);
                if (decision.level == PolishDecisionLevel::kNone) {
                    AppendPolishDecisionLog(active_device_id_.value_or(""), text, decision, policy, "none");
                    RememberInput(text);
                    EnterPendingConfirmation(text, "asr_final");
                    return;
                }
                if (decision.level == PolishDecisionLevel::kLight) {
                    AppendPolishDecisionLog(active_device_id_.value_or(""), text, decision, policy, "light");
                    std::string polished = RefineLocally(text);
                    if (polished.empty()) polished = text;
                    RememberInput(polished);
                    if (active_device_id_.has_value()) ble_->PlayAudioCue(*active_device_id_, 7);
                    EnterPendingConfirmation(polished, "text_transform_final");
                    return;
                }
                AppendPolishDecisionLog(active_device_id_.value_or(""), text, decision, policy, "standard");
            } else if (config_.polish_level == PolishLevel::kLight) {
                decision.level = PolishDecisionLevel::kLight;
                decision.confidence = 1.0;
                decision.tags = "manual:light";
                AppendPolishDecisionLog(active_device_id_.value_or(""), text, decision, policy, "light");
                std::string polished = RefineLocally(text);
                if (polished.empty()) polished = text;
                RememberInput(polished);
                if (active_device_id_.has_value()) ble_->PlayAudioCue(*active_device_id_, 7);
                LogCoordinatorLine("polish level=light");
                EnterPendingConfirmation(polished, "text_transform_final");
                return;
            }
        }
        if (profile.transform == TextTransform::kRefine) ui_->ShowPartial(text, active_device_id_);
        ui_->SetStatus(profile.transform == TextTransform::kRefine ? "润色中" : "翻译中");
        const auto generation = ++text_transform_generation_;
        const bool is_refine = profile.transform == TextTransform::kRefine;
        const std::string cue_device = active_device_id_.value_or("");
        TransformText(text, profile, [this, generation, is_refine, cue_device](bool ok, std::string result) {
            if (generation != text_transform_generation_) return;
            if (ok) {
                RememberInput(result);
                if (is_refine && !cue_device.empty()) ble_->PlayAudioCue(cue_device, 7);
                EnterPendingConfirmation(result, "text_transform_final");
            } else {
                FinishWithAsrError(result);
            }
        });
        return;
    }
    RememberInput(text);
    EnterPendingConfirmation(text, "asr_final");
}

void VoiceStickCoordinator::HandleDefiniteSegment(const AsrSegment& segment) {
    if (!segment.definite || !active_device_id_.has_value()) return;
    const auto profile = OutputProfileForDevice(active_device_id_);
    if (!ShouldUseDefiniteSegments(profile)) return;
    ui_->HideOverlay();
    ShowSubtitleText(segment.text, profile, *active_device_id_);
}

void VoiceStickCoordinator::HandleSubtitleDefiniteSegment(const AsrSegment& segment,
                                                          const std::string& device_id) {
    if (!segment.definite) return;
    const auto profile = OutputProfileForDevice(device_id);
    if (!ShouldUseDefiniteSegments(profile)) return;
    ui_->HideOverlay();
    ShowSubtitleText(segment.text, profile, device_id);
}

void VoiceStickCoordinator::FinishSubtitleCycleWithFinalText(const std::string& device_id,
                                                             std::uint32_t session_id,
                                                             const AsrFinalResult& result) {
    const auto& text = result.text;
    auto it = subtitle_cycles_.find({device_id, session_id});
    if (it == subtitle_cycles_.end() || it->second->finished_final_text) return;
    it->second->finished_final_text = true;
    auto profile = OutputProfileForDevice(device_id);
    if (result.handled_by_cloud) profile.transform = TextTransform::kOriginal;
    if (!text.empty()) {
        ShowSubtitleText(text, profile, device_id, [this, device_id, session_id](bool did_show_subtitle) {
            FinishSubtitleCycle(
                device_id,
                session_id,
                did_show_subtitle && ShouldHideOverlayForFinishedSubtitleCycle(device_id, session_id));
        }, session_id);
        return;
    }
    FinishSubtitleCycle(device_id, session_id,
                        ShouldHideOverlayForFinishedSubtitleCycle(device_id, session_id));
}

void VoiceStickCoordinator::FinishSubtitleCycleWithError(const std::string& device_id,
                                                         std::uint32_t session_id,
                                                         const std::string& message) {
    auto it = subtitle_cycles_.find({device_id, session_id});
    if (it == subtitle_cycles_.end()) return;
    LogCoordinatorLine("subtitle ASR error VS-" + device_id + ": " + message);
    if (it->second->asr) it->second->asr->Cancel();
    it->second->debug_audio_recorder.Discard();
    CancelSubtitleAudioEndTimeout(it->second.get());
    ClearActiveSubtitleSession(device_id, session_id);
    if (!HasActiveSubtitleSession(device_id)) {
        ui_->ShowError(message, device_id, [this, device_id] {
            if (!HasActiveSubtitleSession(device_id)) SendDisplayState("ready", "", device_id);
        });
    }
    subtitle_cycles_.erase(it);
}

void VoiceStickCoordinator::CancelSubtitleCycle(const std::string& device_id, std::uint32_t session_id,
                                                std::string_view reason) {
    auto it = subtitle_cycles_.find({device_id, session_id});
    if (it == subtitle_cycles_.end()) return;
    LogCoordinatorLine("cancel subtitle cycle VS-" + device_id + " reason=" + std::string(reason));
    if (it->second->asr) it->second->asr->Cancel();
    it->second->debug_audio_recorder.Discard();
    CancelSubtitleAudioEndTimeout(it->second.get());
    ClearActiveSubtitleSession(device_id, session_id);
    if (!HasActiveSubtitleSession(device_id)) {
        ui_->HideOverlay();
        ui_->SetStatus("就绪");
        SendDisplayState("ready", "", device_id);
    }
    subtitle_cycles_.erase(it);
}

void VoiceStickCoordinator::FinishSubtitleCycle(const std::string& device_id,
                                                std::uint32_t session_id,
                                                bool hide_overlay) {
    auto it = subtitle_cycles_.find({device_id, session_id});
    if (it == subtitle_cycles_.end()) return;
    LogCoordinatorLine("finish subtitle cycle VS-" + device_id +
                       " session=" + std::to_string(session_id) +
                       " hide_overlay=" + (hide_overlay ? "true" : "false"));
    if (hide_overlay) ui_->HideOverlay();
    ClearActiveSubtitleSession(device_id, session_id);
    if (!HasActiveSubtitleSession(device_id)) {
        ui_->SetStatus("就绪");
        SendDisplayState("ready", "", device_id);
    }
    subtitle_cycles_.erase(it);
}

bool VoiceStickCoordinator::ShouldHideOverlayForFinishedSubtitleCycle(
    const std::string& device_id,
    std::uint32_t session_id) const {
    return IsActiveSubtitleCycle(device_id, session_id) || !HasActiveSubtitleSession(device_id);
}

bool VoiceStickCoordinator::CanUpdateOverlayForSubtitleCycle(
    const std::string& device_id,
    std::uint32_t session_id) const {
    auto it = active_subtitle_sessions_.find(device_id);
    return it == active_subtitle_sessions_.end() || it->second == session_id;
}

bool VoiceStickCoordinator::ShouldSendPartialToDevice() const {
    return sent_final_audio_chunk_;
}

bool VoiceStickCoordinator::ShouldSendSubtitlePartialToDevice(const SubtitleCycle* cycle) const {
    return cycle && IsActiveSubtitleCycle(cycle->device_id, cycle->session_id) &&
           cycle->sent_final_audio_chunk;
}

VoiceStickCoordinator::SubtitleCycle* VoiceStickCoordinator::FindSubtitleCycle(
    const std::string& device_id,
    std::uint32_t session_id) {
    auto it = subtitle_cycles_.find({device_id, session_id});
    return it == subtitle_cycles_.end() ? nullptr : it->second.get();
}

VoiceStickCoordinator::SubtitleCycle* VoiceStickCoordinator::FindActiveSubtitleCycle(
    const std::string& device_id) {
    auto it = active_subtitle_sessions_.find(device_id);
    if (it == active_subtitle_sessions_.end()) return nullptr;
    return FindSubtitleCycle(device_id, it->second);
}

bool VoiceStickCoordinator::IsActiveSubtitleCycle(const std::string& device_id,
                                                  std::uint32_t session_id) const {
    auto it = active_subtitle_sessions_.find(device_id);
    return it != active_subtitle_sessions_.end() && it->second == session_id;
}

bool VoiceStickCoordinator::HasActiveSubtitleSession(const std::string& device_id) const {
    return active_subtitle_sessions_.contains(device_id);
}

void VoiceStickCoordinator::ClearActiveSubtitleSession(const std::string& device_id,
                                                       std::uint32_t session_id) {
    auto it = active_subtitle_sessions_.find(device_id);
    if (it != active_subtitle_sessions_.end() && it->second == session_id) {
        active_subtitle_sessions_.erase(it);
    }
}

void VoiceStickCoordinator::CancelSubtitleCyclesForDevice(const std::string& device_id,
                                                          std::string_view reason) {
    LogCoordinatorLine("cancel subtitle cycles VS-" + device_id + " reason=" + std::string(reason));
    active_subtitle_sessions_.erase(device_id);
    for (auto it = subtitle_cycles_.begin(); it != subtitle_cycles_.end();) {
        if (it->first.first != device_id) {
            ++it;
            continue;
        }
        if (it->second->asr) it->second->asr->Cancel();
        it->second->debug_audio_recorder.Discard();
        CancelSubtitleAudioEndTimeout(it->second.get());
        it = subtitle_cycles_.erase(it);
    }
    ui_->HideOverlay();
    SendDisplayState("ready", "", device_id);
}

void VoiceStickCoordinator::ShowSubtitleText(const std::string& text,
                                             const OutputProfile& profile,
                                             const std::string& device_id,
                                             std::function<void(bool)> completion,
                                             std::optional<std::uint32_t> session_id) {
    TransformText(text, profile, [this, device_id, session_id,
                                  completion = std::move(completion)](bool ok, std::string result) mutable {
        if (session_id && !FindSubtitleCycle(device_id, *session_id)) return;
        if (ok) {
            if (!HasActiveSubtitleSession(device_id)) ui_->HideOverlay();
            ui_->ShowSubtitle(result, device_id, ThemeColorForDevice(device_id));
            if (completion) completion(true);
        } else {
            ui_->ShowError(result, device_id, [] {});
            if (completion) completion(false);
        }
    });
}

static std::vector<std::uint32_t> DecodeCp(const std::string& s) {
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

static std::string EncodeCp(const std::vector<std::uint32_t>& cp) {
    std::string o;
    for (std::uint32_t c : cp) {
        if (c < 0x80) { o += static_cast<char>(c); }
        else if (c < 0x800) { o += static_cast<char>(0xC0 | (c >> 6)); o += static_cast<char>(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) {
            o += static_cast<char>(0xE0 | (c >> 12));
            o += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            o += static_cast<char>(0xF0 | (c >> 18));
            o += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            o += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return o;
}

/* Key-free polish: drop obvious fillers and collapse immediate word/phrase
 * repetitions ("因为 因为", "测试测试", "我觉得我觉得"). Deterministic and safe;
 * used when no LLM key is configured or the model call fails. */
static std::string RefineLocally(const std::string& in) {
    auto cp = DecodeCp(in);
    std::vector<std::uint32_t> f;
    for (std::size_t i = 0; i < cp.size();) {
        const std::uint32_t c = cp[i];
        if (c == 0x55EF || c == 0x5443) { ++i; continue; }  /* 嗯 呃 */
        if (c == 0x5C31 && i + 2 < cp.size() && cp[i + 1] == 0x662F && cp[i + 2] == 0x8BF4) {
            i += 3; continue;  /* 就是说 */
        }
        f.push_back(c);
        ++i;
    }
    std::vector<std::uint32_t> out;
    std::size_t i = 0;
    while (i < f.size()) {
        bool collapsed = false;
        for (std::size_t p = 1; p <= 8 && i + 2 * p <= f.size(); ++p) {
            if (std::equal(f.begin() + i, f.begin() + i + p, f.begin() + i + p)) {
                i += p;  /* skip the duplicated copy */
                collapsed = true;
                break;
            }
        }
        if (!collapsed) { out.push_back(f[i]); ++i; }
    }
    std::string s = EncodeCp(out);
    /* Collapse runs of spaces and trim ends. */
    std::string r;
    bool prev_space = false;
    for (char ch : s) {
        const bool is_space = (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n');
        if (is_space) { if (!prev_space) r += ' '; prev_space = true; }
        else { r += ch; prev_space = false; }
    }
    const auto first = r.find_first_not_of(' ');
    const auto last = r.find_last_not_of(' ');
    return first == std::string::npos ? std::string() : r.substr(first, last - first + 1);
}


static const char* PolishDecisionLevelName(PolishDecisionLevel level) {
    switch (level) {
    case PolishDecisionLevel::kNone: return "none";
    case PolishDecisionLevel::kLight: return "light";
    case PolishDecisionLevel::kStandard: return "standard";
    }
    return "standard";
}

static PolishDecision ClassifyPolishText(const std::string& text) {
    PolishDecision d;
    const auto cp = DecodeCp(text);
    int filler = 0;
    int sentence_breaks = 0;
    int clause_breaks = 0;
    for (std::size_t i = 0; i < cp.size(); ++i) {
        const std::uint32_t c = cp[i];
        if (c == 0x55EF || c == 0x5443) ++filler; /* 嗯 呃 */
        if (c == 0x5C31 && i + 2 < cp.size() && cp[i + 1] == 0x662F && cp[i + 2] == 0x8BF4) {
            ++filler; /* 就是说 */
            i += 2;
            continue;
        }
        if (c == 0x3002 || c == 0xFF01 || c == 0xFF1F || c == '!' || c == '?') ++sentence_breaks;
        if (c == 0xFF0C || c == 0x3001 || c == 0xFF1B || c == 0xFF1A || c == ',' || c == ';' || c == ':') ++clause_breaks;
    }
    bool repeat = false;
    for (std::size_t i = 0; i < cp.size() && !repeat; ++i) {
        for (std::size_t p = 1; p <= 8 && i + 2 * p <= cp.size(); ++p) {
            if (std::equal(cp.begin() + i, cp.begin() + i + p, cp.begin() + i + p)) {
                repeat = true;
                break;
            }
        }
    }
    const bool self_correct = text.find("我是说") != std::string::npos ||
                              text.find("不对") != std::string::npos ||
                              text.find("说错了") != std::string::npos ||
                              text.find("重新说") != std::string::npos ||
                              text.find("更正") != std::string::npos;
    const bool terminal_ok = !cp.empty() && (cp.back() == 0x3002 || cp.back() == 0xFF01 ||
                                               cp.back() == 0xFF1F || cp.back() == '!' ||
                                               cp.back() == '?');
    const bool punct_missing = !cp.empty() && !terminal_ok;

    std::string tags;
    auto add_tag = [&tags](const char* tag) {
        if (!tags.empty()) tags += ';';
        tags += tag;
    };
    if (filler > 0) add_tag("FILLER");
    if (repeat) add_tag("REPEAT");
    if (self_correct) add_tag("SELF_CORRECT");
    if (punct_missing) add_tag("PUNCT");
    if (sentence_breaks >= 2 || clause_breaks >= 3) add_tag("STRUCTURE");

    int score = 0;
    if (filler > 0) score += std::min(30, 10 + filler * 10);
    if (repeat) score += 40;
    if (self_correct) score += 45;
    if (punct_missing) score += 15;
    if (sentence_breaks >= 2 || clause_breaks >= 3) score += 20;

    d.score = score;
    d.tags = tags;
    if (score == 0) {
        d.level = PolishDecisionLevel::kNone;
        d.confidence = 0.85;
    } else if (score < 60) {
        d.level = PolishDecisionLevel::kLight;
        d.confidence = 0.70;
    } else {
        d.level = PolishDecisionLevel::kStandard;
        d.confidence = 0.80;
    }
    return d;
}

static std::string SanitizeTsv(std::string s) {
    for (char& c : s) {
        if (c == '\t' || c == '\r' || c == '\n') c = ' ';
    }
    return s;
}

static void AppendPolishDecisionLog(const std::string& device_id, const std::string& text,
                                    const PolishDecision& decision, const char* mode,
                                    const char* applied) {
    try {
        std::error_code ec;
        const auto dir = AppConfig::ConfigDirectory();
        std::filesystem::create_directories(dir, ec);
        const auto path = dir / L"polish_decisions.tsv";
        const bool exists = std::filesystem::exists(path, ec);
        std::ofstream out(path, std::ios::app | std::ios::binary);
        if (!out) return;
        if (!exists) {
            out << "time\tdevice\tmode\tcandidate_level\tscore\tconfidence\ttags\tapplied\ttext\thuman_label\tnotes\n";
        }
        std::time_t t = std::time(nullptr);
        std::tm tmv{};
        localtime_s(&tmv, &t);
        char ts[32] = {0};
        std::strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmv);
        out << ts << '\t' << SanitizeTsv(device_id) << '\t' << mode << '\t'
            << PolishDecisionLevelName(decision.level) << '\t' << decision.score << '\t'
            << decision.confidence << '\t' << SanitizeTsv(decision.tags) << '\t'
            << applied << '\t' << SanitizeTsv(text) << '\t' << '\t' << '\n';
    } catch (...) {
    }
}

static bool RefineResultSuspicious(const std::string& out, const std::string& src) {
    if (out.empty()) return true;
    static const char* kBanned[] = {
        "请把", "请提供", "请粘贴", "粘贴过来", "我会", "抱歉", "无法", "作为一个",
        "原始转录", "您提供", "please provide", "please paste", "I can", "I'm sorry",
        "As an AI", "as an AI", "I cannot", "I am unable"};
    for (const char* b : kBanned) {
        if (out.find(b) != std::string::npos) return true;
    }
    /* A short utterance should not balloon into a long explanation. */
    if (src.size() < 24 && out.size() > src.size() * 3 + 60) return true;
    if (out.size() > src.size() * 6 + 200) return true;
    return false;
}

void VoiceStickCoordinator::TransformText(const std::string& text,
                                          const OutputProfile& profile,
                                          std::function<void(bool, std::string)> completion) {
    if (profile.transform == TextTransform::kOriginal) {
        completion(true, text);
        return;
    }
    if (profile.transform == TextTransform::kRefine) {
        const bool has_llm = config_.asr_provider == AsrProvider::kOpenAI
            ? !config_.ActiveApiKey().empty()
            : config_.llm_api_key.find_first_not_of(" \t\r\n") != std::string::npos;
        if (!has_llm) {
            /* No LLM configured: use deterministic local de-duplication. */
            completion(true, RefineLocally(text));
            return;
        }
    }
    translator_.Transform(text, profile, config_.asr_hotwords,
                          [alive = alive_, post_to_ui = post_to_ui_, transform = profile.transform,
                           original = text, completion = std::move(completion)](bool ok, std::string result) mutable {
        if (!alive->load()) return;
        if (transform == TextTransform::kRefine) {
            if (!ok || RefineResultSuspicious(result, original)) {
                /* Model failed or misbehaved: fall back to local de-duplication. */
                ok = true;
                result = RefineLocally(original);
            }
        }
        auto deliver = [alive, ok, result = std::move(result), completion = std::move(completion)]() mutable {
            if (alive->load()) completion(ok, std::move(result));
        };
        if (post_to_ui) post_to_ui(std::move(deliver));
        else deliver();
    });
}

void VoiceStickCoordinator::BeginWaitingForAudioEnd(std::string_view reason) {
    if (waiting_for_audio_end_.load()) return;
    waiting_for_audio_end_.store(true);
    LogCoordinatorLine(std::string("waiting for audio END") +
                       (reason.empty() ? std::string() : " reason=" + std::string(reason)));
    EnterFinalizing("waiting_audio_end");
    ScheduleAudioEndTimeout(active_session_id_, active_device_id_);
}

void VoiceStickCoordinator::ScheduleAudioEndTimeout(std::optional<std::uint32_t> session_id,
                                                    std::optional<std::string> device_id) {
    const auto generation = audio_end_wait_generation_.fetch_add(1) + 1;
    std::thread([this, alive = alive_, post_to_ui = post_to_ui_, generation, session_id,
                 device_id = std::move(device_id)] {
        std::this_thread::sleep_for(kAudioEndTimeout);
        if (!alive->load()) return;
        auto finalize = [this, alive, generation, session_id, device_id] {
            if (!alive->load()) return;
            std::lock_guard lock(audio_mutex_);
            if (audio_end_wait_generation_.load() != generation ||
                !waiting_for_audio_end_.load() ||
                active_session_id_ != session_id ||
                active_device_id_ != device_id) return;
            LogCoordinatorLine("audio END timeout; finalizing buffered audio");
            SendFinalOggChunkIfNeeded(capture_clock_.DurationWithoutEnd());
        };
        if (post_to_ui) post_to_ui(std::move(finalize));
        else finalize();
    }).detach();
}

void VoiceStickCoordinator::CancelAudioEndTimeout() {
    waiting_for_audio_end_.store(false);
    audio_end_wait_generation_.fetch_add(1);
}

void VoiceStickCoordinator::FinishWithAsrError(const std::string& message, const std::string& partial_text) {
    const std::string final_partial = FinalLiveText(partial_text);
    FinishRecognitionCycle();
    asr_->Cancel();
    pending_paste_state_ = {};
    active_session_id_.reset();
    debug_audio_recorder_.Discard();
    if (!final_partial.empty()) {
        ui_->SetStatus("等待确认");
        EnterPausedConfirmation(final_partial, "asr_error_with_partial");
        return;
    }
    EnterError(message, "asr_error");
}

void VoiceStickCoordinator::RecoverFromAsrError(bool hide_overlay) {
    if (!is_showing_asr_error_) return;
    is_showing_asr_error_ = false;
    EnterReady("error_recovered", hide_overlay);
}

void VoiceStickCoordinator::PollForeground() {
    if (input_injector_) input_injector_->NoteForeground();
}

void VoiceStickCoordinator::ConfirmPendingPaste() {
    if (pending_paste_state_.kind != PendingPasteKind::kPaused || sending_confirmation_) return;
    const auto edited = ui_->EditedConfirmationText();
    const auto text = edited.value_or(pending_paste_state_.text);
    if (text.find_first_not_of(" \t\r\n") == std::string::npos) return;
    const auto confirmation_id = pending_paste_state_.confirmation_id;
    const bool use_current_field = pending_paste_state_.use_current_field;
    sending_confirmation_ = true;
    const bool pasted = input_injector_->PasteConfirmation(text, config_.auto_enter,
        use_current_field, [this] { ui_->ConcealConfirmation(); });
    sending_confirmation_ = false;
    if (pending_paste_state_.confirmation_id != confirmation_id) return;
    if (pasted) {
        FinishPendingPaste(text);
    } else {
        pending_paste_state_.text = text;
        UseCurrentFieldForConfirmation();
    }
}

void VoiceStickCoordinator::OnConfirmationDraftEdited(const std::string& text) {
    if (pending_paste_state_.kind != PendingPasteKind::kPaused || !active_device_id_) return;
    if (text == pending_paste_state_.text) return;
    pending_paste_state_.text = text;
    SendDisplayState("pending_confirmation", text, *active_device_id_);
}

void VoiceStickCoordinator::DismissPendingConfirmation() {
    if (pending_paste_state_.IsIdle()) return;
    StopShakeConfirmation();
    pending_paste_state_ = {};
    FinishRecognitionCycle();
    EnterReady("cancel_pending_paste");
}

void VoiceStickCoordinator::CompletePendingPaste(const std::string& text) {
    if (!input_injector_->Paste(text, config_.auto_enter)) {
        EnterPausedConfirmation(text, "paste_failed");
        UseCurrentFieldForConfirmation();
        return;
    }
    FinishPendingPaste(text);
}

void VoiceStickCoordinator::UseCurrentFieldForConfirmation() {
    pending_paste_state_.use_current_field = true;
    ui_->ShowPasteHere();
    if (active_device_id_) RefreshDeviceUiState(*active_device_id_);
}

void VoiceStickCoordinator::FinishPendingPaste(const std::string& text) {
    RememberInput(text);
    pending_paste_state_ = {};
    FinishRecognitionCycle();
    EnterReady("paste_complete");
}

void VoiceStickCoordinator::RememberInput(const std::string& text) {
    last_recoverable_text_ = text;
    last_recoverable_device_id_ = active_device_id_;
    ui_->SetHasRecoverableInput(true);
}

bool VoiceStickCoordinator::RestoreLastInputConfirmation(std::optional<std::string> device_id) {
    if (!pending_paste_state_.IsIdle() || session_state_ != SessionState::kReady ||
        active_session_id_.has_value() || !last_recoverable_text_.has_value()) {
        return false;
    }
    active_device_id_ = std::move(device_id);
    // Restore only the draft. The user may choose a field after opening it.
    EnterPausedConfirmation(*last_recoverable_text_, "restore_last_input");
    UseCurrentFieldForConfirmation();
    return true;
}

bool VoiceStickCoordinator::HandleFrontButtonDuringPendingPaste(const std::string& device_id) {
    if (pending_paste_state_.IsIdle()) return false;
    if (active_device_id_ != device_id) return true;
    ble_->ConsumeConfirmationPress(device_id);
    suppress_reopen_until_ms_ = SteadyNowMs() + 700;
    if (pending_paste_state_.kind == PendingPasteKind::kWaitingToPaste) {
        /* Pause the auto countdown on press. */
        EnterPausedConfirmation(pending_paste_state_.text, "pause_pending_paste");
    }
    /* Do NOT confirm here: for an (already) paused confirmation the button
     * gesture decides -- short press pastes, long press cancels (see
     * HandleButtonGesture). This stops a long-press from sending the message. */
    return true;
}

void VoiceStickCoordinator::CancelPendingPaste(const std::string& device_id) {
    if (active_session_id_.has_value()) {
        if (active_device_id_ == device_id) {
            CancelRecognitionInProgress();
        }
        return;
    }
    if (IsWaitingForFinalText()) {
        if (active_device_id_ == device_id) CancelRecognitionInProgress();
        else RefreshDeviceUiState(device_id);
        return;
    }
    if (pending_paste_state_.IsIdle()) {
        RestoreLastInputConfirmation(device_id);
        return;
    }
    if (active_device_id_ != device_id) return;
    DismissPendingConfirmation();
}

void VoiceStickCoordinator::CancelRecognitionInProgress() {
    active_session_id_.reset();
    asr_->Cancel();
    pending_paste_state_ = {};
    FinishRecognitionCycle();
    EnterReady("cancel_recognition");
}

void VoiceStickCoordinator::HandleDisconnectedCaptures() {
    if (is_shutdown_) return;
    for (auto it = subtitle_cycles_.begin(); it != subtitle_cycles_.end();) {
        const auto& device_id = it->first.first;
        if (!ble_->IsConnected(device_id)) {
            if (it->second->asr) it->second->asr->Cancel();
            it->second->debug_audio_recorder.Discard();
            ui_->HideOverlay();
            active_subtitle_sessions_.erase(device_id);
            it = subtitle_cycles_.erase(it);
        } else {
            ++it;
        }
    }
    std::lock_guard lock(audio_mutex_);
    if (!active_device_id_ || ble_->IsConnected(*active_device_id_)) return;
    switch (session_state_) {
    case SessionState::kRecording:
    case SessionState::kFinalizing:
        requires_manual_confirmation_after_disconnect_ = true;
        if (!sent_final_audio_chunk_) {
            LogCoordinatorLine("Device disconnected; finalizing buffered audio for confirmation");
            SendFinalOggChunkIfNeeded(capture_clock_.DurationWithoutEnd());
        }
        break;
    case SessionState::kPendingConfirmation:
        if (pending_paste_state_.kind == PendingPasteKind::kWaitingToPaste) {
            EnterPausedConfirmation(pending_paste_state_.text, "device_disconnected");
        }
        break;
    case SessionState::kError:
        RecoverFromAsrError();
        break;
    case SessionState::kPausedConfirmation:
    case SessionState::kReady:
        break;
    }
}

void VoiceStickCoordinator::FinishRecognitionCycle() {
    ++text_transform_generation_;
    CancelAudioEndTimeout();
    capture_clock_ = CaptureClock{};
    requires_manual_confirmation_after_disconnect_ = false;
    asr_started_ = false;
    sent_final_audio_chunk_ = false;
    pasted_final_text_ = false;
    buffered_ogg_chunks_.clear();
    ResetLivePartial();
}

void VoiceStickCoordinator::CheckFirmwareUpdates() {
    if (is_shutdown_ || paired_device_ids_.empty()) return;
    for (const auto hardware : FirmwareManifestClient::supported_hardware) {
        CheckFirmwareFeed(hardware, false);
    }
    RefreshFirmwareAvailability();
}

void VoiceStickCoordinator::CheckDeviceFirmwareUpdates(const std::string& device_id,
                                                        std::function<void(DeviceFirmwareInfo)> completion) {
    DeviceFirmwareInfo info;
    {
        std::lock_guard lock(firmware_mutex_);
        if (const auto entry = firmware_info_by_device_id_.find(device_id); entry != firmware_info_by_device_id_.end()) {
            info = entry->second;
        }
    }
    if (info.current_version.empty() || info.hardware.empty()) {
        info.error_message = "请连接设备并等待固件版本上报。";
        completion(std::move(info));
        return;
    }
    if (FirmwareManifestClient::ManifestUrlForHardware(info.hardware).empty()) {
        info.error_message = "此设备型号没有固件更新源。";
        completion(std::move(info));
        return;
    }
    const auto hardware = info.hardware;
    CheckFirmwareFeed(hardware, true,
        [info = std::move(info), completion = std::move(completion)]
        (const FirmwareManifest* manifest, std::string_view error) mutable {
            completion(EvaluateFirmwareAvailability(std::move(info), manifest, error, false, VOICESTICK_VERSION_STR));
        });
    RefreshFirmwareAvailability();
}

void VoiceStickCoordinator::CheckFirmwareFeed(std::string_view hardware, bool force,
                                               FirmwareFeedCompletion completion) {
    const auto url = FirmwareManifestClient::ManifestUrlForHardware(hardware);
    if (url.empty() || is_shutdown_) return;

    std::thread previous_check;
    {
        std::lock_guard lock(firmware_mutex_);
        auto& feed = firmware_feeds_[url];
        if (!force && std::chrono::steady_clock::now() < feed.next_check) return;
        if (completion) feed.completions.push_back(std::move(completion));
        if (feed.is_checking) return;
        feed.is_checking = true;
        feed.error_message.clear();
        previous_check = std::move(feed.worker);
    }
    if (previous_check.joinable()) previous_check.join();

    std::thread worker([this, alive = alive_, hardware = std::string(hardware), url] {
        std::string error;
        auto manifest = FirmwareManifestClient(url).FetchManifestSync(error);
        if (manifest && !IsFirmwareHardwareCompatible(hardware, {}, manifest->hardware)) {
            manifest.reset();
            error = "固件清单与预期的设备型号不匹配。";
        }
        if (!alive->load()) return;
        const bool compatible = manifest &&
            manifest->CheckWindowsAppVersion(VOICESTICK_VERSION_STR) == FirmwareAppCompatibility::kSupported;
        if (manifest) {
            LogCoordinatorLine("firmware manifest version=" + manifest->version + " hardware=" + manifest->hardware);
        } else {
            LogCoordinatorLine("firmware manifest check failed for " + hardware + ": " + error);
        }

        std::vector<FirmwareFeedCompletion> completions;
        {
            std::lock_guard lock(firmware_mutex_);
            auto& feed = firmware_feeds_.at(url);
            feed.next_check = std::chrono::steady_clock::now() +
                (compatible ? kFirmwareManifestCacheDuration : kFirmwareManifestRetryDelay);
            feed.manifest = manifest;
            feed.error_message = error;
            feed.is_checking = false;
            completions.swap(feed.completions);
        }
        RefreshFirmwareAvailability();
        for (auto& notify : completions) {
            if (!alive->load()) return;
            notify(manifest ? &*manifest : nullptr, error);
        }
    });
    std::lock_guard lock(firmware_mutex_);
    firmware_feeds_.at(url).worker = std::move(worker);
}

void VoiceStickCoordinator::RefreshFirmwareAvailability() {
    std::map<std::string, DeviceFirmwareInfo> snapshot;
    std::uint64_t revision;
    {
        std::lock_guard lock(firmware_mutex_);
        for (const auto& [device_id, info] : firmware_info_by_device_id_) {
            const auto url = FirmwareManifestClient::ManifestUrlForHardware(info.hardware);
            const auto feed = firmware_feeds_.find(url);
            if (feed == firmware_feeds_.end()) {
                snapshot.emplace(device_id, info);
                continue;
            }
            const auto& value = feed->second;
            snapshot.emplace(device_id, EvaluateFirmwareAvailability(
                info, value.manifest ? &*value.manifest : nullptr,
                value.error_message, value.is_checking, VOICESTICK_VERSION_STR));
        }
        revision = ++firmware_info_revision_;
    }
    ui_->SetFirmwareInfo(snapshot, revision);
}

bool VoiceStickCoordinator::IsWaitingForFinalText() const {
    return session_state_ == SessionState::kFinalizing;
}

void VoiceStickCoordinator::SetSessionState(SessionState state, std::string_view reason) {
    if (session_state_ == state) return;
    auto state_name = [](SessionState value) {
        switch (value) {
        case SessionState::kReady: return "ready";
        case SessionState::kRecording: return "recording";
        case SessionState::kFinalizing: return "finalizing";
        case SessionState::kPendingConfirmation: return "pending_confirmation";
        case SessionState::kPausedConfirmation: return "paused_confirmation";
        case SessionState::kError: return "error";
        }
        return "unknown";
    };
    LogCoordinatorLine("state " + std::string(state_name(session_state_)) +
                       " -> " + state_name(state) +
                       (reason.empty() ? std::string() : " reason=" + std::string(reason)));
    session_state_ = state;
}

void VoiceStickCoordinator::EnterReady(std::string_view reason, bool hide_overlay) {
    StopShakeConfirmation();
    const auto previous_device = active_device_id_;
    SetSessionState(SessionState::kReady, reason);
    ui_->SetStatus("就绪");
    if (previous_device) {
        const std::uint64_t now = SteadyNowMs();
        if (suppress_reopen_until_ms_ > now) {
            const std::uint64_t delay = suppress_reopen_until_ms_ - now;
            const std::string dev = *previous_device;
            const InteractionMode mode = config_.interaction_mode;
            std::thread([this, alive = alive_, dev, mode, delay] {
                std::this_thread::sleep_for(std::chrono::milliseconds(delay));
                if (!alive->load()) return;
                auto reopen = [this, dev, mode] { ble_->StartAudioIn(dev, mode); };
                if (post_to_ui_) post_to_ui_(std::move(reopen));
                else reopen();
            }).detach();
        } else {
            ble_->StartAudioIn(*previous_device, config_.interaction_mode);
        }
    }
    SendDisplayState("ready", "", previous_device);
    if (hide_overlay) ui_->HideOverlay();
    active_device_id_.reset();
}

void VoiceStickCoordinator::EnterFinalizing(std::string_view reason) {
    /* Stop the device microphone as soon as the utterance ends. Transcription and
     * polishing take seconds, and leaving capture running recorded ambient speech
     * and the device's own cue sounds into the next utterance. */
    if (active_device_id_) {
        ble_->StopAudioIn(*active_device_id_);
    }
    SetSessionState(SessionState::kFinalizing, reason);
    ui_->SetStatus("处理中");
    SendUiStateForActiveDevice("thinking");
}

void VoiceStickCoordinator::EnterPendingConfirmation(const std::string& text, std::string_view reason) {
    const int duration_ms = requires_manual_confirmation_after_disconnect_ ? -1 : config_.send_confirmation_ms;
    if (duration_ms == 0) {
        CompletePendingPaste(text);
        return;
    }
    input_injector_->CaptureConfirmationTarget();
    if (duration_ms < 0) {
        EnterPausedConfirmation(text, reason);
        return;
    }
    if (active_device_id_) {
        ble_->StopAudioIn(*active_device_id_);
    }
    const auto generation = ++confirmation_generation_;
    pending_paste_state_ = {PendingPasteKind::kWaitingToPaste, text, {}};
    SetSessionState(SessionState::kPendingConfirmation, reason);
    ui_->ShowFinalCountdown(text, active_device_id_, duration_ms, [this, generation, text] {
        if (confirmation_generation_ == generation &&
            pending_paste_state_.kind == PendingPasteKind::kWaitingToPaste) {
            CompletePendingPaste(text);
        }
    });
    SendUiStateForActiveDevice("pending_confirmation", text);
}

void VoiceStickCoordinator::EnterPausedConfirmation(const std::string& text, std::string_view reason) {
    pending_paste_state_ = {PendingPasteKind::kPaused, text, NewConfirmationId(), true};
    SetSessionState(SessionState::kPausedConfirmation, reason);
    ui_->SetStatus("等待确认");
    ui_->ShowPausedFinal(text, active_device_id_);
    if (active_device_id_) {
        ble_->StopAudioIn(*active_device_id_);
        RefreshDeviceUiState(*active_device_id_);
        StartShakeConfirmation(*active_device_id_);
    }
}

void VoiceStickCoordinator::EnterError(const std::string& message, std::string_view reason) {
    is_showing_asr_error_ = true;
    SetSessionState(SessionState::kError, reason);
    SendUiStateForActiveDevice("error", message);
    ui_->ShowError(message, active_device_id_, [this] { RecoverFromAsrError(false); });
}

void VoiceStickCoordinator::RefreshDeviceUiState(const std::string& device_id) {
    switch (session_state_) {
    case SessionState::kRecording:
        SendDisplayState(active_device_id_ == device_id ? "recording" : "ready", "", device_id);
        break;
    case SessionState::kFinalizing:
        SendDisplayState(active_device_id_ == device_id ? "thinking" : "ready", "", device_id);
        break;
    case SessionState::kPendingConfirmation:
    case SessionState::kPausedConfirmation:
        if (active_device_id_ == device_id) {
            SendDisplayState("pending_confirmation", pending_paste_state_.text, device_id);
        } else {
            SendDisplayState("ready", "", device_id);
        }
        break;
    case SessionState::kError:
        SendDisplayState(active_device_id_ == device_id ? "error" : "ready", "", device_id);
        break;
    case SessionState::kReady:
        SendDisplayState("ready", "", device_id);
        break;
    }
}

void VoiceStickCoordinator::SendDisplayState(const std::string& state,
                                             const std::string& text,
                                             const std::optional<std::string>& device_id) {
    if (state == "ready") {
        ble_->SetDisplay("idle", "", device_id);
    } else if (state == "recording") {
        if (device_id) ble_->SetVoiceWindow(*device_id, true);
        ble_->SetDisplay("recording", "", device_id);
    } else if (state == "thinking") {
        ble_->SetDisplay("busy", text, device_id);
    } else if (state == "pending_confirmation") {
        if (device_id) ble_->SetVoiceWindow(*device_id, true);
        ble_->SetDisplay("confirmation", text.empty() ? "Press to send" : text, device_id);
    } else if (state == "error") {
        ble_->SetDisplay("error", text, device_id);
    } else {
        ble_->SetDisplay("idle", text, device_id);
    }
    if (device_id && (state == "ready" || state == "error")) {
        ble_->SetVoiceWindow(*device_id, false);
    }
}

void VoiceStickCoordinator::SendUiStateForActiveDevice(const std::string& state, const std::string& text) {
    SendDisplayState(state, text, active_device_id_);
}

OutputProfile VoiceStickCoordinator::OutputProfileForDevice(const std::optional<std::string>& device_id) const {
    return config_.OutputProfileForDevice(device_id);
}

OverlayThemeColor VoiceStickCoordinator::ThemeColorForDevice(const std::string& device_id) const {
    auto it = config_.device_theme_colors.find(device_id);
    return it == config_.device_theme_colors.end() ? OverlayThemeColor::kWhite : it->second;
}

bool VoiceStickCoordinator::ShouldUseDefiniteSegments(const OutputProfile& profile) const {
    return profile.target == OutputTarget::kSubtitle &&
           config_.interaction_mode == InteractionMode::kClickToTalk &&
           config_.asr_provider != AsrProvider::kOpenAI &&
           profile.transform != TextTransform::kRefine &&
           !(config_.asr_provider == AsrProvider::kVoiceStickCloud && profile.transform != TextTransform::kOriginal);
}

AsrSessionOptions VoiceStickCoordinator::SessionOptions(const OutputProfile& profile) const {
    AsrSessionOptions options;
    options.hotwords = config_.asr_hotwords;
    options.show_utterances = ShouldUseDefiniteSegments(profile);
    options.result_type = options.show_utterances ? AsrResultType::kSingle : AsrResultType::kFull;
    if (config_.asr_provider == AsrProvider::kVoiceStickCloud &&
        profile.transform == TextTransform::kTranslate) {
        /* Cloud does translation, but "polish" is done locally with our own
         * strict prompt so it never turns into a chat reply. */
        options.cloud_text_profile = profile;
    }
    return options;
}

void VoiceStickCoordinator::CaptureClock::Observe(std::uint32_t timestamp_ms) {
    duration_ = std::max(duration_, ElapsedAt(timestamp_ms));
}

void VoiceStickCoordinator::CaptureClock::Stop(std::optional<std::uint32_t> timestamp_ms) {
    if (duration_at_stop_) return;
    duration_at_stop_ = timestamp_ms ? std::max(duration_, ElapsedAt(*timestamp_ms)) : DurationWithoutEnd();
}

double VoiceStickCoordinator::CaptureClock::DurationWithoutEnd() const {
    const double host_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - host_start_).count();
    return std::max(duration_, duration_at_stop_.value_or(host_elapsed));
}

double VoiceStickCoordinator::CaptureClock::ElapsedAt(std::uint32_t timestamp_ms) const {
    // The device clock wraps. An event stamped before START yields a negative interval.
    return static_cast<std::int32_t>(timestamp_ms - start_timestamp_ms_) / 1000.0;
}

} // namespace voicestick