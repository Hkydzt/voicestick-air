#pragma once

#include <cassert>

#include "../button_gesture_detector.h"
#include "../button_routing.h"

namespace voicestick {

inline void TestButtonGestureDetectorSingleClick() {
    ButtonGestureDetector detector;
    detector.Press(ButtonId::kSecondary, 1000);
    assert(detector.IsDown(ButtonId::kSecondary));
    auto event = detector.Release(ButtonId::kSecondary, 1100);
    assert(!event.has_value());
    assert(!detector.Tick(1249).has_value());
    event = detector.Tick(1350);
    assert(event && event->button == ButtonId::kSecondary);
    assert(event->gesture == ButtonGesture::kSingleClick);
}

inline void TestButtonGestureDetectorDoubleClick() {
    ButtonGestureDetector detector;
    detector.Press(ButtonId::kSecondary, 1000);
    detector.Release(ButtonId::kSecondary, 1050);
    detector.Press(ButtonId::kSecondary, 1150);
    auto event = detector.Release(ButtonId::kSecondary, 1200);
    assert(!event.has_value());
    assert(!detector.Tick(1449).has_value());
    event = detector.Tick(1450);
    assert(event && event->gesture == ButtonGesture::kDoubleClick);
}

inline void TestButtonGestureDetectorTripleClick() {
    ButtonGestureDetector detector;
    detector.Press(ButtonId::kSecondary, 1000);
    detector.Release(ButtonId::kSecondary, 1040);
    detector.Press(ButtonId::kSecondary, 1120);
    detector.Release(ButtonId::kSecondary, 1160);
    detector.Press(ButtonId::kSecondary, 1240);
    auto event = detector.Release(ButtonId::kSecondary, 1280);
    assert(event && event->gesture == ButtonGesture::kTripleClick);
    assert(!detector.Tick(2000).has_value());
}

inline void TestButtonGestureDetectorLongPress() {
    ButtonGestureDetector detector;
    detector.Press(ButtonId::kPrimary, 1000);
    assert(!detector.Tick(1799).has_value());
    auto event = detector.Tick(1800);
    assert(event && event->button == ButtonId::kPrimary);
    assert(event->gesture == ButtonGesture::kLongPress);
    // Releasing after a long press must not also produce a click.
    assert(!detector.Release(ButtonId::kPrimary, 1900).has_value());
    assert(!detector.Tick(2300).has_value());
}

inline void TestButtonGestureDetectorSeparateButtonsAndReset() {
    ButtonGestureDetector detector;
    detector.Press(ButtonId::kPrimary, 1000);
    detector.Press(ButtonId::kSecondary, 1010);
    detector.Release(ButtonId::kPrimary, 1030);
    detector.Release(ButtonId::kSecondary, 1040);
    detector.Reset();
    assert(!detector.Tick(1400).has_value());
    assert(!detector.IsDown(ButtonId::kPrimary));
    assert(!detector.IsDown(ButtonId::kSecondary));
}

inline void TestButtonGestureConfigMapping() {
    ButtonGestureConfig config;
    assert(config.primary_single == ButtonAction::kRecordToggle);
    assert(config.primary_double == ButtonAction::kCancelRestore);
    assert(config.primary_triple == ButtonAction::kToggleMouseMode);
    assert(config.primary_long == ButtonAction::kWheelMode);
    assert(config.secondary_single == ButtonAction::kFocusNextInput);
    assert(config.secondary_long == ButtonAction::kSwitchTask);
    assert(ButtonActionForGesture(config, ButtonId::kSecondary,
                                  ButtonGesture::kSingleClick) == ButtonAction::kFocusNextInput);
    config.primary_long = ButtonAction::kOpenSettings;
    assert(ButtonActionForGesture(config, ButtonId::kPrimary,
                                  ButtonGesture::kLongPress) == ButtonAction::kOpenSettings);
    assert(ButtonActionFromName("toggle_interaction_mode") == ButtonAction::kToggleInteractionMode);
    assert(ButtonActionFromName("record_toggle") == ButtonAction::kRecordToggle);
    assert(ButtonActionFromName("wheel_mode") == ButtonAction::kWheelMode);
    assert(ButtonActionFromName("bogus") == ButtonAction::kNone);
    assert(ResolveButtonGesture(ButtonContext::kNormal, config,
                                ButtonId::kPrimary, ButtonGesture::kLongPress) == ButtonAction::kOpenSettings);
}

inline void TestButtonRouterConfirmationContext() {
    ButtonGestureConfig config;
    assert(ResolveButtonGesture(ButtonContext::kConfirmation, config, ButtonId::kPrimary,
                                ButtonGesture::kSingleClick) == ButtonAction::kConfirmPaste);
    assert(ResolveButtonGesture(ButtonContext::kConfirmation, config, ButtonId::kPrimary,
                                ButtonGesture::kDoubleClick) == ButtonAction::kDismissConfirmation);
    assert(ResolveButtonGesture(ButtonContext::kConfirmation, config, ButtonId::kPrimary,
                                ButtonGesture::kLongPress) == ButtonAction::kDismissConfirmation);
    assert(ResolveButtonGesture(ButtonContext::kConfirmation, config, ButtonId::kSecondary,
                                ButtonGesture::kSingleClick) == ButtonAction::kDismissConfirmation);
    assert(ResolveButtonGesture(ButtonContext::kConfirmation, config, ButtonId::kPrimary,
                                ButtonGesture::kTripleClick) == ButtonAction::kNone);
}

inline void RunButtonGestureDetectorTests() {
    TestButtonGestureDetectorSingleClick();
    TestButtonGestureDetectorDoubleClick();
    TestButtonGestureDetectorTripleClick();
    TestButtonGestureDetectorLongPress();
    TestButtonGestureDetectorSeparateButtonsAndReset();
    TestButtonGestureConfigMapping();
    TestButtonRouterConfirmationContext();
}

} // namespace voicestick