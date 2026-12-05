// Turns absolute targets ("tap here") into relative HID mouse reports for the
// iOS AssistiveTouch pointer, which only understands relative movement.
//
// Strategy (docs/INPUT_GUIDE.md §3):
//  1. "Home" the pointer by pushing it far past the top-left corner — iOS clamps
//     it at (0,0), giving a known reference without any feedback channel.
//  2. Track the estimated position and move by delta = target - estimate.
//  3. Use small, uniform steps so the movement stays in the linear part of the
//     iOS acceleration curve; the counts-per-point gain is measured once with
//     the calibration wizard.
//  4. Optionally re-home every N actions to cancel accumulated drift.
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace pcm::control {

struct PointerConfig {
    double widthPt = 393.0;        // iOS logical screen size in points, *as currently displayed*
    double heightPt = 852.0;
    double countsPerPoint = 1.0;   // HID counts needed to move one point (calibrated)
    int maxStep = 24;              // max |dx|,|dy| per report while aiming
    int homeStep = 127;            // homing can use big steps: overshoot makes acceleration irrelevant
    double homeOvershoot = 1.5;    // how far past the corner homing pushes
    int rehomeEvery = 0;           // 0 = never automatically
};

class PointerTracker {
public:
    using Step = std::pair<int16_t, int16_t>;

    void configure(const PointerConfig& cfg);
    const PointerConfig& config() const { return cfg_; }

    std::vector<Step> homeSteps();
    // Target in normalised display coordinates (0..1).
    std::vector<Step> moveTo(double xNorm, double yNorm);
    // Relative movement already sent by someone else (e.g. raw mouse passthrough).
    void applyRelative(int dx, int dy);
    // Call after each click/tap; returns true when a re-home is due.
    bool noteAction();

    void invalidate() { homed_ = false; }
    bool homed() const { return homed_; }
    double xPt() const { return x_; }
    double yPt() const { return y_; }

private:
    std::vector<Step> splitCounts(long cx, long cy, int maxStep) const;
    void clampPosition();

    PointerConfig cfg_;
    double x_ = 0.0, y_ = 0.0;   // estimated position, points
    double remX_ = 0.0, remY_ = 0.0;  // sub-count remainders
    bool homed_ = false;
    int actionsSinceHome_ = 0;
};

}  // namespace pcm::control
