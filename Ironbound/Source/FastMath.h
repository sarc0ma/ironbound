#pragma once
#include <algorithm>

// Fast tanh: rational (Pade 7/6) approximation. Max absolute error is ~1e-4 for |x| < 3 and it
// saturates smoothly to +-1. Roughly 4-8x cheaper than std::tanh and it keeps the audio thread
// free of libm calls. Used by every distortion stage, which run at the oversampled rate.
inline float fastTanh (float x) noexcept
{
    x = std::clamp (x, -4.97f, 4.97f);
    const float x2  = x * x;
    const float num = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
    const float den = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    return num / den;
}
