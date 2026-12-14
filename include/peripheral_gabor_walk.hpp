#pragma once

#include <chrono>
#include <cmath>
#include <random>
#include <stdexcept>

namespace user_tasks::postsaccade_iso {

// Coordinates are angular offsets in arcminutes from the peripheral Gabor's nominal center.
// Each scheduled step has axis variance 2 * diffusionArcmin2PerSecond / updateRateHz.
class PeripheralGaborWalk {
public:
    using Clock = std::chrono::steady_clock;

    // Width/height are full angular extents; diffusion has units arcmin^2/second.
    void configure(double widthArcmin, double heightArcmin, double diffusionArcmin2PerSecond,
                   double updateRateHz) {
        if (!std::isfinite(widthArcmin) || widthArcmin <= 0.0 ||
            !std::isfinite(heightArcmin) || heightArcmin <= 0.0 ||
            !std::isfinite(diffusionArcmin2PerSecond) || diffusionArcmin2PerSecond < 0.0 ||
            !std::isfinite(updateRateHz) || updateRateHz <= 0.0)
            throw std::invalid_argument("Peripheral walk width, height and rate must be positive; diffusion must be nonnegative");
        halfWidthArcmin_ = widthArcmin / 2.0;
        halfHeightArcmin_ = heightArcmin / 2.0;
        interval_ = std::chrono::duration<double>(1.0 / updateRateHz);
        stepSigmaArcmin_ = std::sqrt(2.0 * diffusionArcmin2PerSecond / updateRateHz);
    }

    // Each new attempt starts at the nominal peripheral center.
    void reset(Clock::time_point now) {
        xArcmin_ = 0.0;
        yArcmin_ = 0.0;
        nextStep_ = now + std::chrono::duration_cast<Clock::duration>(interval_);
    }

    // At most one visible step per call; true means the position uniform may refresh.
    template <typename Engine>
    bool advance(Clock::time_point now, Engine& rng) {
        if (now < nextStep_) return false;
        // Never catch up missed frames with a burst of invisible steps.
        const auto interval = std::chrono::duration_cast<Clock::duration>(interval_);
        nextStep_ = now - nextStep_ >= interval ? now + interval : nextStep_ + interval;
        if (stepSigmaArcmin_ > 0.0) {
            std::normal_distribution<double> normal(0.0, stepSigmaArcmin_);
            xArcmin_ = reflect(xArcmin_ + normal(rng), halfWidthArcmin_);
            yArcmin_ = reflect(yArcmin_ + normal(rng), halfHeightArcmin_);
        }
        return true;
    }

    double xArcmin() const { return xArcmin_; }
    double yArcmin() const { return yArcmin_; }

private:
    static double reflect(double value, double halfExtent) {
        // Mirror at the walls, including the rare step crossing more than one wall.
        const double width = 2.0 * halfExtent;
        double phase = std::fmod(value + halfExtent, 2.0 * width);
        if (phase < 0.0) phase += 2.0 * width;
        return phase <= width ? phase - halfExtent : 3.0 * halfExtent - phase;
    }

    double halfWidthArcmin_ = 0.0;
    double halfHeightArcmin_ = 0.0;
    double stepSigmaArcmin_ = 0.0;
    double xArcmin_ = 0.0;
    double yArcmin_ = 0.0;
    std::chrono::duration<double> interval_{1.0 / 120.0};
    Clock::time_point nextStep_{};
};

}  // namespace user_tasks::postsaccade_iso
