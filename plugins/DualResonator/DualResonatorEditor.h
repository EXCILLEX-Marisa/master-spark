#pragma once
#include "DualResonatorProcessor.h"
#include "ParameterControl.h"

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
private:
    class EnginePage;
    void timerCallback() override;
    void choosePreset(bool save);
    void showSettings();
    void refreshContext();
    // 0.6.21 UI 缩放：六档（75/90/100/110/125/150%）。
    // "把当前大小存为全局默认" 写入用户应用数据目录（本机所有实例永久生效）；
    // 缩放本身不写入工程状态。
    void applyUiScale();
    void setUiScale(float scale);
    void storeGlobalScale();
    std::unique_ptr<juce::PropertiesFile> globalProps_;
    float uiScale_ = 1.0f;
    DualResonatorProcessor& processor_;
    ResonatorLookAndFeel lookAndFeel_;
    std::unique_ptr<juce::TooltipWindow> tooltips_;
    juce::TextButton resetButton_ {"Reset"}, loadButton_ {"Load"}, saveButton_ {"Save"}, settingsButton_ {"Settings"};
    juce::TextButton resochordTab_ {"Resochord"}, modalTab_ {"ModalSynth"};
    std::unique_ptr<ParameterControl> blendControl_, mixControl_, outputControl_, limiterControl_, bypassControl_;
    std::unique_ptr<EnginePage> resochordPage_, modalPage_;
    std::unique_ptr<juce::FileChooser> chooser_;
    bool showingModal_ = false;
    int skin_ = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DualResonatorEditor)
};
