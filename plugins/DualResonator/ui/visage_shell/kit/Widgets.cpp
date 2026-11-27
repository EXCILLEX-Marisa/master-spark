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
    menu.onSelection() = [source, &binding](int id) { if (id == 1 && source->isVisible()) binding.reset(); };
    menu.show(source);
}
}

// ---- Knob --------------------------------------------------------------------------------------
Knob::Knob(KitContext& ctx, DesignRect bounds, Binding& binding, Token accent, ControlFace face, int stations)
    : KitFrame(ctx, bounds), accent_(accent), face_(face), stations_(stations), binding_(binding)
{
    setAcceptsKeystrokes(true);
}

DesignRect Knob::valueBox() const
{
    if (face_ == ControlFace::BlendRing) return { cx() - 66, rect_.h * 0.5f - 21, 132, 40 };
    if (face_ == ControlFace::Stack) return { 0, rect_.h - 33, rect_.w, 23 };
    return { 0, 13, rect_.w - (face_ == ControlFace::Arc ? 31.0f : 0.0f), 22 };
}

void Knob::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const float w = rect_.w, h = rect_.h, v = clamp01(binding_.normalised());
    const float alpha = binding_.enabled() ? 1.0f : 0.5f;
    const auto accent = withAlpha(t.*accent_, alpha);
    const auto ink = withAlpha(t.ink, alpha);
    const auto label = withAlpha(t.ink2, alpha);
    const auto face = face_;
    const auto box = valueBox();
    const auto value = binding_.inputError() ? std::string("Invalid") : binding_.valueText();
    if (face == ControlFace::BlendRing || face == ControlFace::BlendTrack)
    {
        const int modal = static_cast<int>(std::lround(v * 100));
        const auto ratio = std::to_string(100 - modal) + " / " + std::to_string(modal);
        if (face == ControlFace::BlendRing)
        {
            const float cy = h * 0.5f, radius = std::min(w, h) * 0.42f, split = -90 + 360 * (1 - v);
            p.colour(t.line); p.ring(cx(), cy, radius + 12, 1);
            for (int i = 0; i < 48; ++i)
            {
                const float a = static_cast<float>(i) * 6.2831853f / 48;
                const float outer = radius + (i % 4 == 0 ? 20.0f : 17.0f);
                p.colour(t.ink2);
                p.segment(cx() + (radius + 14) * std::sin(a), cy - (radius + 14) * std::cos(a),
                          cx() + outer * std::sin(a), cy - outer * std::cos(a), 0.8f, false);
            }
            p.colour(t.reso); p.arc(cx(), cy, radius, -90, split, 7);
            p.colour(t.modal); p.arc(cx(), cy, radius, split, 270, 7);
            const float a = split * 0.017453293f;
            const float x = cx() + radius * std::sin(a), y = cy - radius * std::cos(a);
            p.colour(t.bg); p.circle(x, y, 6);
            p.colour(t.coral); p.circle(x, y, 4.5f);
            p.text(binding_.inputError() ? value : ratio, cx(), cy + 3, 32, ink, Align::Centre, true);
            p.text("R / M", cx(), cy + 24, 12, label, Align::Centre);
        }
        else
        {
            const float span = w - 62, mark = span * (1 - v);
            p.text("Blend R / M", 0, 13, 10, label);
            p.colour(t.reso); p.fill(0, 23, mark, 4);
            p.colour(t.modal); p.fill(mark, 23, span - mark, 4);
            p.colour(t.coral); p.fill(mark - 1, 20, 2, 10);
            p.text(binding_.inputError() ? value : ratio, w, 29, 12, ink, Align::Right, true);
        }
    }
    else
    {
        const bool stack = face == ControlFace::Stack;
        const auto align = stack ? Align::Centre : Align::Left;
        const float tx = stack ? cx() : 0.0f;
        p.text(binding_.label(), tx, stack ? h - 3 : 11, 10, label, align);
        float size = 16.0f;
        if (const auto width = p.textWidth(value, size, false); width > box.w && width > 0)
            size = std::max(9.0f, size * box.w / width);
        p.text(value, tx, box.y + 15, size, binding_.inputError() ? t.coral : ink, align);
        if (face == ControlFace::Arc || stack)
        {
            const float radius = stack ? 20.0f : 11.5f;
            const float x = stack ? cx() : w - radius - 3, y = stack ? 24.0f : h * 0.5f;
            const auto zero = binding_.zeroPosition();
            const float a = -135 + 270 * v, datum = -135 + 270 * zero.value_or(0);
            p.colour(withAlpha(t.track, alpha));
            p.arc(x, y, radius, -135, 135, 1.1f);
            p.colour(accent);
            p.arc(x, y, radius, std::min(a, datum), std::max(a, datum), 2.5f);
            const auto tick = [&](float degrees, float inner, float outer)
            {
                const float rad = degrees * 0.017453293f;
                p.segment(x + inner * std::sin(rad), y - inner * std::cos(rad),
                          x + outer * std::sin(rad), y - outer * std::cos(rad), 1, false);
            };
            p.colour(label);
            tick(-135, radius + 2, radius + 4);
            tick(135, radius + 2, radius + 4);
            if (zero) tick(datum, radius - 3, radius + 4);
            const float rad = a * 0.017453293f;
            p.colour(accent);
            p.circle(x + radius * std::sin(rad), y - radius * std::cos(rad), 1.9f);
            p.colour(ink); p.circle(x, y, 1.2f);
        }
        else
        {
            const float left = 4, span = w - 8, y = h - 7, mark = left + span * v;
            p.colour(withAlpha(t.track, alpha));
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
                p.colour(accent); p.segment(left, y, mark, y, 2, false);
                p.colour(t.coral); p.fill(mark - 1, y - 5, 2, 10);
            }
        }
    }
    if (binding_.enabled() && (hover_ || dragging_ || hasKeyboardFocus()))
    {
        p.colour(t.coral);
        p.fill(0, h - 1, w, 1);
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
    redraw();
}

void Knob::mouseDrag(const visage::MouseEvent& e)
{
    if (!dragging_) return;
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
    : KitFrame(ctx, r), binding_(binding), accent_(accent) {}

void Segmented::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    const auto& t = p.theme();
    const auto items = binding_.choices();
    const float w = rect_.w, h = rect_.h;
    const float alpha = binding_.enabled() ? 1.0f : 0.5f;
    p.colour(t.surface);
    p.fill(0, 0, w, h);
    if (items.empty()) return;
    const float cw = w / static_cast<float>(items.size());
    const int active = binding_.choiceIndex();
    for (size_t i = 0; i < items.size(); ++i)
    {
        const bool on = static_cast<int>(i) == active;
        const float x = cw * static_cast<float>(i);
        if (on) { p.colour(withAlpha(t.ink, alpha)); p.fill(x, 0, cw, h); }
        else { p.colour(t.line); p.fill(x, 2, 1, h - 4); }
        p.text(items[i], x + cw * 0.5f, h * 0.5f + 4, 10.5f, on ? t.bg : withAlpha(t.ink2, alpha), Align::Centre, on);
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
    const float alpha = binding_.enabled() ? 1.0f : 0.5f;
    p.text(binding_.label(), 0, y - 4, 10, withAlpha(t.ink2, alpha));
    p.colour(t.track); p.fill(0, y + h - 1, w, 1);
    const auto items = binding_.choices();
    const int index = binding_.choiceIndex();
    const std::string value = index >= 0 && index < static_cast<int>(items.size()) ? items[static_cast<size_t>(index)] : binding_.placeholder();
    p.text(value, 0, y + h * 0.5f + 4, 13, withAlpha(t.ink, alpha));
    p.polyline({ w - 15, y + h * 0.5f - 2, w - 10, y + h * 0.5f + 3, w - 5, y + h * 0.5f - 2 },
               1.2f, withAlpha(t.ink2, alpha));
}

void Dropdown::mouseDown(const visage::MouseEvent& e)
{
    if (!binding_.enabled() || !e.isLeftButton()) return;
    const auto items = binding_.choices();
    visage::PopupMenu menu;
    const int index = binding_.choiceIndex();
    for (size_t i = 0; i < items.size(); ++i)
        menu.addOption(static_cast<int>(i) + 1, items[i]).select(static_cast<int>(i) == index);
    menu.onSelection() = [this](int id) { if (isVisible()) { binding_.selectChoice(id - 1); redraw(); } };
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
    const float y = (rect_.h - 10) * 0.5f, alpha = binding_.enabled() ? 1.0f : 0.48f;
    p.colour(withAlpha(on ? t.*accent_ : t.ink2, alpha));
    if (on) p.fill(0, y, 10, 10);
    else p.border(0.5f, y + 0.5f, 9, 9, 0, 1);
    p.text(binding_.label(), 16, y + 9, 10.5f, withAlpha(t.ink, alpha), Align::Left, on);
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
    const auto text = binding_.inputError() ? std::string("Invalid") : binding_.valueText();
    const auto space = text.find(' ');
    const auto number = text.substr(0, space);
    const auto unit = space == std::string::npos ? std::string() : text.substr(space + 1);
    const float base = rect_.h * 0.5f + size_ * 0.35f;
    const float alpha = binding_.enabled() ? 1.0f : 0.5f;
    p.text(number, 0, base, size_, binding_.inputError() ? t.coral : withAlpha(t.ink, alpha));
    if (!unit.empty()) p.text(unit, 6 + p.textWidth(number, size_, false), base, 10, withAlpha(t.ink2, alpha));
    p.text(binding_.secondaryText(), rect_.w, base, 10, withAlpha(t.*accent_, alpha), Align::Right);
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
        titleX = 27;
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
