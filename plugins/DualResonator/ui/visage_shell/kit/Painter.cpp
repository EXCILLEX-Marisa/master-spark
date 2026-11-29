#include "Painter.h"

#include <algorithm>
#include <cmath>

namespace ms::ui::kit
{
namespace
{
constexpr float kPi = 3.14159265358979f;

visage::Path iconPath(const char* geometry)
{
    visage::Path path;
    path.loadSvgPath(geometry);
    return path;
}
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

float Painter::digitWidth(float size)
{
    const auto& font = ctx_.font(size, false);
    float width = 0;
    for (char32_t digit = U'0'; digit <= U'9'; ++digit)
        width = std::max(width, font.stringWidth(&digit, 1));
    return width / k_;
}

float Painter::numberWidth(const std::string& s, float size)
{
    const auto digits = std::count_if(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
    if (digits == 0) return textWidth(s, size, false);
    auto nonDigits = s;
    nonDigits.erase(std::remove_if(nonDigits.begin(), nonDigits.end(), [](char c) { return c >= '0' && c <= '9'; }), nonDigits.end());
    return static_cast<float>(digits) * digitWidth(size) + textWidth(nonDigits, size, false);
}

void Painter::number(const std::string& s, float x, float baseline, float size, std::uint32_t argb, Align align)
{
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    const auto first = std::find_if(s.begin(), s.end(), digit);
    if (first == s.end()) { text(s, x, baseline, size, argb, align); return; }
    const float slot = digitWidth(size);
    if (align != Align::Left)
        x -= numberWidth(s, size) * (align == Align::Centre ? 0.5f : 1.0f);
    for (auto it = s.begin(); it != s.end();)
    {
        if (digit(*it))
        {
            text(std::string(1, *it), x + slot * 0.5f, baseline, size, argb, Align::Centre);
            x += slot;
            ++it;
        }
        else
        {
            const auto next = std::find_if(it, s.end(), digit);
            const std::string part(it, next);
            text(part, x, baseline, size, argb);
            x += textWidth(part, size, false);
            it = next;
        }
    }
}

void Painter::glyph(Glyph glyph, float x, float y, std::uint32_t argb, float size)
{
    // Rev 04 icon geometry in a 24-unit grid. Only paths and primitives enter the native canvas.
    const float unit = size / 24.0f;
    const float top = y - size * 0.5f;
    const float stroke = 1.65f * unit;
    colour(argb);
    const auto drawPath = [&](const visage::Path& path, bool dashed = false)
    {
        const float scale = unit * k_;
        c_.stroke(path.scaled(scale), x * k_, top * k_, size * k_, size * k_, stroke * k_,
                  visage::Path::Join::Round, visage::Path::EndCap::Round,
                  dashed ? std::vector<float> { 2 * scale, 3 * scale } : std::vector<float> {});
    };
    const auto drawCircle = [&](float cx, float cy, float radius, bool filled = false)
    {
        if (filled) circle(x + cx * unit, top + cy * unit, radius * unit);
        else ring(x + cx * unit, top + cy * unit, radius * unit, stroke);
    };
    switch (glyph)
    {
        case Glyph::None: break;
        case Glyph::Blend:
        {
            drawCircle(9, 12, 6.5f);
            drawCircle(15, 12, 6.5f);
            break;
        }
        case Glyph::Body:
        {
            static const auto path1 = iconPath("M12 2 21 7v10l-9 5-9-5V7zM3 7l9 5 9-5M12 12v10");
            drawPath(path1);
            break;
        }
        case Glyph::Bypass:
        {
            drawCircle(12, 12, 9);
            static const auto path1 = iconPath("m6 18 12-12");
            drawPath(path1);
            break;
        }
        case Glyph::Excite:
        {
            static const auto path1 = iconPath("M2 12h5l3-9 4 18 3-9h5");
            drawPath(path1);
            break;
        }
        case Glyph::Feedback:
        {
            static const auto path1 = iconPath("M4 8a9 9 0 0 1 16 0M4 3v5h5M20 16a9 9 0 0 1-16 0m16 5v-5h-5");
            drawPath(path1);
            break;
        }
        case Glyph::Filter:
        {
            static const auto path1 = iconPath("M2 19h20M3 19V4M4 9h6q4 0 5 5t6 4");
            drawPath(path1);
            break;
        }
        case Glyph::Hammer:
        {
            static const auto path1 = iconPath("m4 7 5-5 6 6-5 5zM12 11l9 9");
            drawPath(path1);
            break;
        }
        case Glyph::Harmony:
        {
            drawCircle(12, 12, 9);
            static const auto path1 = iconPath("M12 3 20 16 4 16Z");
            drawPath(path1);
            drawCircle(12, 3, 1.5f, true);
            break;
        }
        case Glyph::Level:
        {
            static const auto path1 = iconPath("M3 19V13m4 6V8m4 11V4m4 15V9m4 10V12m3 7V15");
            drawPath(path1);
            break;
        }
        case Glyph::Limiter:
        {
            static const auto path1 = iconPath("M3 20h18M3 20V4M4 19l11-11h6M15 8V3");
            drawPath(path1);
            break;
        }
        case Glyph::Model:
        {
            static const auto path1 = iconPath("M2 20h20M4 20V4m4 16V9m4 11V12m4 8V14m4 6V16");
            drawPath(path1);
            break;
        }
        case Glyph::Modes:
        {
            static const auto path1 = iconPath("M2 20h20M4 20V4M9 20V10M14 20V7M19 20V15");
            drawPath(path1);
            break;
        }
        case Glyph::Pitch:
        {
            border(x + 3 * unit, top + 4 * unit, 18 * unit, 16 * unit, 0, stroke);
            static const auto path1 = iconPath("M7.5 4v16M12 4v16M16.5 4v16M7.5 4v9M16.5 4v9");
            drawPath(path1);
            break;
        }
        case Glyph::Position:
        {
            static const auto path1 = iconPath("M12 2v20M2 12h20");
            drawPath(path1, true);
            drawCircle(7, 7, 2.4f);
            static const auto path2 = iconPath("M17 14l4 6h-8z");
            drawPath(path2);
            break;
        }
        case Glyph::Signal:
        {
            static const auto path1 = iconPath("M2 12h4l2-5 4 10 3-7 2 2h5");
            drawPath(path1);
            break;
        }
        case Glyph::SourceAudio:
        {
            static const auto path1 = iconPath("M2 12h4l2-6 4 12 4-9 2 3h4");
            drawPath(path1);
            break;
        }
        case Glyph::SourceMidi:
        {
            static const auto path1 = iconPath("M4 5h16v14H4zM8 5v14M12 5v14M16 5v14M8 5v8M16 5v8");
            drawPath(path1);
            break;
        }
        case Glyph::SourceMix:
        {
            static const auto path1 = iconPath("M2 7h20M2 17h20M7 3v8M17 13v8");
            drawPath(path1);
            drawCircle(7, 7, 2);
            drawCircle(17, 17, 2);
            break;
        }
        case Glyph::Space:
        {
            static const auto path1 = iconPath("M2 18a10 10 0 0 1 20 0M6 18a6 6 0 0 1 12 0M12 18V8");
            drawPath(path1);
            drawCircle(12, 18, 1.4f);
            break;
        }
        case Glyph::Spark:
        {
            static const auto path1 = iconPath("M12 2v7M12 15v7M2 12h7M15 12h7M5 5l5 5m4 4 5 5m0-14-5 5m-4 4-5 5");
            drawPath(path1);
            drawCircle(12, 12, 1.2f);
            break;
        }
        case Glyph::Strings:
        {
            static const auto path1 = iconPath("M3 3v18m18-18v18M3 5h18M3 8h18M3 12h18M3 16h18M3 19h18");
            drawPath(path1);
            break;
        }
        case Glyph::Sustain:
        {
            static const auto path1 = iconPath("M2 19l5-12h10l5 12M7 7h10");
            drawPath(path1);
            break;
        }
        case Glyph::Target:
        {
            drawCircle(4, 12, 2);
            drawCircle(20, 5, 2);
            drawCircle(20, 19, 2);
            static const auto path1 = iconPath("M6 12h6l6-7M12 12l6 7");
            drawPath(path1);
            break;
        }
        case Glyph::Tone:
        {
            static const auto path1 = iconPath("M3 18V12M7.5 18V6M12 18V3M16.5 18V9M21 18V14");
            drawPath(path1);
            break;
        }
    }
}
}
