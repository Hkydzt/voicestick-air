#pragma once

#include "app_config.h"
#include "voice_stick_coordinator.h"

#include <Windows.h>
#include <ole2.h>
#include <UIAutomationClient.h>
#include <wrl/client.h>

#include <string>
#include <atomic>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace voicestick {

class InputInjectorWin : public InputInjector {
public:
    ~InputInjectorWin() override;
    bool Paste(const std::string& text, bool press_enter) override;
    bool PasteConfirmation(const std::string& text, bool press_enter, bool use_current_field,
                           const std::function<void()>& conceal) override;
    bool FocusNextInputField() override;
    void SwitchTask() override;
    void TaskSwitchBegin() override;
    void TaskSwitchEnd() override;
    void TaskSwitchStep(bool forward) override;
    void TaskSwitchQuick(bool forward) override;
    void PressEnter() override;
    void MouseMove(int dx, int dy) override;
    void MouseButton(bool right) override;
    void MouseWheel(int tips) override;
    void MouseWheelAtCursor(int tips) override;
    void MouseLeftDown() override;
    void MouseLeftUp() override;
    void CaptureForegroundTarget();
    /* Whitelist app cycling used by ButtonAction::kSwitchApp. CaptureApp records
     * the current foreground app (exe path + focused field) so it can be offered
     * in the settings list; SwitchApp activates the next running whitelisted app. */
    std::optional<AppConfig::SavedApp> CaptureApp();
    void ForgetApp(const std::string& path);
    std::optional<std::string> SwitchApp(const std::vector<AppConfig::SavedApp>& apps);
    void CaptureConfirmationTarget() override;
    void NoteForeground() override;
    void SetClipboardOwner(HWND owner) { clipboard_owner_ = owner; }

private:
    enum class FocusPolicy { kWindow, kOriginalField, kCurrentField };

    struct Target {
        HWND window = nullptr;
        HWND control = nullptr;
        DWORD process = 0;
        Microsoft::WRL::ComPtr<IUIAutomationElement> field;
    };

    IUIAutomation* Automation();
    void MousePumpLoop();
    Target ForegroundTarget();
    bool IsTargetFocused(const Target& target);
    bool RestoreFocus(const Target& target);
    bool PasteTo(const Target& target, const std::string& text, bool press_enter, FocusPolicy focus);
    static std::wstring Utf16FromUtf8(const std::string& text);
    Target target_;
    Target last_external_;
    /* GetTickCount64 when last_external_ was captured; CaptureApp only trusts a
     * recent snapshot so a stale window is never recorded as the current app. */
    unsigned long long last_external_ms_ = 0;
    std::map<std::string, Target> app_targets_;
    std::string last_switched_;
    Microsoft::WRL::ComPtr<IUIAutomation2> automation_;
    HWND clipboard_owner_ = nullptr;
    /* 4ms smoothing pump: spread each received delta into small continuous moves
     * so the pointer glides instead of jumping in bursts. */
    std::thread mouse_pump_;
    std::atomic_bool mouse_pump_run_{false};
    bool mouse_pump_started_ = false;
    std::mutex mouse_mutex_;
    double mouse_pend_x_ = 0.0;
    double mouse_pend_y_ = 0.0;
    double mouse_vel_x_ = 0.0;   /* px per ms (EMA) */
    double mouse_vel_y_ = 0.0;
    unsigned long long mouse_last_ms_ = 0;
};

} // namespace voicestick