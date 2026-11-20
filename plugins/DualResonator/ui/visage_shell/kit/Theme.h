#pragma once
// MASTER SPARK v3 design tokens (docs/ui-redesign/mockups/master-spark-ui-v3.html, SKINS).
// Index 0 = graphite, 1 = porcelain, the same clamp and names as EditorPreferences::skin.
#include <cstdint>

namespace ms::ui::kit
{
struct Theme
{
    std::uint32_t bg, surface, surface2, line, ink, ink2, ink3;
    std::uint32_t screen, screen2, screenLine, screenText, screenDim;
    std::uint32_t reso, modal, master, coral, yellow;
    std::uint32_t cap, capEdge, track, ind, shadow, header;
};

using Token = std::uint32_t Theme::*;   // a colour chosen by role, resolved per skin

inline constexpr Theme kGraphite {
    0xff111314, 0xff1b1e20, 0xff22262a, 0xff30363a, 0xffeceeed, 0xff9aa3a6, 0xff5c6569,
    0xff0a0c0e, 0xff111418, 0xff1c2126, 0xffe9efec, 0xff5f6a6e,
    0xff4fc2b0, 0xffa68be0, 0xfff0a24a, 0xffff6a50, 0xfff2cf55,
    0xff3a4145, 0xff14181a, 0xff30363a, 0xfff2f4f4, 0x99000000, 0xff16191b };

inline constexpr Theme kPorcelain {
    0xffd6d5d0, 0xffecebe7, 0xffe1e0db, 0xffc3c2bc, 0xff1c1d1d, 0xff5e6261, 0xff9b9e9b,
    0xff15181b, 0xff1c2024, 0xff262b30, 0xffe9efec, 0xff6f7a78,
    0xff2f9c8c, 0xff7a5fb0, 0xffd1842c, 0xffe2553f, 0xffe2b93b,
    0xfff8f7f3, 0xffb9b8b2, 0xffcfcec8, 0xff1c1d1d, 0x47282418, 0xfff3f2ee };

inline const Theme& themeFor(int skin) noexcept { return skin == 1 ? kPorcelain : kGraphite; }

inline std::uint32_t withAlpha(std::uint32_t argb, float alpha) noexcept
{
    const auto a = static_cast<std::uint32_t>(alpha * static_cast<float>(argb >> 24) + 0.5f);
    return (a << 24) | (argb & 0x00ffffffu);
}
}
