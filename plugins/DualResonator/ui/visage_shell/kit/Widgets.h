#pragma once
// Production Visage controls draw in design units and use Binding for parameter access.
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
    virtual void cancelInteraction() {}
    void setDesignRect(DesignRect r) { rect_ = r; layout(); }
    void layout() { setBounds(rect_.x * ctx_.k, rect_.y * ctx_.k, rect_.w * ctx_.k, rect_.h * ctx_.k); }
protected:
    float designX(const visage::MouseEvent& e) const { return e.position.x / ctx_.k; }
    float designY(const visage::MouseEvent& e) const { return e.position.y / ctx_.k; }
    DesignRect toRoot(DesignRect local) const { return { rect_.x + local.x, rect_.y + local.y, local.w, local.h }; }
    KitContext& ctx_;
    DesignRect rect_;
};

enum class ControlFace { Arc, CompactArc, Morph, Position, Steps, BlendRing, BlendTrack };

// Continuous parameter control with the same drag and typed-entry contract for each face.
class Knob final : public KitFrame
{
public:
    Knob(KitContext&, DesignRect, Binding&, Token accent, ControlFace = ControlFace::Arc, int stations = 0, bool jumpOnTrack = false);
    void draw(visage::Canvas&) override;
    void mouseDown(const visage::MouseEvent&) override;
    void mouseDrag(const visage::MouseEvent&) override;
    void mouseUp(const visage::MouseEvent&) override;
    void mouseEnter(const visage::MouseEvent&) override;
    void mouseExit(const visage::MouseEvent&) override;
    void cancelInteraction() override;
    bool isDragging() const noexcept { return dragging_; }
    void setPreviewState(bool hover, bool active, bool focus) { hover_ = hover; previewActive_ = active; previewFocus_ = focus; }   // kit board states
    bool keyPress(const visage::KeyEvent&) override;
    void focusChanged(bool focused, bool) override;
private:
    float arcRadius() const noexcept;
    float arcY() const noexcept;
    float cx() const noexcept { return rect_.w * 0.5f; }
    DesignRect valueBox() const;
    Token accent_;
    ControlFace face_;
    int stations_ = 0;
    bool jumpOnTrack_ = false;
    Binding& binding_;
    bool hover_ = false, dragging_ = false, previewActive_ = false, previewFocus_ = false;
    float startX_ = 0, startY_ = 0, startValue_ = 0;
};

class Segmented final : public KitFrame
{
public:
    Segmented(KitContext&, DesignRect, Binding&, Token accent);
    void draw(visage::Canvas&) override;
    void mouseDown(const visage::MouseEvent&) override;
    void mouseEnter(const visage::MouseEvent&) override;
    bool keyPress(const visage::KeyEvent&) override;
    void focusChanged(bool, bool) override { redraw(); }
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
    bool keyPress(const visage::KeyEvent&) override;
    void focusChanged(bool, bool) override { redraw(); }
    static constexpr float kLabelSpace = 14.0f;
private:
    void openMenu();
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
    bool keyPress(const visage::KeyEvent&) override;
    void focusChanged(bool, bool) override { redraw(); }
private:
    void flip();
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
    void cancelInteraction() override;
    void mouseEnter(const visage::MouseEvent&) override;
private:
    float valueAt(const visage::MouseEvent&) const;
    Binding& binding_;
    Token accent_;
    bool dragging_ = false;
    float startX_ = 0, startValue_ = 0;
};

// Section title and optional data or diagram.
class Module final : public KitFrame
{
public:
    Module(KitContext&, DesignRect, std::string title, Token accent, Glyph = Glyph::None, std::string right = {});
    void draw(visage::Canvas&) override;
    std::function<void(Painter&, float w, float h)> content;   // static artwork drawn on the panel
    std::function<std::string()> titleProvider, rightProvider;  // dynamic title / right text (optional)
private:
    std::string title_, right_;
    Token accent_;
    Glyph glyph_;
};

// Read-only drawing area.
class Screen : public KitFrame
{
public:
    Screen(KitContext&, DesignRect);
    void draw(visage::Canvas&) override;
    std::function<void(Painter&, float w, float h)> content;   // drawn after the background
};

}
