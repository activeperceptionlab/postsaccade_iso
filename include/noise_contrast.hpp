#pragma once

#include "gabor_contrast.hpp"

namespace user_tasks::postsaccade_iso {

// Existing assets store (N+1)/2 in [0,1]. Apply contrast about normalized 0.5.
// Texture storage rounds to the nearest 8-bit RGB code, at most 0.5/255 error.
inline int noiseRgbCode(float source, double contrast)
{
    if (!std::isfinite(source) || source < 0.0f || source > 1.0f ||
        !std::isfinite(contrast) || contrast < 0.0 || contrast > 1.0)
        throw std::invalid_argument("Noise intensity and contrast must be finite fractions from 0 to 1");
    return static_cast<int>(std::round(255.0 * (0.5 + contrast * (source - 0.5))));
}

} // namespace user_tasks::postsaccade_iso
