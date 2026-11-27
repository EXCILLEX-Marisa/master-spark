#pragma once
// Carbon and Limestone share the semantic palette in Rev 03.
#include <cstdint>

namespace ms::ui::kit
{
struct Theme
{
    std::uint32_t bg, surface, surface2, line, ink, ink2, ink3;
    std::uint32_t screen, screen2, screenLine, screenText, screenDim;
    std::uint32_t reso, modal, master, coral;
    std::uint32_t track;
};

using Token = std::uint32_t Theme::*;   // a colour chosen by role, resolved per skin

inline constexpr Theme kCarbon {
    0xff232321, 0xff292926, 0xff272724, 0xff41413d, 0xffe8e5dd, 0xffb8b5ac, 0xff96938a,
    0xff232321, 0xff272724, 0xff41413d, 0xffe8e5dd, 0xffb8b5ac,
    0xff78b9a4, 0xff9bace9, 0xffd3b676, 0xfff16b43,
    0xff62625b };

inline constexpr Theme kLimestone {
    0xffe9e6dd, 0xffe3e0d7, 0xffe5e2d9, 0xffc5c5ba, 0xff252622, 0xff5c5e55, 0xff696a62,
    0xffe9e6dd, 0xffe5e2d9, 0xffc5c5ba, 0xff252622, 0xff5c5e55,
    0xff267c6a, 0xff455bb0, 0xff91671a, 0xffd84b25,
    0xff96968c };

inline const Theme& themeFor(int skin) noexcept { return skin == 1 ? kLimestone : kCarbon; }

inline std::uint32_t withAlpha(std::uint32_t argb, float alpha) noexcept
{
    const auto a = static_cast<std::uint32_t>(alpha * static_cast<float>(argb >> 24) + 0.5f);
    return (a << 24) | (argb & 0x00ffffffu);
}
}
