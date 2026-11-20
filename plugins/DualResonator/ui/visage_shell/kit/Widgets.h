#pragma once
// MASTER SPARK v3 component kit for Visage (P2). Widgets are visage::Frames that read and write a
// kit::Binding and draw through kit::Painter in design units. Spec: board 03 of
// docs/ui-redesign/mockups/master-spark-ui-v3.html.
#include "Binding.h"
#include "Painter.h"

#include <visage/ui.h>

#include <memory>

namespace ms::ui::kit
{
// Base: a frame placed by a rectangle in the root's design space.
class KitFrame : public visage::Frame
{
public:
    KitFrame(KitContext& ctx, DesignRect rect) : ctx_(ctx), rect_(rect) {}
    const DesignRect& designRect() const noexcept { return rect_; }
    void setDesignRect(DesignRect r) { rect_ = r; layout(); }
    void layout() { setBounds(rect_.x * ctx_.k, rect_.y * ctx_.k, rect_.w * ctx_.k, rect_.h * ctx_.k); }
protected:
    float designX(const visage::MouseEvent& e) const { return e.position.x / ctx_.k; }
    float designY(const visage::MouseEvent& e) const { return e.position.y / ctx_.k; }
    DesignRect toRoot(DesignRect local) const { return { rect_.x + local.x, rect_.y + local.y, local.w, local.h }; }
    KitContext& ctx_;
    DesignRect rect_;
};

struct KnobSpec
{
    float diameter = 46.0f;      // 84 macro, 70 large, 46 primary, 40 secondary, 28 trim
    Token accent = &Theme::reso; // value arc + handle
    Token dot = nullptr;         // MI-style group colour in the cap centre (nullptr = none)
    bool bipolar = false;        // arc grows from 12 o'clock
    bool bigLabel = false;
    bool showValue = true;
    Token gradientTo = nullptr;  // value arc fades from accent to this colour (Blend: reso -> modal)
    float trackWidth = 0.0f;     // 0 = automatic (4 for >= 60 px, else 3)
    float frameWidth = 0.0f;     // 0 = automatic; widen for long value text (e.g. model names)
};

// Value-arc knob with handle dot, flat cap, group dot, label and value. Vertical drag (Shift =
// 10× finer), double-click knob = default, double-click value = typed entry, right-click = menu.
class Knob final : public KitFrame
{
public:
    // Placed by its knob centre, as in the mockup; the frame grows to fit halo, bubble and text.
    Knob(KitContext&, float centreX, float centreY, KnobSpec, Binding&);
    void draw(visage::Canvas&) override;
    void mouseDown(const visage::MouseEvent&) override;
    void mouseDrag(const visage::MouseEvent&) override;
    void mouseUp(const visage::MouseEvent&) override;
    void mouseEnter(const visage::MouseEvent&) override;
    void mouseExit(const visage::MouseEvent&) override;
    bool isDragging() const noexcept { return dragging_; }
    void setForcedState(bool hover, bool dragging) { hover_ = hover; dragging_ = dragging; }   // kit board states
    static constexpr float kBubbleSpace = 24.0f;
private:
    float r() const noexcept { return spec_.diameter * 0.5f; }
    float cx() const noexcept { return rect_.w * 0.5f; }
    float cy() const noexcept { return kBubbleSpace + r() + 4.0f; }
    DesignRect valueBox() const;
    KnobSpec spec_;
    Binding& binding_;
    bool hover_ = false, dragging_ = false;
    float startY_ = 0, startValue_ = 0;
};

class Segmented final : public KitFrame
{
public:
    Segmented(KitContext&, DesignRect, Binding&, Token accent);
    void draw(visage::Canvas&) override;
    void mouseDown(const visage::MouseEvent&) override;
    void mouseEnter(const visage::MouseEvent&) override;
private:
    Binding& binding_;
    Token accent_;
};

// Label above a box; click opens a visage::PopupMenu of binding.choices().
class Dropdown final : public KitFrame
{
public:
    Dropdown(KitContext&, DesignRect box, Binding&, Token accent);   // box = the clickable field
    void draw(visage::Canvas&) override;
    void mouseDown(const visage::MouseEvent&) override;
    void mouseEnter(const visage::MouseEvent&) override;
    static constexpr float kLabelSpace = 14.0f;
private:
    Binding& binding_;
    Token accent_;
};

class Toggle final : public KitFrame
{
public:
    Toggle(KitContext&, DesignRect, Binding&, Token accent);
    void draw(visage::Canvas&) override;
    void mouseDown(const visage::MouseEvent&) override;
    void mouseEnter(const visage::MouseEvent&) override;
private:
    Binding& binding_;
    Token accent_;
};

// Dark readout: "392.00" large + unit, secondary text in the accent colour. Double-click = type.
class Readout final : public KitFrame
{
public:
    Readout(KitContext&, DesignRect, Binding&, Token accent, float mainSize = 20.0f);
    void draw(visage::Canvas&) override;
    void mouseDown(const visage::MouseEvent&) override;
    void mouseEnter(const visage::MouseEvent&) override;
private:
    Binding& binding_;
    Token accent_;
    float size_;
};

class FineSlider final : public KitFrame
{
public:
    FineSlider(KitContext&, DesignRect, Binding&, Token accent);
    void draw(visage::Canvas&) override;
    void mouseDown(const visage::MouseEvent&) override;
    void mouseDrag(const visage::MouseEvent&) override;
    void mouseUp(const visage::MouseEvent&) override;
private:
    float valueAt(const visage::MouseEvent&) const;
    Binding& binding_;
    Token accent_;
    bool dragging_ = false;
};

// Module panel: surface + dot grid, hatched title band, numbered badge, glyph, registration marks.
class Module final : public KitFrame
{
public:
    Module(KitContext&, DesignRect, std::string title, std::string badge, Token accent, Glyph = Glyph::None, std::string right = {});
    void draw(visage::Canvas&) override;
    std::function<void(Painter&, float w, float h)> content;   // static artwork drawn on the panel
    std::function<std::string()> titleProvider, rightProvider;  // dynamic title / right text (optional)
    static constexpr float kTitleBand = 22.0f;
private:
    std::string title_, badge_, right_;
    Token accent_;
    Glyph glyph_;
};

// Dark display: rounded screen, 24 px grid, fine dot texture. Content drawn by onDraw/children.
class Screen : public KitFrame
{
public:
    Screen(KitContext&, DesignRect);
    void draw(visage::Canvas&) override;
    std::function<void(Painter&, float w, float h)> content;   // drawn after the background
};

// Segmented level meter (L/R + scale) inside a screen.
class Meter final : public KitFrame
{
public:
    Meter(KitContext&, DesignRect, int channels = 2);
    void setLevels(std::vector<float> levels) { levels_ = std::move(levels); redraw(); }
    void draw(visage::Canvas&) override;
private:
    std::vector<float> levels_;
};
}
