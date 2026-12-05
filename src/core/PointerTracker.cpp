#include "PointerTracker.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace pcm::control {

void PointerTracker::configure(const PointerConfig& cfg) {
    cfg_ = cfg;
    if (cfg_.countsPerPoint <= 0.0) cfg_.countsPerPoint = 1.0;
    if (cfg_.maxStep < 1) cfg_.maxStep = 1;
    if (cfg_.maxStep > 127) cfg_.maxStep = 127;
    cfg_.homeStep = cfg_.homeStep < 1 ? 1 : (cfg_.homeStep > 127 ? 127 : cfg_.homeStep);
    homed_ = false;
}

std::vector<PointerTracker::Step> PointerTracker::splitCounts(long cx, long cy, int maxStep) const {
    std::vector<Step> out;
    const long ax = std::labs(cx), ay = std::labs(cy);
    const long biggest = std::max(ax, ay);
    if (biggest == 0) return out;
    const long n = (biggest + maxStep - 1) / maxStep;
    long sentX = 0, sentY = 0;
    for (long i = 1; i <= n; ++i) {
        // Distribute evenly; the last step absorbs rounding.
        const double frac = static_cast<double>(i) / static_cast<double>(n);
        const long tx = static_cast<long>(std::llround(static_cast<double>(cx) * frac));
        const long ty = static_cast<long>(std::llround(static_cast<double>(cy) * frac));
        out.emplace_back(static_cast<int16_t>(tx - sentX), static_cast<int16_t>(ty - sentY));
        sentX = tx;
        sentY = ty;
    }
    return out;
}

void PointerTracker::clampPosition() {
    x_ = std::clamp(x_, 0.0, cfg_.widthPt);
    y_ = std::clamp(y_, 0.0, cfg_.heightPt);
}

std::vector<PointerTracker::Step> PointerTracker::homeSteps() {
    const double span = (cfg_.widthPt + cfg_.heightPt) * cfg_.countsPerPoint * cfg_.homeOvershoot;
    const long c = -static_cast<long>(std::ceil(span));
    auto steps = splitCounts(c, c, cfg_.homeStep);
    x_ = y_ = 0.0;
    remX_ = remY_ = 0.0;
    homed_ = true;
    actionsSinceHome_ = 0;
    return steps;
}

std::vector<PointerTracker::Step> PointerTracker::moveTo(double xNorm, double yNorm) {
    std::vector<Step> steps;
    if (!homed_) steps = homeSteps();
    const double tx = std::clamp(xNorm, 0.0, 1.0) * cfg_.widthPt;
    const double ty = std::clamp(yNorm, 0.0, 1.0) * cfg_.heightPt;
    const double wantX = (tx - x_) * cfg_.countsPerPoint + remX_;
    const double wantY = (ty - y_) * cfg_.countsPerPoint + remY_;
    const long cx = std::lround(wantX);
    const long cy = std::lround(wantY);
    remX_ = wantX - static_cast<double>(cx);
    remY_ = wantY - static_cast<double>(cy);
    auto move = splitCounts(cx, cy, cfg_.maxStep);
    steps.insert(steps.end(), move.begin(), move.end());
    x_ += static_cast<double>(cx) / cfg_.countsPerPoint;
    y_ += static_cast<double>(cy) / cfg_.countsPerPoint;
    clampPosition();
    return steps;
}

void PointerTracker::applyRelative(int dx, int dy) {
    x_ += dx / cfg_.countsPerPoint;
    y_ += dy / cfg_.countsPerPoint;
    clampPosition();
}

bool PointerTracker::noteAction() {
    ++actionsSinceHome_;
    if (cfg_.rehomeEvery > 0 && actionsSinceHome_ >= cfg_.rehomeEvery) {
        homed_ = false;
        return true;
    }
    return false;
}

}  // namespace pcm::control
