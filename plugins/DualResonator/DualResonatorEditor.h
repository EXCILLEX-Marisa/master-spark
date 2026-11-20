#pragma once
#include "DualResonatorProcessor.h"
#include "ParameterControl.h"
#include "ui/model/EditorModel.h"
#ifndef MS_ENABLE_VISAGE
#define MS_ENABLE_VISAGE 0
#endif
#if MS_ENABLE_VISAGE
class VisageHostComponent;
#endif

// JUCE renderer of ms::model::EditorModel. All navigation, visibility, enable and layout rules
// live in the model (ui/model); this class and its pages only draw it and forward input.
class DualResonatorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DualResonatorEditor(DualResonatorProcessor&);
    ~DualResonatorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void showEnginePage(bool modal);
    void showSection(bool modal, int section);
    void selectString(int string);
    int selectedString() const noexcept;
    void setSkin(int skin);
    int getSkin() const noexcept { return skin_; }
    const ResonatorPalette& palette() const noexcept { return lookAndFeel_.palette(); }

    // Framework-neutral state for tests and the Visage renderer.
    ms::model::EditorModel& model() noexcept { return *model_; }
    // The JUCE view of one control: only for view-level checks (native EDIT, readout hit box).
    ParameterControl* viewFor(const juce::String& parameterId) const;
#if MS_ENABLE_VISAGE
    // P0 spike: request the Visage renderer for this instance (off by default; the JUCE
    // controls stay alive underneath and remain the source of truth for the tests).
    void setVisageRendererRequested(bool);
    bool isVisageRendering() const noexcept;
#endif
private:
    class EnginePage;
    void timerCallback() override;
    void choosePreset(bool save);
    void showSettings();
    void refreshContext();
    void syncViews();
    // 0.6.21 UI 缩放：六档（75/90/100/110/125/150%）。
    // "把当前大小存为全局默认" 写入用户应用数据目录（本机所有实例永久生效）；
    // 缩放本身不写入工程状态。
    void applyUiScale();
    void setUiScale(float scale);
    void storeGlobalScale();
    std::unique_ptr<juce::PropertiesFile> globalProps_;
    float uiScale_ = 1.0f;
    DualResonatorProcessor& processor_;
    std::unique_ptr<ms::model::EditorModel> model_;
    ResonatorLookAndFeel lookAndFeel_;
    std::unique_ptr<juce::TooltipWindow> tooltips_;
    juce::TextButton resetButton_ {"Reset"}, loadButton_ {"Load"}, saveButton_ {"Save"}, settingsButton_ {"Settings"};
    juce::TextButton resochordTab_ {"Resochord"}, modalTab_ {"ModalSynth"};
    std::vector<std::unique_ptr<ParameterControl>> globalViews_;
    std::unique_ptr<EnginePage> resochordPage_, modalPage_;
    std::unique_ptr<juce::FileChooser> chooser_;
    int skin_ = 0;
    int syncedRevision_ = -1;
#if MS_ENABLE_VISAGE
    std::unique_ptr<VisageHostComponent> visageHost_;
#endif
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DualResonatorEditor)
};
