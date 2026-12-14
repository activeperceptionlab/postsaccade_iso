#pragma once
#include <deque>
#include <stdexcept>
#include <numeric>

namespace user_tasks::postsaccade_iso {
// Last N valid orientation judgments at one physical location.
class RollingAccuracy {
public:
    void reset(int window) {
        if (window <= 0) throw std::invalid_argument("accuracyWindowTrials must be positive");
        window_ = window;
        responses_.clear();
    }
    void observe(bool valid, bool correct) {
        if (!valid) return;
        responses_.push_back(correct ? 1 : 0);
        if (static_cast<int>(responses_.size()) > window_) responses_.pop_front();
    }
    int samples() const { return static_cast<int>(responses_.size()); }
    // -1 distinguishes an empty window from 0% accuracy.
    float percent() const {
        return samples() ? 100.0f * std::accumulate(responses_.begin(), responses_.end(), 0) / samples() : -1.0f;
    }
private:
    int window_ = 0; // Populated by reset() from the launch configuration.
    std::deque<int> responses_;
};
}
