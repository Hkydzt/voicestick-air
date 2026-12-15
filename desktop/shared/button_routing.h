#pragma once

#include "button_gesture_detector.h"

namespace voicestick {

// The small, explicit set of contexts the host must distinguish before it can
// turn a raw gesture into one action. Mouse/wheel/agent-alert are owned by the
// firmware contexts and never reach this resolver as normal gestures.
enum class ButtonContext {
    kNormal,
    kConfirmation,
};

inline const char* ButtonContextName(ButtonContext context) {
    return context == ButtonContext::kConfirmation ? "confirmation" : "normal";
}

// Single resolver for button gestures. Normal context reads the one user
// mapping table; system contexts are fixed and never fall through to it.
inline ButtonAction ResolveButtonGesture(ButtonContext context,
                                         const ButtonGestureConfig& config,
                                         ButtonId button,
                                         ButtonGesture gesture) {
    if (context == ButtonContext::kConfirmation) {
        if (button == ButtonId::kPrimary && gesture == ButtonGesture::kSingleClick)
            return ButtonAction::kConfirmPaste;
        if (button == ButtonId::kPrimary &&
            (gesture == ButtonGesture::kDoubleClick || gesture == ButtonGesture::kLongPress))
            return ButtonAction::kDismissConfirmation;
        if (button == ButtonId::kSecondary && gesture == ButtonGesture::kSingleClick)
            return ButtonAction::kDismissConfirmation;
        return ButtonAction::kNone;
    }
    return ButtonActionForGesture(config, button, gesture);
}

}  // namespace voicestick
