#include "Widgets.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace ms::ui::kit
{
namespace
{
float clamp01(float v) noexcept { return std::clamp(v, 0.0f, 1.0f); }

void restoreMenu(visage::Frame* source, Binding& binding)
{
    visage::PopupMenu menu;
    menu.addOption(1, "Restore default");
    menu.onSelection() = [&binding](int id) { if (id == 1) binding.reset(); };
    menu.show(source);
}
}

// ---- Knob --------------------------------------------------------------------------------------
Knob::Knob(KitContext& ctx, float centreX, float centreY, KnobSpec spec, Binding& binding)
    : KitFrame(ctx, {}), spec_(spec), binding_(binding)
{
    const float rr = spec.diameter * 0.5f;
    const float w = spec.frameWidth > 0.0f ? spec.frameWidth : std::max(spec.diameter + 28.0f, 76.0f);
    const float top = kBubbleSpace + 4.0f;
    rect_ = { centreX - w * 0.5f, centreY - rr - top, w, top + spec.diameter + 34.0f };
}

DesignRect Knob::valueBox() const { return { cx() - 34.0f, cy() + r() + 17.0f, 68.0f, 14.0f }; }

void Knob::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const bool enabled = binding_.enabled();
    const float alpha = enabled ? 1.0f : 0.4f;
    const float rr = r(), x = cx(), y = cy();
    const float tw = spec_.trackWidth > 0.0f ? spec_.trackWidth : (spec_.diameter >= 60.0f ? 4.0f : 3.0f);
    const float v = clamp01(binding_.normalised()), a = -135.0f + 270.0f * v;
    const auto accent = t.*(spec_.accent);
    if (enabled && (hover_ || dragging_))
    {
        p.colour(withAlpha(accent, dragging_ ? 0.16f : 0.08f));
        p.circle(x, y, rr + 11.0f);
    }
    p.colour(withAlpha(t.track, alpha));
    p.arc(x, y, rr, -135.0f, 135.0f, tw);
    const float from = spec_.bipolar ? 0.0f : -135.0f;
    std::uint32_t handle = accent;
    if (spec_.gradientTo != nullptr)
    {
        // Gradient arc across the full travel: segment colours interpolate accent -> gradientTo.
        const auto to = t.*(spec_.gradientTo);
        const auto mix = [](std::uint32_t c0, std::uint32_t c1, float u)
        {
            std::uint32_t out = 0;
            for (int shift = 0; shift <= 24; shift += 8)
            {
                const float a0 = static_cast<float>((c0 >> shift) & 0xff), a1 = static_cast<float>((c1 >> shift) & 0xff);
                out |= static_cast<std::uint32_t>(a0 + (a1 - a0) * u + 0.5f) << shift;
            }
            return out;
        };
        constexpr int kPieces = 27;
        for (int i = 0; i < kPieces; ++i)
        {
            const float d0 = -135.0f + 270.0f * static_cast<float>(i) / kPieces, d1 = -135.0f + 270.0f * static_cast<float>(i + 1) / kPieces;
            if (d0 >= a) break;
            p.colour(withAlpha(mix(accent, to, (d0 + 135.0f) / 270.0f), alpha));
            p.arc(x, y, rr, d0, std::min(d1 + 0.6f, a), tw);
        }
        handle = mix(accent, to, v);
    }
    else
    {
        p.colour(withAlpha(accent, alpha));
        p.arc(x, y, rr, std::min(a, from), std::max(a, from), tw);
    }
    const float rad = a * 3.14159265f / 180.0f;
    p.colour(withAlpha(handle, alpha));
    p.circle(x + rr * std::sin(rad), y - rr * std::cos(rad), tw * 0.9f);
    // Flat cap with a soft shadow, edge ring, pointer and MI-style group dot.
    const float cr = rr * 0.72f;
    p.colour(withAlpha(t.shadow, alpha));
    p.circle(x, y + 1.5f, cr + 0.6f);
    p.colour(withAlpha(t.cap, alpha));
    p.circle(x, y, cr);
    p.colour(withAlpha(t.capEdge, alpha));
    p.ring(x, y, cr, 0.8f);
    p.colour(withAlpha(t.ind, alpha));
    p.segment(x + rr * 0.3f * std::sin(rad), y - rr * 0.3f * std::cos(rad), x + rr * 0.66f * std::sin(rad),
              y - rr * 0.66f * std::cos(rad), spec_.diameter >= 60.0f ? 2.6f : 2.0f);
    if (spec_.dot != nullptr)
    {
        p.colour(withAlpha(t.*(spec_.dot), alpha));
        p.circle(x, y, spec_.diameter >= 60.0f ? 4.0f : 2.6f);
    }
    p.text(binding_.label(), x, y + rr + 15.0f, spec_.bigLabel ? 11.0f : 9.5f, withAlpha(t.ink, alpha), Align::Centre, true);
    if (binding_.inputError())
    {
        const auto box = valueBox();
        p.colour(t.screen);
        p.rounded(box.x - 6, box.y, box.w + 12, 18, 3);
        p.colour(t.coral);
        p.border(box.x - 6, box.y, box.w + 12, 18, 3, 1.0f);
        p.text("invalid · esc", x, box.y + 13.0f, 9.0f, t.coral, Align::Centre);
    }
    else if (spec_.showValue)
        p.text(binding_.valueText(), x, y + rr + 27.0f, 9.5f, withAlpha(t.ink2, alpha), Align::Centre);
    if (dragging_)
    {
        const auto text = binding_.valueText();
        const float bw = std::max(44.0f, p.textWidth(text, 9.5f, false) + 18.0f);
        p.colour(t.screen);
        p.rounded(x - bw * 0.5f, 2.0f, bw, 18.0f, 9.0f);
        p.text(text, x, 15.0f, 9.5f, t.screenText, Align::Centre);
    }
}

void Knob::mouseDown(const visage::MouseEvent& e)
{
    if (!binding_.enabled()) return;
    if (e.shouldTriggerPopup()) { restoreMenu(this, binding_); return; }
    if (e.repeatClickCount() >= 2)
    {
        const auto box = valueBox();
        const float dy = designY(e);
        if (dy >= box.y - 4.0f) binding_.requestTextEdit(toRoot(box));
        else binding_.reset();
        redraw();
        return;
    }
    dragging_ = true;
    startY_ = designY(e);
    startValue_ = clamp01(binding_.normalised());
    binding_.begin();
    redraw();
}

void Knob::mouseDrag(const visage::MouseEvent& e)
{
    if (!dragging_) return;
    const float travel = e.isShiftDown() ? 2000.0f : 200.0f;   // design px for the full range
    binding_.set(clamp01(startValue_ + (startY_ - designY(e)) / travel));
    redraw();
}

void Knob::mouseUp(const visage::MouseEvent&)
{
    if (!dragging_) return;
    dragging_ = false;
    binding_.end();
    redraw();
}

void Knob::mouseEnter(const visage::MouseEvent&) { hover_ = true; ctx_.hover(binding_.label(), binding_.help()); redraw(); }
void Knob::mouseExit(const visage::MouseEvent&) { hover_ = false; redraw(); }

// ---- Segmented ---------------------------------------------------------------------------------
Segmented::Segmented(KitContext& ctx, DesignRect r, Binding& binding, Token accent)
    : KitFrame(ctx, r), binding_(binding), accent_(accent) {}

void Segmented::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const auto items = binding_.choices();
    const float w = rect_.w, h = rect_.h;
    p.colour(t.surface2);
    p.rounded(0, 0, w, h, 4);
    p.colour(t.line);
    p.border(0, 0, w, h, 4, 1.0f);
    if (items.empty()) return;
    const float cw = w / static_cast<float>(items.size());
    const int active = binding_.choiceIndex();
    for (size_t i = 0; i < items.size(); ++i)
    {
        const bool on = static_cast<int>(i) == active;
        const float x = cw * static_cast<float>(i);
        if (on) { p.colour(t.*accent_); p.rounded(x + 2, 2, cw - 4, h - 4, 3); }
        p.text(items[i], x + cw * 0.5f, h * 0.5f + 3.5f, 9.5f, on ? 0xffffffff : t.ink2, Align::Centre, on);
    }
}

void Segmented::mouseDown(const visage::MouseEvent& e)
{
    const auto items = binding_.choices();
    if (items.empty() || !binding_.enabled() || !e.isLeftButton()) return;
    const int index = std::clamp(static_cast<int>(designX(e) / (rect_.w / static_cast<float>(items.size()))), 0,
                                 static_cast<int>(items.size()) - 1);
    if (index != binding_.choiceIndex()) binding_.selectChoice(index);
    redraw();
}

void Segmented::mouseEnter(const visage::MouseEvent&) { ctx_.hover(binding_.label(), binding_.help()); }

// ---- Dropdown ----------------------------------------------------------------------------------
Dropdown::Dropdown(KitContext& ctx, DesignRect box, Binding& binding, Token accent)
    : KitFrame(ctx, { box.x, box.y - kLabelSpace, box.w, box.h + kLabelSpace }), binding_(binding), accent_(accent) {}

void Dropdown::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const float y = kLabelSpace, w = rect_.w, h = rect_.h - kLabelSpace;
    std::string label = binding_.label();
    std::transform(label.begin(), label.end(), label.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    p.text(label, 0, y - 5.0f, 8.5f, t.ink2, Align::Left, true);
    p.colour(t.cap);
    p.rounded(0, y, w, h, 4);
    p.colour(t.line);
    p.border(0, y, w, h, 4, 1.0f);
    p.colour(t.*accent_);
    p.rounded(0, y, 3, h, 1.5f);
    const auto items = binding_.choices();
    const int index = binding_.choiceIndex();
    const std::string value = index >= 0 && index < static_cast<int>(items.size()) ? items[static_cast<size_t>(index)] : binding_.placeholder();
    p.text(value, 10, y + h * 0.5f + 4.0f, 11.0f, index >= 0 ? t.ink : t.ink2);
    p.colour(t.ink2);
    p.polyline({ w - 16, y + h * 0.5f - 2, w - 12, y + h * 0.5f + 2, w - 8, y + h * 0.5f - 2 }, 1.4f, t.ink2);
}

void Dropdown::mouseDown(const visage::MouseEvent& e)
{
    if (!binding_.enabled() || !e.isLeftButton()) return;
    const auto items = binding_.choices();
    visage::PopupMenu menu;
    const int index = binding_.choiceIndex();
    for (size_t i = 0; i < items.size(); ++i)
        menu.addOption(static_cast<int>(i) + 1, items[i]).select(static_cast<int>(i) == index);
    menu.onSelection() = [this](int id) { binding_.selectChoice(id - 1); redraw(); };
    menu.show(this, { 0.0f, rect_.h * ctx_.k });
}

void Dropdown::mouseEnter(const visage::MouseEvent&) { ctx_.hover(binding_.label(), binding_.help()); }

// ---- Toggle ------------------------------------------------------------------------------------
Toggle::Toggle(KitContext& ctx, DesignRect r, Binding& binding, Token accent) : KitFrame(ctx, r), binding_(binding), accent_(accent) {}

void Toggle::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const bool on = binding_.normalised() >= 0.5f;
    const float w = rect_.w, h = rect_.h, alpha = binding_.enabled() ? 1.0f : 0.4f;
    const auto accent = t.*accent_;
    p.colour(withAlpha(on ? t.cap : t.surface2, alpha));
    p.rounded(0, 0, w, h, h * 0.5f);
    p.colour(withAlpha(on ? accent : t.line, alpha));
    p.border(0, 0, w, h, h * 0.5f, 1.0f);
    if (on) { p.colour(withAlpha(accent, 0.25f * alpha)); p.circle(10, h * 0.5f, 7); }
    p.colour(withAlpha(on ? accent : t.ink3, alpha));
    p.circle(10, h * 0.5f, 4);
    std::string label = binding_.label();
    std::transform(label.begin(), label.end(), label.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    p.text(label, 20, h * 0.5f + 3.5f, 9.5f, withAlpha(on ? t.ink : t.ink2, alpha), Align::Left, true);
}

void Toggle::mouseDown(const visage::MouseEvent& e)
{
    if (!binding_.enabled() || !e.isLeftButton()) return;
    const float next = binding_.normalised() >= 0.5f ? 0.0f : 1.0f;
    binding_.begin();
    binding_.set(next);
    binding_.end();
    redraw();
}

void Toggle::mouseEnter(const visage::MouseEvent&) { ctx_.hover(binding_.label(), binding_.help()); }

// ---- Readout -----------------------------------------------------------------------------------
Readout::Readout(KitContext& ctx, DesignRect r, Binding& binding, Token accent, float mainSize)
    : KitFrame(ctx, r), binding_(binding), accent_(accent), size_(mainSize) {}

void Readout::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const float w = rect_.w, h = rect_.h;
    p.colour(t.screen);
    p.rounded(0, 0, w, h, 4);
    p.colour(t.line);
    p.border(0, 0, w, h, 4, 1.0f);
    p.colour(0x0dffffff);
    for (float yy = 2.0f; yy < h - 1; yy += 6.0f)
        for (float xx = 2.0f; xx < w - 1; xx += 6.0f) p.circle(xx, yy, 0.6f);
    // Split "392.00 Hz" into the number and its unit.
    const auto text = binding_.valueText();
    const auto space = text.find(' ');
    const auto number = space == std::string::npos ? text : text.substr(0, space);
    const auto unit = space == std::string::npos ? std::string() : text.substr(space + 1);
    const float base = h * 0.5f + size_ * 0.35f;
    p.text(number, 10, base, size_, t.screenText, Align::Left, true);
    if (!unit.empty()) p.text(unit, 14 + p.textWidth(number, size_, true), base, 10.0f, t.screenDim);
    p.text(binding_.secondaryText(), w - 9, h * 0.5f + 5.0f, 9.5f, t.*accent_, Align::Right, true);
}

void Readout::mouseDown(const visage::MouseEvent& e)
{
    if (binding_.enabled() && e.isLeftButton() && e.repeatClickCount() >= 2) binding_.requestTextEdit(rect_);
}

void Readout::mouseEnter(const visage::MouseEvent&) { ctx_.hover(binding_.label(), binding_.help()); }

// ---- FineSlider --------------------------------------------------------------------------------
FineSlider::FineSlider(KitContext& ctx, DesignRect r, Binding& binding, Token accent) : KitFrame(ctx, r), binding_(binding), accent_(accent) {}

float FineSlider::valueAt(const visage::MouseEvent& e) const { return clamp01((designX(e) - 6.0f) / std::max(1.0f, rect_.w - 12.0f)); }

void FineSlider::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const float w = rect_.w - 12.0f, y = rect_.h * 0.5f, v = clamp01(binding_.normalised());
    p.colour(t.track);
    p.rounded(6, y - 2, w, 4, 2);
    p.colour(t.*accent_);
    p.rounded(6, y - 2, w * v, 4, 2);
    p.shadowCircle(6 + w * v, y, 6);
    p.colour(t.cap);
    p.circle(6 + w * v, y, 6);
    p.colour(t.capEdge);
    p.ring(6 + w * v, y, 6, 0.8f);
}

void FineSlider::mouseDown(const visage::MouseEvent& e)
{
    if (!binding_.enabled() || !e.isLeftButton()) return;
    if (e.repeatClickCount() >= 2) { binding_.reset(); redraw(); return; }
    dragging_ = true;
    binding_.begin();
    binding_.set(valueAt(e));
    redraw();
}

void FineSlider::mouseDrag(const visage::MouseEvent& e)
{
    if (!dragging_) return;
    binding_.set(valueAt(e));
    redraw();
}

void FineSlider::mouseUp(const visage::MouseEvent&)
{
    if (!dragging_) return;
    dragging_ = false;
    binding_.end();
}

// ---- Module ------------------------------------------------------------------------------------
Module::Module(KitContext& ctx, DesignRect r, std::string title, std::string badge, Token accent, Glyph glyph, std::string right)
    : KitFrame(ctx, r), title_(std::move(title)), badge_(std::move(badge)), right_(std::move(right)), accent_(accent), glyph_(glyph)
{
    setIgnoresMouseEvents(true, false);
}

void Module::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const float w = rect_.w, h = rect_.h;
    p.colour(t.surface);
    p.rounded(0, 0, w, h, 5);
    p.dotGrid(1, kTitleBand + 1, w - 2, h - kTitleBand - 2);
    p.colour(t.surface2);
    p.topRounded(0, 0, w, kTitleBand, 5);
    p.hatch(1, 1, w - 2, kTitleBand - 1);
    p.colour(t.line);
    p.fill(0, kTitleBand, w, 1);
    p.border(0, 0, w, h, 5, 1.0f);
    const auto accent = t.*accent_;
    const std::string title = titleProvider ? titleProvider() : title_;
    const std::string right = rightProvider ? rightProvider() : right_;
    p.colour(accent);
    p.rounded(8, 5, 18, 12, 2);
    p.text(badge_, 17, 14.5f, 8.5f, 0xffffffff, Align::Centre, true);
    const float titleW = p.textWidth(title, 10.0f, true);
    p.colour(t.surface2);
    p.fill(30, 4, titleW + (glyph_ != Glyph::None ? 32.0f : 10.0f), 14);
    p.text(title, 34, 15, 10.0f, t.ink, Align::Left, true);
    if (glyph_ != Glyph::None) p.glyph(glyph_, 42 + titleW, 11, accent);
    if (!right.empty()) p.text(right, w - 10, 15, 9.0f, t.ink2, Align::Right);
    p.registration(7, h - 7);
    p.registration(w - 7, h - 7);
    if (content) content(p, w, h);
}

// ---- Screen ------------------------------------------------------------------------------------
Screen::Screen(KitContext& ctx, DesignRect r) : KitFrame(ctx, r) { setIgnoresMouseEvents(true, false); }

void Screen::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const float w = rect_.w, h = rect_.h;
    p.colour(t.screen);
    p.rounded(0, 0, w, h, 5);
    p.screenGrid(0, 0, w, h);
    p.colour(0x59000000);
    p.topRounded(1, 1, w - 2, 3, 2);
    p.colour(t.line);
    p.border(0, 0, w, h, 5, 1.0f);
    if (content) content(p, w, h);
}

// ---- Meter -------------------------------------------------------------------------------------
Meter::Meter(KitContext& ctx, DesignRect r, int channels) : KitFrame(ctx, r), levels_(static_cast<size_t>(channels), 0.0f)
{
    setIgnoresMouseEvents(true, false);
}

void Meter::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    constexpr int kSegments = 24;
    const float segH = (rect_.h - 12.0f) / static_cast<float>(kSegments);
    for (size_t ch = 0; ch < levels_.size(); ++ch)
        for (int i = 0; i < kSegments; ++i)
        {
            const bool on = static_cast<float>(i) / kSegments < levels_[ch];
            const auto colour = i >= 21 ? t.coral : i >= 17 ? t.yellow : t.reso;
            p.colour(on ? colour : t.screenLine);
            p.rounded(static_cast<float>(ch) * 20.0f, rect_.h - 6.0f - static_cast<float>(i + 1) * segH, 14, segH * 0.68f, 1);
        }
}
}
