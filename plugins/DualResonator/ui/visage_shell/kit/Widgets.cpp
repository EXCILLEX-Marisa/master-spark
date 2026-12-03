#include "Widgets.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace ms::ui::kit
{
namespace
{
float clamp01(float v) noexcept { return std::clamp(v, 0.0f, 1.0f); }

void drawFocus(Painter& p, float x, float y, float w, float h)
{
    p.colour(p.theme().coral);
    constexpr float dash = 3, gap = 3;
    for (float i = 0; i < w; i += dash + gap)
    {
        p.fill(x + i, y, std::min(dash, w - i), 1);
        p.fill(x + i, y + h, std::min(dash, w - i), 1);
    }
    for (float i = gap; i < h; i += dash + gap)
    {
        p.fill(x, y + i, 1, std::min(dash, h - i));
        p.fill(x + w, y + i, 1, std::min(dash, h - i));
    }
}

float fittingSize(Painter& p, const std::string& text, float size, float width, bool bold = false)
{
    const auto measured = p.textWidth(text, size, bold);
    return measured > width && width > 0 ? size * width / measured : size;
}

float fittingNumberSize(Painter& p, const std::string& value, float size, float width)
{
    const float measured = p.numberWidth(value, size);
    return measured > width && width > 0 ? size * width / measured : size;
}

int choiceDelta(const visage::KeyEvent& e)
{
    const auto key = e.keyCode();
    if (key == visage::KeyCode::Left || key == visage::KeyCode::Up) return -1;
    if (key == visage::KeyCode::Right || key == visage::KeyCode::Down) return 1;
    return 0;
}

void restoreMenu(visage::Frame* source, Binding& binding)
{
    visage::PopupMenu menu;
    menu.addOption(1, "Restore default");
    menu.onSelection() = [source, &binding](int id) { if (id == 1 && source->isVisible()) binding.reset(); };
    menu.show(source);
}
}

// ---- Knob --------------------------------------------------------------------------------------
Knob::Knob(KitContext& ctx, DesignRect bounds, Binding& binding, Token accent, ControlFace face, int stations, bool jumpOnTrack)
    : KitFrame(ctx, bounds), accent_(accent), face_(face), stations_(stations), jumpOnTrack_(jumpOnTrack), binding_(binding)
{
    setAcceptsKeystrokes(true);
}

float Knob::arcRadius() const noexcept
{
    return std::min({ 23.5f, (rect_.h - 20) * 0.5f, (rect_.w - 16) * 0.5f });
}

float Knob::arcY() const noexcept { return arcRadius() + 7.0f; }

DesignRect Knob::valueBox() const
{
    if (face_ == ControlFace::BlendRing) return { cx() - 66, rect_.h * 0.5f - 21, 132, 40 };
    if (face_ == ControlFace::Morph) return { 0, 28, rect_.w, 17 };
    if (face_ == ControlFace::Steps) return { rect_.w - 28, 0, 28, 17 };
    if (face_ == ControlFace::Arc)
    {
        const float half = arcRadius() - 4;
        return { cx() - half, arcY() - 11, 2 * half, 22 };
    }
    return { 0, 13, rect_.w - (face_ == ControlFace::CompactArc ? 32.0f : 0.0f), 22 };
}

void Knob::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const float w = rect_.w, h = rect_.h, v = clamp01(binding_.normalised());
    const bool enabled = binding_.enabled();
    const auto accent = enabled ? t.*accent_ : t.ink3;
    const auto ink = enabled ? t.ink : t.ink3;
    const auto label = enabled ? t.ink2 : t.ink3;
    const bool active = dragging_ || previewActive_;
    const auto face = face_;
    const auto box = valueBox();
    const auto value = binding_.inputError() ? std::string("Invalid") : binding_.valueText();
    if (face == ControlFace::BlendRing || face == ControlFace::BlendTrack)
    {
        const int modal = static_cast<int>(std::lround(v * 100));
        const auto ratio = std::to_string(100 - modal) + " / " + std::to_string(modal);
        if (face == ControlFace::BlendRing)
        {
            const float cy = h * 0.5f, radius = std::min(w, h) * 0.418f, split = -90 + 360 * (1 - v);
            p.colour(t.line); p.ring(cx(), cy, radius + 12, 1);
            for (int i = 0; i < 60; ++i)
            {
                const float a = static_cast<float>(i) * 6.2831853f / 60;
                const float outer = radius + (i % 5 == 0 ? 20.0f : 17.0f);
                p.colour(i % 5 == 0 ? t.ink3 : t.line);
                p.segment(cx() + (radius + 14) * std::sin(a), cy - (radius + 14) * std::cos(a),
                          cx() + outer * std::sin(a), cy - outer * std::cos(a), 0.8f, false);
            }
            p.colour(t.reso); p.arc(cx(), cy, radius, -90, split, 7);
            p.colour(t.modal); p.arc(cx(), cy, radius, split, 270, 7);
            const float a = split * 0.017453293f;
            const float x = cx() + radius * std::sin(a), y = cy - radius * std::cos(a);
            p.colour(t.bg); p.circle(x, y, 6);
            p.colour(t.coral); p.circle(x, y, 4.5f);
            p.number(binding_.inputError() ? value : ratio, cx(), cy + 6, 32, ink, Align::Centre);
            p.text("R / M", cx(), cy + 24, 12, label, Align::Centre);
        }
        else
        {
            const float span = w - 62, mark = span * (1 - v);
            p.text("Blend R / M", 0, 13, 10, label);
            p.colour(t.reso); p.fill(0, 23, mark, 4);
            p.colour(t.modal); p.fill(mark, 23, span - mark, 4);
            p.colour(t.coral); p.fill(mark - 1, 20, 2, 10);
            p.number(binding_.inputError() ? value : ratio, w, 29, 12, ink, Align::Right);
        }
    }
    else
    {
        const bool centre = face == ControlFace::Arc;
        const bool compact = face == ControlFace::CompactArc;
        const auto valueInk = binding_.inputError() ? t.warning : ink;
        const auto name = binding_.label();
        if (centre || compact)
        {
            const float radius = centre ? arcRadius() : 10.5f;
            const float x = centre ? cx() : w - radius - 5;
            const float y = centre ? arcY() : h * 0.5f;
            if (enabled && (hover_ || active))
            {
                p.colour(active ? t.surface2 : t.surface);
                p.circle(x, y, radius - 3);
            }
            const auto zero = binding_.zeroPosition();
            const float angle = -135 + 270 * v;
            const float datum = -135 + 270 * zero.value_or(0);
            p.colour(enabled ? t.track : t.line);
            p.arc(x, y, radius, -135, 135, 0.9f);
            p.colour(accent);
            p.arc(x, y, radius, datum, angle, centre ? 2.15f : 1.7f);

            const auto tick = [&](float degrees, float inner, float outer)
            {
                const float rad = degrees * 0.017453293f;
                p.segment(x + inner * std::sin(rad), y - inner * std::cos(rad),
                          x + outer * std::sin(rad), y - outer * std::cos(rad), 0.8f, false);
            };
            if (centre)
            {
                for (int i = 0; i < 7; ++i)
                {
                    const bool major = i % 3 == 0;
                    p.colour(major ? t.ink3 : t.line);
                    tick(-135.0f + 45.0f * static_cast<float>(i), radius + 3, radius + (major ? 6 : 4.5f));
                }
            }
            if (zero)
            {
                p.colour(label);
                tick(datum, radius - 3, radius + 3.5f);
            }
            const float rad = angle * 0.017453293f;
            const float px = x + radius * std::sin(rad);
            const float py = y - radius * std::cos(rad);
            p.colour(t.bg); p.circle(px, py, 2.55f);
            p.colour(accent); p.circle(px, py, 1.95f);

            if (centre)
            {
                const float maxWidth = 2 * radius - 9;
                const auto space = value.find(' ');
                const float size = fittingNumberSize(p, value, 11.6f, maxWidth);
                if (size < 9.5f && space != std::string::npos)
                {
                    const auto number = value.substr(0, space);
                    const auto unit = value.substr(space + 1);
                    p.number(number, x, y, fittingNumberSize(p, number, 11.6f, maxWidth), valueInk, Align::Centre);
                    p.text(unit, x, y + 9, fittingSize(p, unit, 8, maxWidth), label, Align::Centre);
                }
                else p.number(value, x, y + 4, size, valueInk, Align::Centre);
                p.text(name, x, h - 4, fittingSize(p, name, 10, w - 8), label, Align::Centre);
            }
            else
            {
                p.text(name, 0, 11, 9.5f, label);
                p.number(value, 0, 28, fittingNumberSize(p, value, 14, box.w), valueInk);
            }
        }
        else
        {
            const bool steps = face == ControlFace::Steps;
            const bool morph = face == ControlFace::Morph;
            const float left = 4, span = w - 8, y = morph ? 7.0f : h - 7, mark = left + span * v;
            p.text(name, 0, morph ? 26.0f : 11.0f, fittingSize(p, name, 10, w - 4), label);
            if (steps) p.number(value, w - 1, 12, 13, valueInk, Align::Right);
            else if (morph)
                p.text(value, 0, 42, fittingSize(p, value, 13, box.w), valueInk);
            else
                p.number(value, 0, 28, fittingNumberSize(p, value, 15, box.w), valueInk);
            p.colour(enabled ? t.track : t.line);
            p.segment(left, y, left + span, y, 1, false);
            if (face == ControlFace::Morph)
            {
                for (int i = 0; i < stations_; ++i)
                {
                    const float x = left + span * static_cast<float>(i) / static_cast<float>(stations_ - 1);
                    p.colour(t.bg); p.circle(x, y, 3);
                    p.colour(label); p.ring(x, y, 2.6f, 1);
                }
                p.colour(accent); p.circle(mark, y, 3.5f);
            }
            else if (face == ControlFace::Steps)
            {
                const int count = std::max(2, stations_);
                for (int i = 0; i < count; ++i)
                {
                    const float u = static_cast<float>(i) / static_cast<float>(count - 1);
                    p.colour(u <= v + 0.001f ? accent : t.line);
                    p.fill(left + span * u - 0.5f, y - 4, 1, 8);
                }
            }
            else
            {
                const auto zero = binding_.zeroPosition();
                const float datum = left + span * zero.value_or(0);
                p.colour(accent); p.segment(datum, y, mark, y, 2, false);
                if (zero) { p.colour(label); p.fill(datum - 0.5f, y - 3, 1, 6); }
                p.colour(enabled ? t.coral : t.ink3); p.fill(mark - 0.75f, y - 4.5f, 1.5f, 9);
            }
        }
    }
    if (enabled && (hasKeyboardFocus() || previewFocus_))
    {
        if (face == ControlFace::Arc)
        {
            p.colour(t.coral);
            for (int degrees = -135; degrees < 135; degrees += 12)
                p.arc(cx(), arcY(), arcRadius() + 7.0f, static_cast<float>(degrees),
                      static_cast<float>(degrees + 6), 0.85f);
        }
        else drawFocus(p, 1, 1, w - 3, h - 3);
    }
}

void Knob::mouseDown(const visage::MouseEvent& e)
{
    if (!binding_.enabled() || dragging_) return;
    if (e.shouldTriggerPopup()) { restoreMenu(this, binding_); return; }
    if (!e.isLeftButton()) return;
    requestKeyboardFocus();
    if (e.repeatClickCount() >= 2)
    {
        const auto box = valueBox();
        const float x = designX(e), y = designY(e);
        if (x >= box.x && x <= box.x + box.w && y >= box.y && y <= box.y + box.h)
            binding_.requestTextEdit(toRoot(box));
        else binding_.reset();
        redraw();
        return;
    }
    dragging_ = true;
    startX_ = designX(e);
    startY_ = designY(e);
    startValue_ = clamp01(binding_.normalised());
    binding_.begin();
    if (jumpOnTrack_ && startY_ <= 16.0f && !e.isShiftDown())
    {
        startValue_ = clamp01((startX_ - 4.0f) / (rect_.w - 8.0f));
        binding_.set(startValue_);
    }
    redraw();
}

void Knob::mouseDrag(const visage::MouseEvent& e)
{
    if (!dragging_) return;
    if (!binding_.enabled()) { cancelInteraction(); return; }
    const float travel = e.isShiftDown() ? 2000.0f : 200.0f;   // design px for the full range
    const bool horizontal = face_ == ControlFace::Morph || face_ == ControlFace::Position || face_ == ControlFace::Steps || face_ == ControlFace::BlendTrack;
    const float delta = horizontal ? (designX(e) - startX_) * 200.0f / rect_.w : startY_ - designY(e);
    binding_.set(clamp01(startValue_ + delta / travel));
    redraw();
}

void Knob::mouseUp(const visage::MouseEvent&) { cancelInteraction(); }

void Knob::cancelInteraction()
{
    if (!dragging_) return;
    dragging_ = false;
    binding_.end();
    redraw();
}

bool Knob::keyPress(const visage::KeyEvent& e)
{
    if (!binding_.enabled() || !isVisible()) return false;
    const auto key = e.keyCode();
    if (key == visage::KeyCode::Escape && dragging_) { cancelInteraction(); return true; }
    if (dragging_) return false;
    if (key == visage::KeyCode::Return) { binding_.requestTextEdit(toRoot(valueBox())); return true; }
    const bool increase = key == visage::KeyCode::Up || key == visage::KeyCode::Right;
    if (!increase && key != visage::KeyCode::Down && key != visage::KeyCode::Left) return false;
    const float step = face_ == ControlFace::Steps && stations_ > 1 ? 1.0f / static_cast<float>(stations_ - 1)
        : e.isShiftDown() ? 0.001f : 0.01f;
    binding_.begin();
    binding_.set(clamp01(binding_.normalised() + (increase ? step : -step)));
    binding_.end();
    redraw();
    return true;
}

void Knob::focusChanged(bool focused, bool)
{
    if (!focused) cancelInteraction();
    redraw();
}

void Knob::mouseEnter(const visage::MouseEvent&) { hover_ = true; ctx_.hover(binding_.label(), binding_.help()); redraw(); }
void Knob::mouseExit(const visage::MouseEvent&) { hover_ = false; redraw(); }

// ---- Segmented ---------------------------------------------------------------------------------
Segmented::Segmented(KitContext& ctx, DesignRect r, Binding& binding, Token accent)
    : KitFrame(ctx, r), binding_(binding), accent_(accent) { setAcceptsKeystrokes(true); }

void Segmented::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const auto items = binding_.choices();
    const float w = rect_.w, h = rect_.h;
    const bool enabled = binding_.enabled();
    p.colour(t.surface); p.rounded(0, 0, w, h, 2);
    p.colour(t.line); p.border(0.5f, 0.5f, w - 1, h - 1, 2);
    if (items.empty()) return;
    const float cw = w / static_cast<float>(items.size());
    const int active = binding_.choiceIndex();
    for (size_t i = 0; i < items.size(); ++i)
    {
        const bool on = static_cast<int>(i) == active;
        const float x = cw * static_cast<float>(i);
        if (i != 0) { p.colour(t.line); p.fill(x, 5, 1, h - 10); }
        if (on)
        {
            p.colour(t.surface2); p.fill(x + 1, 1, cw - 2, h - 2);
            p.colour(enabled ? t.*accent_ : t.ink3); p.fill(x + 5, h - 3, cw - 10, 1.6f);
        }
        p.text(items[i], x + cw * 0.5f, h * 0.5f + 3.7f, fittingSize(p, items[i], 10.3f, cw - 8, on),
               enabled ? (on ? t.ink : t.ink2) : t.ink3, Align::Centre, on);
    }
    if (enabled && hasKeyboardFocus()) drawFocus(p, 2, 2, w - 5, h - 5);
}

void Segmented::mouseDown(const visage::MouseEvent& e)
{
    const auto items = binding_.choices();
    if (items.empty() || !binding_.enabled() || !e.isLeftButton()) return;
    requestKeyboardFocus();
    const int index = std::clamp(static_cast<int>(designX(e) / (rect_.w / static_cast<float>(items.size()))), 0,
                                 static_cast<int>(items.size()) - 1);
    if (index != binding_.choiceIndex()) binding_.selectChoice(index);
    redraw();
}

void Segmented::mouseEnter(const visage::MouseEvent&) { ctx_.hover(binding_.label(), binding_.help()); }

bool Segmented::keyPress(const visage::KeyEvent& e)
{
    const auto delta = choiceDelta(e);
    const int count = static_cast<int>(binding_.choices().size());
    if (!delta || !count || !binding_.enabled() || !isVisible()) return false;
    const int index = std::clamp(binding_.choiceIndex() + delta, 0, count - 1);
    if (index != binding_.choiceIndex()) binding_.selectChoice(index);
    redraw();
    return true;
}

// ---- Dropdown ----------------------------------------------------------------------------------
Dropdown::Dropdown(KitContext& ctx, DesignRect box, Binding& binding, Token accent)
    : KitFrame(ctx, { box.x, box.y - kLabelSpace, box.w, box.h + kLabelSpace }), binding_(binding), accent_(accent) { setAcceptsKeystrokes(true); }

void Dropdown::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const float y = kLabelSpace, w = rect_.w, h = rect_.h - kLabelSpace;
    const bool enabled = binding_.enabled();
    const auto label = enabled ? t.ink2 : t.ink3;
    p.text(binding_.label(), 0, y - 4, 10, label);
    p.colour(enabled ? t.track : t.line); p.fill(0, y + h - 1, w, 1);
    const auto items = binding_.choices();
    const int index = binding_.choiceIndex();
    const std::string value = index >= 0 && index < static_cast<int>(items.size()) ? items[static_cast<size_t>(index)] : binding_.placeholder();
    p.text(value, 0, y + h * 0.5f + 4, fittingSize(p, value, 13, w - 20), enabled ? t.ink : t.ink3);
    p.polyline({ w - 15, y + h * 0.5f - 2, w - 10, y + h * 0.5f + 3, w - 5, y + h * 0.5f - 2 },
               1.2f, label);
    if (enabled && hasKeyboardFocus()) drawFocus(p, 1, y, w - 3, h - 3);
}

void Dropdown::mouseDown(const visage::MouseEvent& e)
{
    if (!binding_.enabled() || !e.isLeftButton()) return;
    requestKeyboardFocus();
    openMenu();
}

bool Dropdown::keyPress(const visage::KeyEvent& e)
{
    if (e.keyCode() != visage::KeyCode::Return || !binding_.enabled() || !isVisible()) return false;
    openMenu();
    return true;
}

void Dropdown::openMenu()
{
    const auto items = binding_.choices();
    if (items.empty()) return;
    visage::PopupMenu menu;
    const int index = binding_.choiceIndex();
    for (size_t i = 0; i < items.size(); ++i)
        menu.addOption(static_cast<int>(i) + 1, items[i]).select(static_cast<int>(i) == index);
    menu.onSelection() = [this](int id) { if (isVisible() && binding_.enabled()) { binding_.selectChoice(id - 1); redraw(); } };
    menu.show(this, { 0.0f, rect_.h * ctx_.k });
}

void Dropdown::mouseEnter(const visage::MouseEvent&) { ctx_.hover(binding_.label(), binding_.help()); }

// ---- Toggle ------------------------------------------------------------------------------------
Toggle::Toggle(KitContext& ctx, DesignRect r, Binding& binding, Token accent) : KitFrame(ctx, r), binding_(binding), accent_(accent) { setAcceptsKeystrokes(true); }

void Toggle::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const bool on = binding_.normalised() >= 0.5f;
    const bool enabled = binding_.enabled();
    const float y = (rect_.h - 10) * 0.5f;
    p.colour(enabled ? (on ? t.*accent_ : t.track) : t.ink3);
    if (on)
    {
        p.rounded(0, y, 10, 10, 1.5f);
        p.polyline({ 2, y + 5, 4, y + 7, 8, y + 3 }, 1.05f, t.bg);
    }
    else p.border(0.5f, y + 0.5f, 9, 9, 1, 1);
    const auto name = binding_.label();
    p.text(name, 15, y + 9, fittingSize(p, name, 10.3f, rect_.w - 17), enabled ? t.ink2 : t.ink3);
    if (enabled && hasKeyboardFocus()) drawFocus(p, 0, 1, rect_.w - 2, rect_.h - 3);
}

void Toggle::mouseDown(const visage::MouseEvent& e)
{
    if (!binding_.enabled() || !e.isLeftButton()) return;
    requestKeyboardFocus();
    flip();
}

bool Toggle::keyPress(const visage::KeyEvent& e)
{
    const auto key = e.keyCode();
    if ((key != visage::KeyCode::Return && key != visage::KeyCode::Space) || !binding_.enabled() || !isVisible()) return false;
    flip();
    return true;
}

void Toggle::flip()
{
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
    const auto text = binding_.inputError() ? std::string("Invalid") : binding_.valueText();
    const auto space = text.find(' ');
    const auto number = text.substr(0, space);
    const auto unit = space == std::string::npos ? std::string() : text.substr(space + 1);
    const float base = size_ * 0.88f;
    const bool enabled = binding_.enabled();
    p.number(number, 0, base, size_, binding_.inputError() ? t.warning : enabled ? t.ink : t.ink3);
    if (!unit.empty()) p.text(unit, 6 + p.numberWidth(number, size_), base, 10, enabled ? t.ink2 : t.ink3);
    p.text(binding_.secondaryText(), 0, base + 17, 11, enabled ? t.*accent_ : t.ink3);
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
    const float alpha = binding_.enabled() ? 1.0f : 0.5f;
    p.colour(withAlpha(t.track, alpha)); p.fill(6, y, w, 1);
    p.colour(withAlpha(t.*accent_, alpha)); p.fill(6, y, w * v, 1.5f);
    p.colour(withAlpha(t.coral, alpha)); p.fill(5 + w * v, y - 5, 2, 11);
}

void FineSlider::mouseDown(const visage::MouseEvent& e)
{
    if (!binding_.enabled() || !e.isLeftButton()) return;
    if (e.repeatClickCount() >= 2) { binding_.reset(); redraw(); return; }
    dragging_ = true;
    startX_ = designX(e);
    startValue_ = binding_.normalised();
    binding_.begin();
    if (!e.isShiftDown()) binding_.set(valueAt(e));
    redraw();
}

void FineSlider::mouseDrag(const visage::MouseEvent& e)
{
    if (!dragging_) return;
    if (!binding_.enabled()) { cancelInteraction(); return; }
    const float value = e.isShiftDown() ? clamp01(startValue_ + (designX(e) - startX_) / (10 * (rect_.w - 12))) : valueAt(e);
    binding_.set(value);
    redraw();
}

void FineSlider::mouseUp(const visage::MouseEvent&) { cancelInteraction(); }

void FineSlider::mouseEnter(const visage::MouseEvent&) { ctx_.hover(binding_.label(), binding_.help()); }

void FineSlider::cancelInteraction()
{
    if (!dragging_) return;
    dragging_ = false;
    binding_.end();
}

// ---- Module ------------------------------------------------------------------------------------
Module::Module(KitContext& ctx, DesignRect r, std::string title, Token accent, Glyph glyph, std::string right)
    : KitFrame(ctx, r), title_(std::move(title)), right_(std::move(right)), accent_(accent), glyph_(glyph)
{
    setIgnoresMouseEvents(true, false);
}

void Module::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const auto accent = t.*accent_;
    float titleX = 0;
    if (glyph_ != Glyph::None)
    {
        p.glyph(glyph_, 1, 12, accent);
        titleX = 23;
    }
    const auto title = titleProvider ? titleProvider() : title_;
    const auto right = rightProvider ? rightProvider() : right_;
    p.text(title, titleX, 17, 13, t.ink, Align::Left, true);
    if (!right.empty()) p.text(right, rect_.w, 17, 10, t.ink2, Align::Right);
    if (content) content(p, rect_.w, rect_.h);
}

// ---- Screen ------------------------------------------------------------------------------------
Screen::Screen(KitContext& ctx, DesignRect r) : KitFrame(ctx, r) { setIgnoresMouseEvents(true, false); }

void Screen::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    if (content) content(p, rect_.w, rect_.h);
}

}
