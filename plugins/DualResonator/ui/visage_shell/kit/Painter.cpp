#include "Painter.h"

#include <algorithm>
#include <cmath>

namespace ms::ui::kit
{
namespace
{
constexpr float kPi = 3.14159265358979f;
}

const visage::Font& KitContext::font(float designSize, bool bold)
{
    if (cacheScale_ != k) { cache_.clear(); cacheScale_ = k; }
    const int key = static_cast<int>(std::lround(designSize * 10.0f)) * 2 + (bold ? 1 : 0);
    auto found = cache_.find(key);
    if (found == cache_.end())
    {
        const auto& bytes = bold && fonts_.semibold.data != nullptr ? fonts_.semibold : fonts_.medium;
        found = cache_.emplace(key, visage::Font(designSize * k, bytes.data, bytes.size)).first;
    }
    return found->second;
}

void Painter::arc(float cx, float cy, float r, float fromDeg, float toDeg, float t)
{
    if (toDeg < fromDeg) std::swap(fromDeg, toDeg);
    if (toDeg - fromDeg < 0.25f) return;
    const int steps = std::max(4, static_cast<int>((toDeg - fromDeg) / 4.0f));
    visage::Path path;
    for (int i = 0; i <= steps; ++i)
    {
        const float a = (fromDeg + (toDeg - fromDeg) * static_cast<float>(i) / static_cast<float>(steps)) * kPi / 180.0f;
        const float px = (cx + r * std::sin(a)) * k_, py = (cy - r * std::cos(a)) * k_;
        if (i == 0) path.moveTo(px, py); else path.lineTo(px, py);
    }
    const float extent = (cx + r + t) * k_ * 2.0f + (cy + r + t) * k_ * 2.0f;
    c_.stroke(path, 0.0f, 0.0f, extent, extent, t * k_);
}

void Painter::polyline(const std::vector<float>& xy, float t, std::uint32_t argb, bool glow)
{
    if (xy.size() < 4) return;
    visage::Path path;
    float maxX = 0, maxY = 0;
    for (size_t i = 0; i + 1 < xy.size(); i += 2)
    {
        const float px = xy[i] * k_, py = xy[i + 1] * k_;
        maxX = std::max(maxX, px);
        maxY = std::max(maxY, py);
        if (i == 0) path.moveTo(px, py); else path.lineTo(px, py);
    }
    const float w = maxX + 8.0f * t * k_, h = maxY + 8.0f * t * k_;
    if (glow)
    {
        // Screen glow: two wide translucent passes under the line (no post effect needed).
        c_.setColor(withAlpha(argb, 0.14f));
        c_.stroke(path, 0.0f, 0.0f, w, h, t * 5.0f * k_);
        c_.setColor(withAlpha(argb, 0.28f));
        c_.stroke(path, 0.0f, 0.0f, w, h, t * 2.6f * k_);
    }
    c_.setColor(argb);
    c_.stroke(path, 0.0f, 0.0f, w, h, t * k_);
}

void Painter::text(const std::string& s, float x, float baseline, float size, std::uint32_t argb, Align align, bool bold)
{
    if (s.empty()) return;
    // SVG-style baseline placement (validated against the P0 snapshots): a one-line box whose
    // vertical centre sits ~0.35em above the baseline; Visage centres text vertically in it.
    constexpr float kSpan = 720.0f;
    const float top = baseline - size * 1.05f, h = size * 1.4f;
    float left = x;
    auto just = visage::Font::kLeft;
    if (align == Align::Centre) { left = x - kSpan * 0.5f; just = visage::Font::kCenter; }
    if (align == Align::Right) { left = x - kSpan; just = visage::Font::kRight; }
    c_.setColor(argb);
    c_.text(visage::String(s), ctx_.font(size, bold), just, left * k_, top * k_, kSpan * k_, h * k_);
}

float Painter::textWidth(const std::string& s, float size, bool bold)
{
    const visage::String string(s);
    return ctx_.font(size, bold).stringWidth(string.toUtf32()) / std::max(0.0001f, k_);
}

void Painter::dotGrid(float x, float y, float w, float h, float spacing, float r, float alpha)
{
    colour(withAlpha(theme().ink, alpha));
    for (float yy = y + 1.5f; yy < y + h; yy += spacing)
        for (float xx = x + 1.5f; xx < x + w; xx += spacing)
            circle(xx, yy, r);
}

void Painter::hatch(float x, float y, float w, float h, float spacing, float alpha)
{
    // 45° lines x - y = c clipped to the rectangle.
    colour(withAlpha(theme().ink, alpha));
    for (float c = -h; c < w; c += spacing)
    {
        const float t0 = std::max(0.0f, -c), t1 = std::min(h, w - c);
        if (t1 <= t0) continue;
        segment(x + c + t0, y + t0, x + c + t1, y + t1, 1.0f, false);
    }
}

void Painter::screenGrid(float x, float y, float w, float h)
{
    colour(theme().screenLine);
    for (float xx = x + 24.0f; xx < x + w; xx += 24.0f) fill(xx, y + 1, 1.0f, h - 2);
    for (float yy = y + 24.0f; yy < y + h; yy += 24.0f) fill(x + 1, yy, w - 2, 1.0f);
    colour(0x0dffffff);
    for (float yy = y + 1.0f; yy < y + h; yy += 6.0f)
        for (float xx = x + 1.0f; xx < x + w; xx += 6.0f)
            circle(xx, yy, 0.6f);
}

void Painter::registration(float x, float y)
{
    colour(withAlpha(theme().ink, 0.45f));
    segment(x - 4, y, x + 4, y, 0.8f);
    segment(x, y - 4, x, y + 4, 0.8f);
}

void Painter::shadowCircle(float cx, float cy, float r)
{
    colour(theme().shadow);
    circle(cx, cy + 1.5f, r + 0.6f);
}

void Painter::glyph(Glyph g, float x, float y, std::uint32_t argb)
{
    colour(argb);
    switch (g)
    {
        case Glyph::Wave:
        {
            std::vector<float> pts;
            for (int i = 0; i <= 18; ++i) { const float u = static_cast<float>(i); pts.push_back(x + u); pts.push_back(y - 3.0f * std::sin(u / 6.0f * kPi)); }
            polyline(pts, 1.3f, argb);
            break;
        }
        case Glyph::Bars:
        {
            const float hs[] { 6, 10, 4, 8 };
            for (int i = 0; i < 4; ++i) segment(x + static_cast<float>(i) * 4.5f, y + 4, x + static_cast<float>(i) * 4.5f, y + 4 - hs[i], 1.6f);
            break;
        }
        case Glyph::Morph: polyline({ x, y + 3, x + 6, y - 5, x + 12, y + 3, x + 18, y - 5 }, 1.3f, argb); break;
        case Glyph::Spark:
            for (int i = 0; i < 4; ++i)
            {
                const float a = static_cast<float>(i) * kPi / 4.0f;
                segment(x + 8 + 2 * std::sin(a), y - 2 * std::cos(a), x + 8 + 6 * std::sin(a), y - 6 * std::cos(a), 1.2f);
                segment(x + 8 - 2 * std::sin(a), y + 2 * std::cos(a), x + 8 - 6 * std::sin(a), y + 6 * std::cos(a), 1.2f);
            }
            break;
        case Glyph::Field: ring(x + 8, y, 6, 1.2f); circle(x + 8, y, 1.6f); break;
        case Glyph::Key: for (int i = 0; i < 4; ++i) border(x + static_cast<float>(i) * 5.0f, y - 6, 4, 11, 1, 1.0f); break;
        case Glyph::Body: border(x, y - 5, 16, 10, 1, 1.2f); segment(x + 3, y - 5, x + 3, y + 5, 0.8f); segment(x + 8, y - 5, x + 8, y + 5, 0.8f); break;
        case Glyph::Dot: circle(x + 5, y, 3.5f); break;
        case Glyph::None: break;
    }
}
}
