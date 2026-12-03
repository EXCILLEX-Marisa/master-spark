#pragma once
// JUCE view of one ms::model::ControlModel. Rendering and native text entry only: value text,
// parsing, gestures, tooltips, choice items, bounds, visibility and enablement all come from the
// model (plugins/DualResonator/ui/model). Replaced by Visage widgets in P2-P5.
#include "ResonatorLookAndFeel.h"
#include "NativeValueEditor.h"
#include "ui/model/ControlModel.h"
#include <juce_audio_processors/juce_audio_processors.h>

class ParameterControl final : public juce::Component
{
public:
    using Style = ms::model::Style;
    ParameterControl(juce::AudioProcessorValueTreeState&, ms::model::ControlModel&);
    ~ParameterControl() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void enablementChanged() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

    // Pull bounds, style, visibility, enablement and contextual choices from the model.
    // Hiding or disabling a control closes its native edit.
    void syncFromModel();
    ms::model::ControlModel& model() noexcept { return model_; }
    const juce::String& parameterId() const noexcept { return model_.parameterId(); }

    // Native numeric entry (view-level: needs a peer for the Win32 EDIT).
    void beginEdit();
    bool commitText(const juce::String&);   // model.commitText + close/keep the native edit
    void cancelEdit();
    bool isEditing() const noexcept { return editing_; }
    juce::Rectangle<int> valueBounds() const noexcept { return readout_.getBounds(); }
    void* nativeEditorHandle() const noexcept { return editor_.nativeHandle(); }

private:
    void applyStyle();
    void updateReadout();
    void rebuildChoices();
    ms::model::ControlModel& model_;
    juce::Slider slider_;
    juce::ComboBox combo_;
    juce::ToggleButton toggle_;
    juce::TextButton readout_;
    NativeValueEditor editor_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonAttachment_;
    Style appliedStyle_;
    int choiceRevision_ = -1;
    bool editing_ = false;
    bool railGesture_ = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ParameterControl)
};
