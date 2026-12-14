#pragma once

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace user_tasks::postsaccade_iso {

// Convert a nominal contrast fraction to an integer full span in RGB codes.
// Diagnostic rounded RGB equivalents only. Rendering uses continuous contrast.
struct GaborRgbContrast
{
    static constexpr int baseline = 128;
    int range;
    int minimum;
    int maximum;
    // Span as a fraction of the full 255-code display range.
    float rangeFraction() const { return (maximum - minimum) / 255.0f; }
    // Historical RGB-code ratio for this diagnostic equivalent only.
    float michelsonFraction() const { return float(maximum - minimum) / (maximum + minimum); }
};

inline GaborRgbContrast gaborRgbContrast(double contrast)
{
    if (!std::isfinite(contrast) || contrast < 0.0 || contrast > 1.0)
        throw std::invalid_argument("Gabor contrast must be a finite fraction from 0 to 1");
    const int range = static_cast<int>(std::round(contrast * 255.0));
    // Give the upper side the extra code for odd spans. At full span 255,
    // cap the upper excursion at 127 and give the lower side 128 to stay in
    // 0..255 while preserving baseline 128 and the exact requested span.
    const int upperWidth = std::min(127, (range + 1) / 2);
    return {range, GaborRgbContrast::baseline - (range - upperWidth),
            GaborRgbContrast::baseline + upperWidth};
}

} // namespace user_tasks::postsaccade_iso
