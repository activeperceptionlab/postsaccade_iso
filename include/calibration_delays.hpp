#pragma once

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <vector>

namespace user_tasks::postsaccade_iso {

inline constexpr int stimulusIntervalMs = 500;
inline int maximumOnsetDelay(unsigned orientationDurationMs, unsigned initialWaitMs)
{
    // Validate before subtraction/addition so unsigned input cannot overflow.
    if (initialWaitMs >= stimulusIntervalMs || orientationDurationMs == 0 ||
        orientationDurationMs > stimulusIntervalMs - initialWaitMs)
        throw std::invalid_argument("Require positive orientation duration and waitDuration + orientationDuration <= 500 ms");
    return stimulusIntervalMs - static_cast<int>(initialWaitMs) - static_cast<int>(orientationDurationMs);
}

// Match MATLAB's rounded thirds. Each upper endpoint is inclusive.
inline int delayBinUpper(int maximumDelayMs, int bin)
{
    return (maximumDelayMs * (bin + 1) + 1) / 3;
}

inline bool pestDelayEligible(int delayMs, int maximumDelayMs)
{
    return delayMs > delayBinUpper(maximumDelayMs, 0) && delayMs <= delayBinUpper(maximumDelayMs, 1);
}

// Apply the same rounded quota to valid-response and eligible-attempt budgets.
inline int pestDelayCount(int trials, double fraction)
{
    if (trials < 0 || !std::isfinite(fraction) || fraction < 0 || fraction > 1)
        throw std::invalid_argument("pestDelayFraction must be finite and between 0 and 1");
    return static_cast<int>(std::lround(trials * fraction));
}

// Quotas, rather than independent coin flips, give exactly round(N*f) middle
// delays in each location's planned trials. Extra attempts have a separate quota.
inline std::vector<int> calibrationDelays(int trials, int maxAttempts,
                                          double fraction, std::mt19937& generator, int maximumDelayMs)
{
    if (trials <= 0 || maxAttempts < trials)
        throw std::invalid_argument("Calibration attempt limit must be at least its positive trial budget");
    const int middle = pestDelayCount(trials, fraction);
    const int totalMiddle = pestDelayCount(maxAttempts, fraction);
    if (maximumDelayMs < 0 || maximumDelayMs > stimulusIntervalMs)
        throw std::invalid_argument("Invalid maximum onset delay");
    const int insideMin = delayBinUpper(maximumDelayMs, 0) + 1;
    const int insideMax = delayBinUpper(maximumDelayMs, 1);
    const int insideCount = std::max(0, insideMax - insideMin + 1);
    if (totalMiddle > 0 && insideCount == 0)
        throw std::invalid_argument("Orientation duration leaves no delays in the middle PEST bin");
    std::uniform_int_distribution<int> inside(insideMin, std::max(insideMin, insideMax));
    std::uniform_int_distribution<int> outside(0, maximumDelayMs - insideCount);
    std::vector<int> delays;
    auto append = [&](int count, int eligible) {
        const auto start = delays.size();
        for (int i = 0; i < count; ++i) {
            const int draw = i < eligible ? inside(generator) : outside(generator);
            // Skip the eligible window; sample every remaining integer equally.
            delays.push_back(i < eligible || draw < insideMin ? draw : draw + insideCount);
        }
        std::shuffle(delays.begin() + start, delays.end(), generator);
    };
    append(trials, middle);
    // Extension attempts preserve the planned segment's quota and order.
    append(maxAttempts - trials, totalMiddle - middle);
    return delays;
}

} // namespace user_tasks::postsaccade_iso
