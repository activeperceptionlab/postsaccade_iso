#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace user_tasks::postsaccade_iso {

// PEST: accumulate evidence at one level, then choose a step from adjustment
// history. Log storage implements multiplicative factors without overflow.
class ContrastStaircase
{
public:
    // Positive levels retain multiplicative PEST; zero is an explicit endpoint.
    static constexpr double minimumContrast() { return 0.0; }
    static constexpr double maximumContrast() { return 1.0; }
    // Fixed PEST algorithm constants; launch settings live only in configuration.
    static constexpr double targetAccuracy = 0.75;
    static constexpr double waldConstant = 1.0;
    static constexpr int minEstimateSamples = 20;

    // The experiment supplies all launch settings. Standalone callers default
    // to a one-code peak step at full contrast and a factor-ten cap.
    void reset(double start, int targetTrials, int maxAttempts,
               double factor, double minimum = minimumContrast(), double maximum = maximumContrast(),
               double minContrastStep = 1.0 / 127.5, double maxFactor = 10.0)
    {
        if (!std::isfinite(minimum) || !std::isfinite(maximum) || minimum < 0 ||
            maximum > 1 || maximum < minimum || !std::isfinite(start) || start < minimum || start > maximum)
            throw std::invalid_argument("Require 0 <= pestMinContrast <= each PEST starting contrast <= pestMaxContrast <= 1");
        if (targetTrials < minEstimateSamples || maxAttempts < targetTrials ||
            !std::isfinite(maxFactor) || maxFactor <= 1 ||
            !std::isfinite(factor) || factor <= 1 || factor > maxFactor ||
            !std::isfinite(minContrastStep) || minContrastStep <= 0 ||
            (minimum < maximum && (minContrastStep > maximum - minimum ||
             (minimum > 0 && minContrastStep > minimum * (maxFactor - 1)))))
            throw std::invalid_argument("Invalid PEST contrast settings");
        *this = ContrastStaircase{};
        minimum_ = minimum;
        maximum_ = maximum;
        minContrastStep_ = minContrastStep;
        maxStep_ = std::log10(maxFactor);
        level_ = std::log10(start);
        target_ = targetTrials;
        maxAttempts_ = maxAttempts;
        step_ = std::log10(factor);
    }

    static void validateContrast(double contrast)
    {
        if (!std::isfinite(contrast) || contrast < minimumContrast() || contrast > maximumContrast())
            throw std::invalid_argument("Contrast must be a finite fraction in [0,1]");
    }

    double contrast() const { return target_ == 0 ? 0.0 : std::clamp(std::pow(10.0, level_), minimum_, maximum_); }
    double lowerBound() const { return minimum_; }
    double upperBound() const { return maximum_; }
    double stepFactor() const { return std::pow(10.0, step_); }
    double minimumContrastStep() const { return minContrastStep_; }
    double lastContrastChange() const { return lastContrastChange_; }
    double lastAppliedFactor() const { return lastAppliedFactor_; }
    bool lastStepLimited() const { return lastStepLimited_; }
    int validTrials() const { return valid_; }
    int attempts() const { return attempts_; }
    int reversals() const { return reversals_; }
    int adjustments() const { return adjustments_; }
    int levelTrials() const { return levelTrials_; }
    int levelHits() const { return levelHits_; }
    int direction() const { return lastDirection_; }
    int consecutiveAdjustments() const { return consecutive_; }
    int estimateSamples() const { return samples_; }
    int boundaryHits() const { return boundaryHits_; }
    bool finished() const { return valid_ >= target_ || attempts_ >= maxAttempts_; }
    bool completed() const { return target_ > 0 && valid_ >= target_; }

    // Basic screening of the final window, not a precision/convergence guarantee.
    bool ready() const
    {
        return completed() && reversals_ >= 2 && samples_ == minEstimateSamples &&
               std::count(boundarySamples_.begin(), boundarySamples_.end(), true) < 0.2 * samples_;
    }

    // Geometric mean of the last <=20 valid PRESENTED levels; -1 means no data.
    // A zero-level sample is stored as -infinity and gives a zero mean.
    double threshold() const
    {
        double sum = 0;
        for (int i = 0; i < samples_; ++i) sum += logSamples_[i];
        return samples_ > 0 ? std::pow(10.0, sum / samples_) : -1.0;
    }

    // Arithmetic mean of presented turning points, before the reversing step.
    int reversalSamples(int window) const
    {
        if (window <= 0) throw std::invalid_argument("Reversal window must be positive");
        return std::min(window, static_cast<int>(reversalContrasts_.size()));
    }
    double reversalMean(int window) const
    {
        const int count = reversalSamples(window);
        if (!count) return -1.0;
        double sum = 0;
        for (int i = static_cast<int>(reversalContrasts_.size()) - count;
             i < static_cast<int>(reversalContrasts_.size()); ++i)
            sum += reversalContrasts_[i];
        return sum / count;
    }

    // True means a Wald decision was made (including a clipped adjustment).
    // Omissions consume attempts only; valid holds still enter the estimate.
    bool observe(bool valid, bool correct)
    {
        if (finished()) return false;
        lastContrastChange_ = 0;
        lastAppliedFactor_ = 1;
        lastStepLimited_ = false;
        ++attempts_;
        if (!valid) return false;
        // Circular estimate window: omissions do not enter it; valid holds do.
        const int sample = valid_ % minEstimateSamples;
        logSamples_[sample] = level_; // Presented level, before this response.
        boundarySamples_[sample] = level_ <= std::log10(minimum_) || level_ >= std::log10(maximum_);
        samples_ = std::min(samples_ + 1, minEstimateSamples);
        ++valid_;
        ++levelTrials_;
        if (correct) ++levelHits_;
        // Wald evidence H - 0.75*N: >=1 lowers contrast; <=-1 raises it.
        const double evidence = levelHits_ - targetAccuracy * levelTrials_;
        // dir = -1 lowers contrast; +1 raises contrast; 0 holds this level.
        const int dir = evidence >= waldConstant ? -1 : (evidence <= -waldConstant ? 1 : 0);
        if (!dir) return false;

        levelTrials_ = levelHits_ = 0;
        ++adjustments_;
        const double current = contrast();
        if (dir < 0 ? level_ <= std::log10(minimum_) : level_ >= std::log10(maximum_))
        {
            // Outward decisions at a bound are not successful movements.
            // Do not grow/halve the step, accumulate acceleration history, or
            // invent reversals while the presented level is unable to change.
            ++boundaryHits_;
            boundarySamples_[sample] = true;
            lastStepLimited_ = true;
            return true;
        }
        bool doubled = false;
        if (lastDirection_ != 0 && dir != lastDirection_)
        {
            ++reversals_;
            reversalContrasts_.push_back(contrast());
            suppressThirdDoubling_ = lastDoubled_;
            step_ *= 0.5; // Half a log step = square root of its multiplicative factor.
            consecutive_ = 1;
        }
        else
        {
            ++consecutive_;
            // Double on the third move unless the pre-reversal move doubled;
            // from the fourth move onward, double up to the configured cap.
            if ((consecutive_ == 3 && !suppressThirdDoubling_) || consecutive_ >= 4)
            {
                // Cap the multiplicative jump, including sustained floor/ceiling runs.
                const double nextStep = std::min(2 * step_, maxStep_);
                doubled = nextStep > step_;
                step_ = nextStep;
            }
        }
        lastDirection_ = dir;
        lastDoubled_ = doubled;
        // Zero has no multiplicative successor. At this endpoint only, an
        // upward decision uses the configured absolute minimum contrast step.
        const double nominal = current == 0 ? minContrastStep_
                                           : current * std::pow(10.0, dir * step_);
        // Floor the absolute contrast change, rather than using a fixed minimum
        // factor (whose displayed effect would shrink with contrast).
        const double requested = dir < 0 ? std::min(nominal, current - minContrastStep_)
                                         : std::max(nominal, current + minContrastStep_);
        const double cap = std::pow(10.0, maxStep_);
        const bool zeroEndpoint = minimum_ == 0 && (current == 0 ||
            (dir < 0 && current <= minContrastStep_ + 1e-12));
        const double proposed = zeroEndpoint ? (dir < 0 ? 0.0 : minContrastStep_)
            : std::clamp(requested, current / cap, current * cap);
        if (!zeroEndpoint)
            step_ = std::min(maxStep_, std::abs(std::log10(proposed / current)));
        double next = std::clamp(proposed, minimum_, maximum_);
        lastStepLimited_ = next != requested;
        // Configured endpoints take precedence over the presentation step floor:
        // even a tiny residual movement must land on the requested bound.
        // A configured positive start below one minimum step must also be able
        // to recover upward. Keep its factor cap, flag the small movement,
        // and resume the normal absolute floor after leaving this region.
        const bool subStepRecovery = minimum_ == 0 && dir > 0 && current < minContrastStep_;
        const bool atBound = next == minimum_ || next == maximum_;
        if (std::abs(next - current) + 1e-12 < minContrastStep_ && !atBound && !zeroEndpoint && !subStepRecovery)
        {
            next = current;
            lastStepLimited_ = true;
        }
        if (lastStepLimited_)
        {
            ++boundaryHits_;
            boundarySamples_[sample] = true;
        }
        lastContrastChange_ = next - current;
        // A zero-endpoint move has no finite multiplicative factor.
        lastAppliedFactor_ = next == current ? 1.0 : ((next == 0 || current == 0)
            ? std::numeric_limits<double>::infinity() : std::max(next / current, current / next));
        level_ = std::log10(next);
        return true;
    }

private:
    // Contrast fractions and absolute contrast-step limits, independent of noise.
    double minimum_ = minimumContrast();
    double maximum_ = maximumContrast();
    double minContrastStep_ = 0;
    double maxStep_ = 0; // log10(maximum multiplicative factor).
    double lastContrastChange_ = 0;
    double lastAppliedFactor_ = 1;
    bool lastStepLimited_ = false;
    std::vector<double> reversalContrasts_;
    // Inert until reset() receives validated launch settings.
    double step_ = 0; // Positive log10 factor; movement direction is stored separately.
    double level_ = -std::numeric_limits<double>::infinity(); // log10(contrast); -infinity represents zero.
    std::array<double, minEstimateSamples> logSamples_{};
    std::array<bool, minEstimateSamples> boundarySamples_{};
    int target_ = 0; // Valid eligible responses required; zero makes this object inert.
    int maxAttempts_ = 0;
    int attempts_ = 0; // Eligible presentations, including missing tilt responses.
    int valid_ = 0; // Eligible presentations with a 0/1 tilt response.
    int samples_ = 0;
    int reversals_ = 0;
    int adjustments_ = 0; // Wald decisions, including decisions unable to move at a bound.
    int levelTrials_ = 0; // N: valid observations since the last Wald decision.
    int levelHits_ = 0; // H: correct observations within the same evidence block.
    int lastDirection_ = 0;
    int consecutive_ = 0; // Same-direction decisions reaching step selection (includes final limited holds).
    int boundaryHits_ = 0; // Limited decisions; used in the final-window quality screen.
    bool lastDoubled_ = false;
    bool suppressThirdDoubling_ = false; // Carry the PEST exception across a reversal.
};

} // namespace user_tasks::postsaccade_iso
