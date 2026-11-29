#pragma once
// Semantic palette shared by Carbon and Limestone.
#include <cstdint>

namespace ms::ui::kit
{
struct Theme
{
    std::uint32_t bg, surface, surface2, line, ink, ink2, ink3;
    std::uint32_t screen, screen2, screenLine, screenText, screenDim;
    std::uint32_t reso, modal, master, coral;
    std::uint32_t track, warning;
};

using Token = std::uint32_t Theme::*;   // a colour chosen by role, resolved per skin

inline constexpr Theme kCarbon {
    0xff1a1c1d, 0xff202324, 0xff25292a, 0xff373d3e, 0xffecefea, 0xffaab2b1, 0xff7f8887,
    0xff1a1c1d, 0xff25292a, 0xff373d3e, 0xffecefea, 0xffaab2b1,
    0xff78b9a4, 0xff9bace9, 0xffc9a86d, 0xfff16b43,
    0xff596263, 0xffff746a };

inline constexpr Theme kLimestone {
    0xfff0eee6, 0xffe9e6dc, 0xffdfdcd1, 0xffbcbab0, 0xff222723, 0xff484f48, 0xff62655a,
    0xfff0eee6, 0xffdfdcd1, 0xffbcbab0, 0xff222723, 0xff484f48,
    0xff1f6d5c, 0xff414e9c, 0xff805820, 0xffad432a,
    0xff7c7d72, 0xffa12d26 };

inline constexpr const Theme& themeFor(int skin) noexcept { return skin == 1 ? kLimestone : kCarbon; }

inline std::uint32_t withAlpha(std::uint32_t argb, float alpha) noexcept
{
    const auto a = static_cast<std::uint32_t>(alpha * static_cast<float>(argb >> 24) + 0.5f);
    return (a << 24) | (argb & 0x00ffffffu);
}
}
