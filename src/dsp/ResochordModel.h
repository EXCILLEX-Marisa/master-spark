#pragma once

#include <array>

namespace ms::resochord
{
inline constexpr std::array modelNames { "Harmonic", "Negative", "Dispersion", "Prepared", "Coupled" };
inline constexpr float lastModel = static_cast<float>(modelNames.size() - 1);
inline constexpr float useLegacyModel = -1.0f;

inline float resolveModel(float position, float oldMorph, bool oldClassic, bool oldCoupled) noexcept
{
    if (position >= 0.0f) return position;
    if (oldCoupled) return 4.0f;
    return oldClassic ? 3.0f : oldMorph;
}
}
