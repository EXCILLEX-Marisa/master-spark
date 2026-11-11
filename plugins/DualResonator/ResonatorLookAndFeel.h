#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

struct ResonatorPalette
{
    juce::Colour canvas, panel, raised, border, text, muted, strings, modal, warning;
    static ResonatorPalette forSkin(int skin);
};

class ResonatorLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    ResonatorLookAndFeel();
    static juce::Font font(float height);
    void setSkin(int skin);
    const ResonatorPalette& palette() const noexcept { return palette_; }
    juce::Typeface::Ptr getTypefaceForFont(const juce::Font&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    // 0.6.21: 悬停参数说明使用界面同款字体与配色。
    void drawTooltip(juce::Graphics&, const juce::String&, int, int) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider(juce::Graphics&, int, int, int, int, float, float, float,
                          juce::Slider::SliderStyle, juce::Slider&) override;
private:
    ResonatorPalette palette_ = ResonatorPalette::forSkin(0);
    juce::Typeface::Ptr typeface_;
};
