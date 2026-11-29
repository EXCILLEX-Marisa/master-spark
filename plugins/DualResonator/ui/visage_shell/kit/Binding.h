#pragma once
// Parameter-facing interface of every kit widget. The kit never sees JUCE: the plugin implements
// this over ms::model::ControlModel (ui/ControlModelBinding.*); demos and tests use StaticBinding.
#include <optional>
#include <string>
#include <vector>

namespace ms::ui::kit
{
struct DesignRect { float x = 0, y = 0, w = 0, h = 0; };

class Binding
{
public:
    virtual ~Binding() = default;
    virtual float normalised() const = 0;               // 0..1
    virtual float plainValue() const { return normalised(); }
    virtual std::optional<float> zeroPosition() const { return std::nullopt; }
    virtual bool visible() const { return true; }
    virtual std::string label() const = 0;              // short title drawn by the widget
    virtual std::string valueText() const = 0;          // "-7.2 dB", "Plate / Beam 0.37"
    virtual std::string secondaryText() const { return {}; }   // readout sub line, e.g. "G4 +0"
    virtual std::string help() const { return {}; }     // status-bar help text
    virtual bool enabled() const { return true; }
    virtual bool inputError() const { return false; }
    // One begin/end pair per drag; set() may be called any number of times in between.
    virtual void begin() = 0;
    virtual void set(float normalised) = 0;
    virtual void end() = 0;
    virtual void reset() = 0;                           // physical default, with its own gesture pair
    // Choices (segmented / dropdown). Index into choices(); -1 = nothing selected.
    virtual std::vector<std::string> choices() const { return {}; }
    virtual int choiceIndex() const { return -1; }
    virtual std::string placeholder() const { return {}; }
    virtual void selectChoice(int /*index*/) {}         // writes with its own gesture pair
    // Typed entry: the host opens a native EDIT over this rect (widget-local design coords
    // already offset into the root frame's design space).
    virtual void requestTextEdit(DesignRect) {}
};

// In-memory binding for the kit board, snapshots and interaction tests. Records gestures.
class StaticBinding final : public Binding
{
public:
    StaticBinding(std::string label, float value, std::string text = {}) : label_(std::move(label)), value_(value), text_(std::move(text)) {}
    StaticBinding& withChoices(std::vector<std::string> items, int index) { choices_ = std::move(items); index_ = index; return *this; }
    StaticBinding& withPlainValue(float plain) { plain_ = plain; return *this; }
    StaticBinding& withSecondary(std::string s) { secondary_ = std::move(s); return *this; }
    StaticBinding& disabled() { enabled_ = false; return *this; }
    StaticBinding& setVisible(bool visible) { visible_ = visible; return *this; }
    StaticBinding& withRange(float low, float high) { low_ = low; high_ = high; return *this; }
    StaticBinding& withInputError() { error_ = true; return *this; }

    float normalised() const override { return value_; }
    float plainValue() const override { return index_ < 0 ? plain_.value_or(low_ + (high_ - low_) * value_) : static_cast<float>(index_); }
    std::optional<float> zeroPosition() const override
    {
        if (low_ < 0 && high_ > 0) return -low_ / (high_ - low_);
        return std::nullopt;
    }
    bool visible() const override { return visible_; }
    std::string label() const override { return label_; }
    std::string valueText() const override { return text_; }
    std::string secondaryText() const override { return secondary_; }
    bool enabled() const override { return enabled_; }
    bool inputError() const override { return error_; }
    void begin() override { ++begins; }
    void set(float v) override { value_ = v < 0 ? 0 : (v > 1 ? 1 : v); ++sets; }
    void end() override { ++ends; }
    void reset() override { ++resets; value_ = defaultValue; }
    std::vector<std::string> choices() const override { return choices_; }
    int choiceIndex() const override { return index_; }
    void selectChoice(int index) override { index_ = index; ++selections; }
    void requestTextEdit(DesignRect r) override { ++textEdits; lastEditRect = r; }

    int begins = 0, sets = 0, ends = 0, resets = 0, selections = 0, textEdits = 0;
    float defaultValue = 0.0f;
    DesignRect lastEditRect;
private:
    std::string label_;
    float value_, low_ = 0.0f, high_ = 1.0f;
    std::string text_, secondary_;
    std::optional<float> plain_;
    std::vector<std::string> choices_;
    int index_ = -1;
    bool enabled_ = true, visible_ = true, error_ = false;
};
}
