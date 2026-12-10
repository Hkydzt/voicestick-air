#pragma once

// Header-only tilt ("attitude") detector for the 6-axis IMU used by the desktop
// client to trigger tilt_gestures actions.
//
// IMPORTANT: this deliberately matches the on-device level dot's frame so that
// "tilt until the dot is at the right edge" fires the "right" gesture:
//   horizontal = -ay   (dot X)
//   vertical   = -ax   (dot Y)
// (device rests flat screen-up; gravity then sits on Z, and tilting moves ax/ay)

#include <cmath>
#include <cstdint>
#include <optional>

namespace voicestick {

enum class TiltDirection { kLeft, kRight, kForward, kBack };

struct TiltDetectorConfig {
    float trigger_g = 0.40f;      // |horizontal| or |vertical| to fire (~23 deg)
    float release_g = 0.18f;      // both below this = level again (re-arm)
    std::uint32_t hold_ms = 250;  // must stay tilted this long to fire
};

class TiltDetector {
public:
    explicit TiltDetector(TiltDetectorConfig config = TiltDetectorConfig{}) : config_(config) {}

    std::optional<TiltDirection> Sample(float ax, float ay, float az, std::uint32_t now_ms) {
        (void)az;
        const float h = -ay;   // dot horizontal
        const float v = -ax;   // dot vertical
        const float mh = std::fabs(h);
        const float mv = std::fabs(v);
        if (mh < config_.release_g && mv < config_.release_g) {
            armed_ = true;
            candidate_ = std::nullopt;
            return std::nullopt;
        }
        if (!armed_) return std::nullopt;
        const bool horiz = mh >= mv;
        const float prim = horiz ? mh : mv;
        if (prim < config_.trigger_g) {
            candidate_ = std::nullopt;
            return std::nullopt;
        }
        const TiltDirection dir = horiz
            ? (h >= 0.0f ? TiltDirection::kRight : TiltDirection::kLeft)
            : (v >= 0.0f ? TiltDirection::kForward : TiltDirection::kBack);
        if (!candidate_ || *candidate_ != dir) {
            candidate_ = dir;
            candidate_since_ms_ = now_ms;
            return std::nullopt;
        }
        if (static_cast<std::uint32_t>(now_ms - candidate_since_ms_) >= config_.hold_ms) {
            armed_ = false;
            candidate_ = std::nullopt;
            return dir;
        }
        return std::nullopt;
    }

    void Reset() { armed_ = true; candidate_ = std::nullopt; }
    void ResetBaseline() { armed_ = true; candidate_ = std::nullopt; }

private:
    TiltDetectorConfig config_;
    bool armed_ = true;
    std::optional<TiltDirection> candidate_;
    std::uint32_t candidate_since_ms_ = 0;
};

} // namespace voicestick
