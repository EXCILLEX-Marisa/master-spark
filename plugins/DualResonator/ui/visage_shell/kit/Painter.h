#pragma once
// Drawing in design units. Every kit frame authors its geometry in the 1080×720 design space
// (local to the frame) and Painter scales it by KitContext::k to Visage logical pixels.
#include "Fonts.h"
#include "Theme.h"

#include <visage/graphics.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace ms::ui::kit
{

class KitContext
{
public:
    explicit KitContext(FontSet fonts) : fonts_(fonts) {}
    int skin = 0;
    float k = 1.0f;   // design px -> Visage logical px
    std::function<void(const std::string& title, const std::string& help)> onHover;
    const Theme& theme() const noexcept { return themeFor(skin); }
    const visage::Font& font(float designSize, bool bold);
    void hover(const std::string& title, const std::string& help) const { if (onHover) onHover(title, help); }
private:
    FontSet fonts_;
    std::map<int, visage::Font> cache_;
    float cacheScale_ = 0.0f;
};

enum class Align { Left, Centre, Right };
enum class Glyph { None, Wave, Bars, Morph, Spark, Field, Key, Body, Dot };

class Painter
{
public:
    Painter(visage::Canvas& canvas, KitContext& ctx) : c_(canvas), ctx_(ctx), k_(ctx.k) {}
    const Theme& theme() const noexcept { return ctx_.theme(); }
    float k() const noexcept { return k_; }
    visage::Canvas& canvas() noexcept { return c_; }

    void colour(std::uint32_t argb) { c_.setColor(argb); }
    void fill(float x, float y, float w, float h) { c_.fill(x * k_, y * k_, w * k_, h * k_); }
    void rounded(float x, float y, float w, float h, float r) { c_.roundedRectangle(x * k_, y * k_, w * k_, h * k_, r * k_); }
    void border(float x, float y, float w, float h, float r, float t = 1.0f)
    {
        c_.roundedRectangleBorder(x * k_, y * k_, w * k_, h * k_, r * k_, t * k_);
    }
    void topRounded(float x, float y, float w, float h, float r) { c_.topRoundedRectangle(x * k_, y * k_, w * k_, h * k_, r * k_); }
    void circle(float cx, float cy, float r) { c_.circle((cx - r) * k_, (cy - r) * k_, 2.0f * r * k_); }
    void ring(float cx, float cy, float r, float t) { c_.ring((cx - r) * k_, (cy - r) * k_, 2.0f * r * k_, t * k_); }
    void segment(float x0, float y0, float x1, float y1, float t, bool round = true)
    {
        c_.segment(x0 * k_, y0 * k_, x1 * k_, y1 * k_, t * k_, round);
    }
    // Angles in degrees clockwise from 12 o'clock; polyline through visage::Path.
    void arc(float cx, float cy, float r, float fromDeg, float toDeg, float t);
    // Design-space polyline; glow draws two soft wider passes underneath.
    void polyline(const std::vector<float>& xy, float t, std::uint32_t argb, bool glow = false);
    void text(const std::string& s, float x, float baseline, float size, std::uint32_t argb, Align = Align::Left, bool bold = false);
    float textWidth(const std::string& s, float size, bool bold);

    // v3 textures and print details (MI palette/texture language).
    void dotGrid(float x, float y, float w, float h, float spacing = 8.0f, float r = 0.75f, float alpha = 0.13f);
    void hatch(float x, float y, float w, float h, float spacing = 5.0f, float alpha = 0.16f);
    void screenGrid(float x, float y, float w, float h);
    void registration(float x, float y);
    void glyph(Glyph, float x, float y, std::uint32_t argb);
    void shadowCircle(float cx, float cy, float r);

private:
    visage::Canvas& c_;
    KitContext& ctx_;
    float k_;
};
}
