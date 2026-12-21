#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace voicestick {

// Gestures are recognised per physical button. The detector never decides
// what a gesture should do; callers map it through ButtonGestureConfig.
enum class ButtonId {
    kPrimary,
    kSecondary,
};

enum class ButtonGesture {
    kSingleClick,
    kDoubleClick,
    kTripleClick,
    kLongPress,
};

enum class ButtonAction {
    kNone,
    kCancelRestore,
    kRestoreLastInput,
    kOpenSettings,
    kToggleInteractionMode,
    kFocusNextInput,
    kSwitchTask,
    /* Cycle through the user's configured app whitelist (saved_apps) instead of
     * the OS Alt+Tab stack. Selected per gesture in the settings dialog. */
    kSwitchApp,
    /* Toggle the current foreground app in/out of the switch whitelist. Bound to
     * a gesture so capture happens while the user's real app is foreground --
     * a tray menu cannot do this because the menu itself steals focus. */
    kSaveApp,
    kTaskNext,
    kTaskPrev,
    /* Unified button contract (schema v2). */
    kRecordToggle,
    kConfirmPaste,
    kDismissConfirmation,
    kToggleMouseMode,
    kWheelMode,
    /* 进入手势菜单（摇一摇打开、倾斜选择、松开确认）。由按键设置在任意手势上绑定。 */
    kGestureMenu,
};

struct ButtonGestureConfig {
    /* The complete default normal-context button map (schema v2). */
    ButtonAction primary_single = ButtonAction::kRecordToggle;
    ButtonAction primary_double = ButtonAction::kCancelRestore;
    ButtonAction primary_triple = ButtonAction::kToggleMouseMode;
    ButtonAction primary_long = ButtonAction::kWheelMode;
    ButtonAction secondary_single = ButtonAction::kFocusNextInput;
    ButtonAction secondary_double = ButtonAction::kNone;
    ButtonAction secondary_triple = ButtonAction::kNone;
    ButtonAction secondary_long = ButtonAction::kSwitchTask;

    bool operator==(const ButtonGestureConfig& other) const = default;
};

struct TiltGestureConfig {
    bool enabled = false;
    ButtonAction left = ButtonAction::kNone;
    ButtonAction right = ButtonAction::kNone;
    ButtonAction forward = ButtonAction::kNone;
    ButtonAction back = ButtonAction::kNone;

    bool operator==(const TiltGestureConfig& other) const = default;
};

struct ButtonGestureEvent {
    ButtonId button = ButtonId::kPrimary;
    ButtonGesture gesture = ButtonGesture::kSingleClick;
};

inline const char* ButtonGestureName(ButtonGesture gesture) {
    switch (gesture) {
    case ButtonGesture::kDoubleClick: return "double_click";
    case ButtonGesture::kTripleClick: return "triple_click";
    case ButtonGesture::kLongPress: return "long_press";
    case ButtonGesture::kSingleClick:
    default: return "single_click";
    }
}

inline const char* ButtonActionName(ButtonAction action) {
    switch (action) {
    case ButtonAction::kCancelRestore: return "cancel_restore";
    case ButtonAction::kRestoreLastInput: return "restore_last_input";
    case ButtonAction::kOpenSettings: return "open_settings";
    case ButtonAction::kToggleInteractionMode: return "toggle_interaction_mode";
    case ButtonAction::kFocusNextInput: return "focus_next_input";
    case ButtonAction::kSwitchTask: return "switch_task";
    case ButtonAction::kSwitchApp: return "switch_app";
    case ButtonAction::kSaveApp: return "save_app";
    case ButtonAction::kTaskNext: return "task_next";
    case ButtonAction::kTaskPrev: return "task_prev";
    case ButtonAction::kRecordToggle: return "record_toggle";
    case ButtonAction::kConfirmPaste: return "confirm_paste";
    case ButtonAction::kDismissConfirmation: return "dismiss_confirmation";
    case ButtonAction::kToggleMouseMode: return "toggle_mouse_mode";
    case ButtonAction::kWheelMode: return "wheel_mode";
    case ButtonAction::kGestureMenu: return "gesture_menu";
    case ButtonAction::kNone:
    default: return "none";
    }
}

inline ButtonAction ButtonActionFromName(std::string_view name) {
    if (name == "cancel_restore") return ButtonAction::kCancelRestore;
    if (name == "restore_last_input") return ButtonAction::kRestoreLastInput;
    if (name == "open_settings") return ButtonAction::kOpenSettings;
    if (name == "toggle_interaction_mode") return ButtonAction::kToggleInteractionMode;
    if (name == "focus_next_input") return ButtonAction::kFocusNextInput;
    if (name == "switch_task") return ButtonAction::kSwitchTask;
    if (name == "switch_app") return ButtonAction::kSwitchApp;
    if (name == "save_app") return ButtonAction::kSaveApp;
    if (name == "task_next") return ButtonAction::kTaskNext;
    if (name == "task_prev") return ButtonAction::kTaskPrev;
    if (name == "record_toggle") return ButtonAction::kRecordToggle;
    if (name == "confirm_paste") return ButtonAction::kConfirmPaste;
    if (name == "dismiss_confirmation") return ButtonAction::kDismissConfirmation;
    if (name == "toggle_mouse_mode") return ButtonAction::kToggleMouseMode;
    if (name == "wheel_mode") return ButtonAction::kWheelMode;
    if (name == "gesture_menu") return ButtonAction::kGestureMenu;
    return ButtonAction::kNone;
}

inline const char* ButtonActionDisplayName(ButtonAction action) {
    switch (action) {
    case ButtonAction::kCancelRestore: return "Cancel / Restore";
    case ButtonAction::kRestoreLastInput: return "Restore Last Input";
    case ButtonAction::kOpenSettings: return "Open Settings";
    case ButtonAction::kToggleInteractionMode: return "Toggle Interaction Mode";
    case ButtonAction::kFocusNextInput: return "Find / Switch Input Field";
    case ButtonAction::kSwitchTask: return "Switch Task (Alt+Tab)";
    case ButtonAction::kSwitchApp: return "Switch App (whitelist)";
    case ButtonAction::kSaveApp: return "Save App to whitelist";
    case ButtonAction::kTaskNext: return "Next (Tab)";
    case ButtonAction::kTaskPrev: return "Previous (Shift+Tab)";
    case ButtonAction::kRecordToggle: return "Start / Stop Recording";
    case ButtonAction::kConfirmPaste: return "Confirm / Paste";
    case ButtonAction::kDismissConfirmation: return "Dismiss Confirmation";
    case ButtonAction::kToggleMouseMode: return "Toggle Mouse Mode";
    case ButtonAction::kWheelMode: return "Wheel Mode (hold)";
    case ButtonAction::kGestureMenu: return "Gesture Menu";
    case ButtonAction::kNone:
    default: return "None";
    }
}

inline ButtonAction ButtonActionForGesture(const ButtonGestureConfig& config,
                                           ButtonId button,
                                           ButtonGesture gesture) {
    if (button == ButtonId::kPrimary) {
        switch (gesture) {
        case ButtonGesture::kSingleClick: return config.primary_single;
        case ButtonGesture::kDoubleClick: return config.primary_double;
        case ButtonGesture::kTripleClick: return config.primary_triple;
        case ButtonGesture::kLongPress: return config.primary_long;
        }
    }
    switch (gesture) {
    case ButtonGesture::kSingleClick: return config.secondary_single;
    case ButtonGesture::kDoubleClick: return config.secondary_double;
    case ButtonGesture::kTripleClick: return config.secondary_triple;
    case ButtonGesture::kLongPress: return config.secondary_long;
    }
    return ButtonAction::kNone;
}

// Header-only gesture state machine shared by the desktop clients. Timestamps
// are caller-provided monotonic milliseconds. Tick() must be called regularly
// (about every 25 ms) so pending single/double clicks and long presses fire
// even when no further button event arrives.
class ButtonGestureDetector {
public:
    static constexpr std::uint64_t kDoubleClickWindowMs = 250;
    static constexpr std::uint64_t kLongPressThresholdMs = 800;

    void Press(ButtonId button, std::uint64_t now_ms, std::optional<ButtonGestureEvent>* emitted = nullptr) {
        auto& state = StateFor(button);
        if (state.down) return;
        if (state.click_count > 0 && now_ms - state.last_release_ms >= kDoubleClickWindowMs) {
            if (emitted) *emitted = ButtonGestureEvent{button, state.click_count == 1
                                                                  ? ButtonGesture::kSingleClick
                                                                  : ButtonGesture::kDoubleClick};
            state.click_count = 0;
        }
        state.down = true;
        state.down_at_ms = now_ms;
        state.long_fired = false;
    }

    std::optional<ButtonGestureEvent> Release(ButtonId button, std::uint64_t now_ms) {
        auto& state = StateFor(button);
        if (!state.down) return std::nullopt;
        state.down = false;
        if (state.long_fired) {
            state.long_fired = false;
            state.click_count = 0;
            return std::nullopt;
        }
        ++state.click_count;
        state.last_release_ms = now_ms;
        if (state.click_count >= 3) {
            state.click_count = 0;
            return ButtonGestureEvent{button, ButtonGesture::kTripleClick};
        }
        return std::nullopt;
    }

    std::optional<ButtonGestureEvent> Tick(std::uint64_t now_ms) {
        for (std::size_t index = 0; index < states_.size(); ++index) {
            auto& state = states_[index];
            const auto button = static_cast<ButtonId>(index);
            if (state.down) {
                if (!state.long_fired && now_ms >= state.down_at_ms &&
                    now_ms - state.down_at_ms >= kLongPressThresholdMs) {
                    state.long_fired = true;
                    state.click_count = 0;
                    return ButtonGestureEvent{button, ButtonGesture::kLongPress};
                }
            } else if (state.click_count > 0 && now_ms >= state.last_release_ms &&
                       now_ms - state.last_release_ms >= kDoubleClickWindowMs) {
                const auto gesture = state.click_count == 1 ? ButtonGesture::kSingleClick
                                                             : ButtonGesture::kDoubleClick;
                state.click_count = 0;
                return ButtonGestureEvent{button, gesture};
            }
        }
        return std::nullopt;
    }

    // True while a click is waiting for a possible second/third click, or a
    // press is waiting for the long-press threshold.
    bool HasPending() const {
        for (const auto& state : states_) {
            if (state.click_count > 0 || (state.down && !state.long_fired)) return true;
        }
        return false;
    }

    bool IsDown(ButtonId button) const {
        return states_[static_cast<std::size_t>(button)].down;
    }

    void Reset() {
        states_ = {};
    }

private:
    struct State {
        bool down = false;
        bool long_fired = false;
        int click_count = 0;
        std::uint64_t down_at_ms = 0;
        std::uint64_t last_release_ms = 0;
    };

    State& StateFor(ButtonId button) {
        return states_[static_cast<std::size_t>(button)];
    }

    std::array<State, 2> states_{};
};

} // namespace voicestick