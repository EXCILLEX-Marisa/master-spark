#pragma once
#include "ResonatorLookAndFeel.h"
#include "NativeValueEditor.h"
#include <juce_audio_processors/juce_audio_processors.h>

class ParameterControl final : public juce::Component
{
public:
    enum class Style { Field, Channel, Frequency, Macro, Blend, Fader };
    ParameterControl(juce::AudioProcessorValueTreeState&, juce::String id, juce::String title, Style = Style::Field);
    ~ParameterControl() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void enablementChanged() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void refreshChoice();
    void setStyle(Style);
    juce::Rectangle<int> valueBounds() const noexcept { return readout_.getBounds(); }
    void* nativeEditorHandle() const noexcept { return editor_.nativeHandle(); }
    void beginEdit();
    bool commitText(const juce::String&);
    void cancelEdit();
    juce::String displayText() const;
    bool hasInputError() const noexcept { return inputError_; }
    const juce::String& parameterId() const noexcept { return id_; }
    juce::Slider& slider() noexcept { return slider_; }
    juce::ComboBox& combo() noexcept { return combo_; }
    juce::ToggleButton& toggle() noexcept { return toggle_; }
private:
    bool percentage() const;
    void updateReadout();
    void restoreDefault();
    juce::AudioProcessorValueTreeState& state_;
    juce::RangedAudioParameter& parameter_;
    const juce::String id_;
    juce::String title_;
    Style style_;
    juce::Slider slider_;
    juce::ComboBox combo_;
    juce::ToggleButton toggle_;
    juce::TextButton readout_;
    NativeValueEditor editor_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonAttachment_;
    bool editing_ = false, inputError_ = false;
    int choiceMode_ = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ParameterControl)
};
