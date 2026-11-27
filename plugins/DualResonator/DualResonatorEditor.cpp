#include "DualResonatorEditor.h"
#if MS_ENABLE_VISAGE
#include "VisageHostComponent.h"
#endif
#include <cmath>

using ms::model::EditorModel;

// JUCE view of one engine page. Controls, their bounds, visibility and enablement come from the
// EditorModel; this class draws the page chrome and owns the selector buttons.
class DualResonatorEditor::EnginePage final : public juce::Component
{
public:
    EnginePage(DualResonatorProcessor& processor, EditorModel& model, bool modal,
               std::function<void(int)> onSelect)
        : processor_(processor), model_(model), modal_(modal), onSelect_(std::move(onSelect))
    {
        setComponentID(modal ? EditorModel::kModalPage : EditorModel::kResochordPage);
        for (auto* control : model_.pageControls(getComponentID()))
        {
            auto view = std::make_unique<ParameterControl>(processor_.apvts, *control);
            addAndMakeVisible(*view);
            views_.push_back(std::move(view));
        }
        if (modal)
        {
            const std::array<const char*, 2> names {"Sound", "MIDI Exciter"};
            for (size_t section = 0; section < names.size(); ++section)
            {
                auto& button = sectionButtons_[section];
                button.setButtonText(names[section]);
                button.setComponentID("modal.section." + juce::String(static_cast<int>(section)));
                button.getProperties().set("modal", true);
                button.setTooltip("Show " + juce::String(names[section]) + " controls. Navigation does not change the sound.");
                button.onClick = [this, section] { onSelect_(static_cast<int>(section)); };
                addAndMakeVisible(button);
            }
        }
        else
        {
            for (int string = 0; string < 6; ++string)
            {
                const auto number = juce::String(string + 1);
                auto& select = stringButtons_[static_cast<size_t>(string)];
                select.setButtonText("STRING " + number);
                select.setComponentID("reso.select." + number);
                select.setTooltip("Edit string " + number + " frequency, feedback, damping and detune. Selection is not solo and does not change the sound.");
                select.onClick = [this, string] { onSelect_(string); };
                addAndMakeVisible(select);
            }
        }
        sync();
    }

    ParameterControl* find(const juce::String& id) const
    {
        for (const auto& view : views_) if (view->parameterId() == id) return view.get();
        return nullptr;
    }

    void cancelEdits() { for (auto& view : views_) view->cancelEdit(); }

    void cancelStringEdits()
    {
        for (int string = 0; string < 6; ++string)
            for (int field = 0; field < 6; ++field)
                if (auto* view = find(model_.stringControl(string, field).parameterId())) view->cancelEdit();
    }

    void sync()
    {
        for (auto& view : views_) view->syncFromModel();
        if (modal_)
            for (size_t index = 0; index < sectionButtons_.size(); ++index)
                sectionButtons_[index].setToggleState(static_cast<int>(index) == model_.modalSection(), juce::dontSendNotification);
        else
        {
            for (size_t index = 0; index < stringButtons_.size(); ++index)
                stringButtons_[index].setToggleState(static_cast<int>(index) == model_.selectedString(), juce::dontSendNotification);
            for (size_t index = 0; index < frequencies_.size(); ++index)
            {
                const float published = processor_.getStringHz(static_cast<int>(index));
                const float frequency = published > 0 ? published
                    : processor_.apvts.getRawParameterValue("reso_c" + juce::String(static_cast<int>(index) + 1) + "Freq")->load();
                if (frequency != frequencies_[index]) { frequencies_[index] = frequency; repaint(); }
            }
        }
        if (revision_ != model_.layoutRevision()) { revision_ = model_.layoutRevision(); repaint(); }
    }

    void visibilityChanged() override
    {
        if (!isVisible()) cancelEdits();
    }

    void resized() override
    {
        if (modal_)
            for (size_t index = 0; index < sectionButtons_.size(); ++index)
                sectionButtons_[index].setBounds(12 + static_cast<int>(index) * 166, 94, 158, 30);
        else
            for (size_t string = 0; string < stringButtons_.size(); ++string)
                stringButtons_[string].setBounds(8 + static_cast<int>(string) * 732 / 6 + 4, 110, 114, 27);
        sync();
    }

    void paint(juce::Graphics& graphics) override
    {
        const auto& colors = static_cast<ResonatorLookAndFeel&>(getLookAndFeel()).palette();
        graphics.fillAll(colors.canvas);
        graphics.setColour(colors.panel);
        if (modal_)
        {
            const int selected = model_.modalSection(), modalModel = juce::jlimit(0, 2, model_.modalModel());
            graphics.fillRoundedRectangle(8.0f, 138.0f, selected == 0 ? 724.0f : 524.0f, 382.0f, 6.0f);
            graphics.fillRoundedRectangle(selected == 0 ? 744.0f : 544.0f, 138.0f, selected == 0 ? 304.0f : 504.0f, 382.0f, 6.0f);
            graphics.setColour(colors.modal);
            graphics.setFont(ResonatorLookAndFeel::font(12.0f));
            static const char* titles[] {"MODAL BODY", "LEGACY STRINGS", "LEGACY GRID MEMBRANE"};
            graphics.drawText(selected == 0 ? titles[modalModel] : "MIDI EXCITER", 24, 148, 400, 22, juce::Justification::centredLeft);
            graphics.drawText(selected == 0 ? "DRIVE / INPUT FILTER" : "MIDI EXPRESSION", selected == 0 ? 764 : 568, 148, 260, 22,
                              juce::Justification::centredLeft);
            graphics.setColour(colors.muted);
            graphics.setFont(ResonatorLookAndFeel::font(11.5f));
            if (selected == 0 && modalModel == 0)
            {
                graphics.setColour(colors.border);
                graphics.drawHorizontalLine(416, 24, 716);
            }
            if (selected != 0)
            {
                graphics.drawText("Pulse / physical hammer", 24, 178, 480, 22, juce::Justification::centredLeft);
                graphics.drawText("Hammer blends the pulse into physical contact.", 24, 464, 480, 22, juce::Justification::centredLeft);
                graphics.drawText("Hardness shapes the hammer's attack.", 24, 486, 480, 22, juce::Justification::centredLeft);
                graphics.drawText(modalModel == 0 ? "Velocity changes the body's brightness." : "Pitch follows the common Pitch mode above.",
                                  568, 420, 452, 22, juce::Justification::centredLeft);
                graphics.drawText(modalModel == 0 ? "Works with the MIDI exciter on or off." : "This model has no velocity brightness control.",
                                  568, 446, 452, 22, juce::Justification::centredLeft);
            }
        }
        else
        {
            const int selectedString = model_.selectedString();
            graphics.fillRoundedRectangle(756.0f, 108.0f, 288.0f, 330.0f, 6.0f);
            graphics.setColour(colors.strings);
            graphics.setFont(ResonatorLookAndFeel::font(12.0f));
            graphics.drawText("STRING " + juce::String(selectedString + 1), 772, 109, 250, 22, juce::Justification::centredLeft);
            for (int string = 0; string < 6; ++string)
            {
                const int left = 8 + string * 122;
                graphics.setColour(string == selectedString ? colors.raised : colors.panel);
                graphics.fillRoundedRectangle(static_cast<float>(left + 1), 108.0f, 120.0f, 240.0f, 4.0f);
                const float frequency = frequencies_[static_cast<size_t>(string)];
                const int note = frequency > 0.0f ? juce::roundToInt(69.0 + 12.0 * std::log2(frequency / 440.0f)) : 0;
                graphics.setColour(colors.text);
                graphics.setFont(ResonatorLookAndFeel::font(11.5f));
                const auto pitch = juce::MidiMessage::getMidiNoteName(juce::jlimit(0, 127, note), true, true, 4);
                const auto hz = frequency >= 1000.0f ? juce::String(frequency / 1000.0f, 2) + "k" : juce::String(frequency, 1);
                graphics.drawText(pitch + " / " + hz, left + 4, 143, 114, 23, juce::Justification::centred);
            }
        }
    }

private:
    DualResonatorProcessor& processor_;
    EditorModel& model_;
    const bool modal_;
    std::function<void(int)> onSelect_;
    std::vector<std::unique_ptr<ParameterControl>> views_;
    std::array<juce::TextButton, 2> sectionButtons_;
    std::array<juce::TextButton, 6> stringButtons_;
    std::array<float, 6> frequencies_ {};
    int revision_ = -1;
};

DualResonatorEditor::DualResonatorEditor(DualResonatorProcessor& processor)
    : AudioProcessorEditor(processor), processor_(processor),
      model_(std::make_unique<EditorModel>(processor.apvts))
{
    resochordPage_ = std::make_unique<EnginePage>(processor, *model_, false, [this](int string) { selectString(string); });
    modalPage_ = std::make_unique<EnginePage>(processor, *model_, true, [this](int section) { showSection(true, section); });
    setLookAndFeel(&lookAndFeel_);
    setComponentID("resonatorEditor");
    for (auto* button : {&resetButton_, &loadButton_, &saveButton_, &settingsButton_, &resochordTab_, &modalTab_}) addAndMakeVisible(*button);
    resetButton_.setComponentID("reset"); loadButton_.setComponentID("load");
    saveButton_.setComponentID("save"); settingsButton_.setComponentID("settings");
    resetButton_.setTooltip("Reset the running state: clears resonator tails and MIDI state to cut infinite sustains. Parameters are not changed.");
    loadButton_.setTooltip("Load a MASTER SPARK .resonator sound preset. The current appearance is retained.");
    saveButton_.setTooltip("Save sound parameters as a .resonator preset.");
    settingsButton_.setTooltip("Appearance for this instance, and UI Scale (75-150%). The current scale can be stored as the permanent global default for all instances.");
    resochordTab_.setTooltip("Show string resonator controls. At a Blend endpoint the idle engine sleeps to save CPU.");
    modalTab_.setTooltip("Show modal resonator controls. At a Blend endpoint the idle engine sleeps to save CPU.");
    // 0.6.21: Reset 只重置运行状态（清尾音与 MIDI 状态、切断永久延音），
    // 不再改动任何参数——参数恢复用预设或宿主默认。
    resetButton_.onClick = [this]
    {
        processor_.reset();
        refreshContext();
    };
    loadButton_.onClick = [this] { choosePreset(false); };
    saveButton_.onClick = [this] { choosePreset(true); };
    settingsButton_.onClick = [this] { showSettings(); };
    for (auto* control : model_->pageControls(EditorModel::kEditorPage))
    {
        globalViews_.push_back(std::make_unique<ParameterControl>(processor_.apvts, *control));
        addAndMakeVisible(*globalViews_.back());
    }
    modalTab_.getProperties().set("modal", true);
    resochordTab_.onClick = [this] { showEnginePage(false); };
    modalTab_.onClick = [this] { showEnginePage(true); };
    addAndMakeVisible(*resochordPage_); addAndMakeVisible(*modalPage_);
    skin_ = processor_.getEditorPreferences().skin;
    lookAndFeel_.setSkin(skin_);
    showEnginePage(false);
    setResizable(false, false);
    // JUCE Standalone also applies the editor's constrainer to its outer window. Its content
    // is already transformed by UI Scale, so constraining it to 1080 x 720 clips that content.
    // resized() still enforces the fixed logical editor size and the window is non-resizable.
    if (processor_.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        setConstrainer(nullptr);
    else
        setResizeLimits(DualResonatorProcessor::editorWidth, DualResonatorProcessor::editorHeight,
            DualResonatorProcessor::editorWidth, DualResonatorProcessor::editorHeight);
    setSize(DualResonatorProcessor::editorWidth, DualResonatorProcessor::editorHeight);
    tooltips_ = std::make_unique<juce::TooltipWindow>(this, 350);
    {
        // 0.6.21: 全局 UI 缩放默认值存用户应用数据目录（跨实例、跨工程永久生效）。
        juce::PropertiesFile::Options options;
        options.applicationName = "MASTER SPARK";
        options.folderName = "Miawy";
        options.filenameSuffix = ".settings";
        options.commonToAllUsers = false;
        options.ignoreCaseOfKeyNames = true;
        globalProps_ = std::make_unique<juce::PropertiesFile>(options);
        setUiScale(static_cast<float>(globalProps_->getDoubleValue("uiScale", 1.0)));
    }
#if MS_ENABLE_VISAGE
    {
        VisageHostComponent::Bridge bridge;
        bridge.onCommand = [this](ms::ui::Command command)
        {
            switch (command)
            {
                case ms::ui::Command::Load: choosePreset(false); break;
                case ms::ui::Command::Save: choosePreset(true); break;
                case ms::ui::Command::Clear: processor_.reset(); refreshContext(); break;
                case ms::ui::Command::Settings: showSettings(); break;
                case ms::ui::Command::ShowMaster: model_->showMasterPage(); break;
                case ms::ui::Command::ShowResochord: showEnginePage(false); break;
                case ms::ui::Command::ShowModal: showEnginePage(true); break;
                case ms::ui::Command::PresetPrevious: case ms::ui::Command::PresetNext: break;   // handled by the host
            }
        };
        bridge.onSelectString = [this](int string) { selectString(string); };
        bridge.skin = [this] { return skin_; };
        bridge.uiScalePercent = [this] { return juce::roundToInt(uiScale_ * 100.0f); };
        visageHost_ = std::make_unique<VisageHostComponent>(processor_, *model_, std::move(bridge));
        addAndMakeVisible(*visageHost_);   // last child: covers the JUCE editor when rendering
        visageHost_->setBounds(getLocalBounds());
        const auto renderer = juce::SystemStats::getEnvironmentVariable("MASTER_SPARK_RENDERER", {});
        visageHost_->setRenderingRequested(!renderer.equalsIgnoreCase("juce"));
    }
#endif
    startTimerHz(15);
}

DualResonatorEditor::~DualResonatorEditor()
{
    stopTimer();
#if MS_ENABLE_VISAGE
    visageHost_.reset();   // destroy the GPU window before the components it overlays
#endif
    setLookAndFeel(nullptr);
}

#if MS_ENABLE_VISAGE
void DualResonatorEditor::setVisageRendererRequested(bool requested)
{
    if (visageHost_ == nullptr) return;
    visageHost_->setRenderingRequested(requested);
    tooltips_.reset();   // JUCE tooltips track components hidden under the GPU window
    if (!visageHost_->isRendering()) tooltips_ = std::make_unique<juce::TooltipWindow>(this, 350);
}

bool DualResonatorEditor::isVisageRendering() const noexcept { return visageHost_ != nullptr && visageHost_->isRendering(); }
#endif

ParameterControl* DualResonatorEditor::viewFor(const juce::String& parameterId) const
{
    for (const auto& view : globalViews_) if (view->parameterId() == parameterId) return view.get();
    if (auto* view = resochordPage_->find(parameterId)) return view;
    return modalPage_->find(parameterId);
}

void DualResonatorEditor::setSkin(int skin)
{
    skin_ = juce::jlimit(0, 1, skin);
    auto preferences = processor_.getEditorPreferences(); preferences.skin = skin_; processor_.setEditorPreferences(preferences);
    lookAndFeel_.setSkin(skin_); sendLookAndFeelChange(); repaint();
}

void DualResonatorEditor::syncViews()
{
    const bool modal = model_->showingModal();
    resochordPage_->setVisible(!modal); modalPage_->setVisible(modal);
    resochordTab_.setToggleState(!modal, juce::dontSendNotification); modalTab_.setToggleState(modal, juce::dontSendNotification);
    for (auto& view : globalViews_) view->syncFromModel();
    resochordPage_->sync();
    modalPage_->sync();
    if (syncedRevision_ != model_->layoutRevision()) { syncedRevision_ = model_->layoutRevision(); repaint(); }
}

void DualResonatorEditor::showEnginePage(bool modal)
{
    model_->showEnginePage(modal);
    syncViews();
}

void DualResonatorEditor::showSection(bool modal, int section)
{
    if (modal) modalPage_->cancelEdits();   // section switch closes any open edit on that page
    model_->showSection(modal, section);
    syncViews();
}

void DualResonatorEditor::selectString(int string)
{
    resochordPage_->cancelStringEdits();
    model_->selectString(string);
    syncViews();
}

int DualResonatorEditor::selectedString() const noexcept { return model_->selectedString(); }

void DualResonatorEditor::refreshContext()
{
    model_->refreshContext();
    syncViews();
}

void DualResonatorEditor::timerCallback()
{
    const int requestedSkin = processor_.getEditorPreferences().skin;
    if (requestedSkin != skin_) { skin_ = requestedSkin; lookAndFeel_.setSkin(skin_); sendLookAndFeelChange(); repaint(); }
    refreshContext();
#if MS_ENABLE_VISAGE
    if (visageHost_ != nullptr)
    {
        visageHost_->refresh();
        // Attachment can fail late (no D3D11 device): fall back to the JUCE tooltips.
        if (visageHost_->isRendering() == (tooltips_ != nullptr))
            tooltips_ = visageHost_->isRendering() ? nullptr : std::make_unique<juce::TooltipWindow>(this, 350);
    }
#endif
}

void DualResonatorEditor::visibilityChanged()
{
#if MS_ENABLE_VISAGE
    if (visageHost_ != nullptr) visageHost_->refresh();
#endif
}

void DualResonatorEditor::resized()
{
    if (getWidth() != DualResonatorProcessor::editorWidth || getHeight() != DualResonatorProcessor::editorHeight)
    {
        setSize(DualResonatorProcessor::editorWidth, DualResonatorProcessor::editorHeight);
        return;
    }
    if (resochordPage_ == nullptr) return;
    resetButton_.setBounds(760, 14, 66, 30); loadButton_.setBounds(833, 14, 66, 30);
    saveButton_.setBounds(906, 14, 66, 30); settingsButton_.setBounds(979, 14, 81, 30);
    resochordTab_.setBounds(20, 61, 150, 28); modalTab_.setBounds(178, 61, 150, 28);
    const juce::Rectangle<int> page(EditorModel::kPageX, EditorModel::kPageY, EditorModel::kPageWidth, EditorModel::kPageHeight);
    resochordPage_->setBounds(page); modalPage_->setBounds(page);
    for (auto& view : globalViews_) view->syncFromModel();
#if MS_ENABLE_VISAGE
    if (visageHost_ != nullptr) visageHost_->setBounds(getLocalBounds());
#endif
}

void DualResonatorEditor::paint(juce::Graphics& graphics)
{
    const auto& colors = lookAndFeel_.palette(); graphics.fillAll(colors.canvas);
    graphics.setColour(colors.text); graphics.setFont(ResonatorLookAndFeel::font(20.0f));
    graphics.drawText("MASTER SPARK", 20, 13, 200, 31, juce::Justification::centredLeft);
    graphics.setColour(colors.muted); graphics.setFont(ResonatorLookAndFeel::font(11.0f));
    graphics.drawText(JucePlugin_VersionString, 225, 13, 75, 31, juce::Justification::centredLeft);
    graphics.setColour(colors.border); graphics.drawHorizontalLine(54, 20.0f, 1060.0f);
    graphics.setColour(colors.panel); graphics.fillRoundedRectangle(16.0f, 634.0f, 1048.0f, 80.0f, 6.0f);
}

void DualResonatorEditor::showSettings()
{
    juce::PopupMenu menu; menu.setLookAndFeel(&lookAndFeel_);
    menu.addSectionHeader("Appearance / this instance");
#if MS_ENABLE_VISAGE
    if (isVisageRendering())
    {
        menu.addItem(1, "Carbon", true, skin_ == 0);
        menu.addItem(2, "Limestone", true, skin_ == 1);
    }
    else
#endif
    {
        menu.addItem(1, "Graphite / Sea Glass", true, skin_ == 0);
        menu.addItem(2, "Neutral / Warm Porcelain", true, skin_ == 1);
    }
    menu.addSeparator();
    menu.addSectionHeader("UI Scale / this instance");
    const float scales[] = { 0.75f, 0.90f, 1.00f, 1.10f, 1.25f, 1.50f };
    for (int i = 0; i < 6; ++i)
        menu.addItem(10 + i, juce::String(juce::roundToInt(scales[i] * 100.0f)) + "%", true,
                     std::fabs(uiScale_ - scales[i]) < 0.001f);
    menu.addItem(20, "Set current scale as global default (all instances, permanent)",
                 std::fabs(uiScale_ - 1.0f) > 0.001f || globalProps_ == nullptr
                     || std::fabs(globalProps_->getDoubleValue("uiScale", 1.0) - uiScale_) > 0.001f);
#if MS_ENABLE_VISAGE
    if (visageHost_ != nullptr)
    {
        menu.addSeparator();
        menu.addSectionHeader("Renderer / this instance (P0 spike)");
        menu.addItem(30, visageHost_->lastAttachFailed() ? "Visage (GPU window failed to start - using JUCE)"
                                                         : "Visage preview", true, visageHost_->isRendering());
        menu.addItem(31, "JUCE (current editor)", true, !visageHost_->isRendering());
    }
#endif
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(settingsButton_),
        [safe = juce::Component::SafePointer<DualResonatorEditor>(this)](int result)
        {
            if (safe == nullptr) return;
            if (result == 1 || result == 2) { safe->setSkin(result - 1); return; }
#if MS_ENABLE_VISAGE
            if (result == 30 || result == 31) { safe->setVisageRendererRequested(result == 30); return; }
#endif
            static constexpr float kScales[] = { 0.75f, 0.90f, 1.00f, 1.10f, 1.25f, 1.50f };
            if (result >= 10 && result < 16) { safe->setUiScale(kScales[result - 10]); return; }
            if (result == 20) safe->storeGlobalScale();
        });
}

// 0.6.21 UI 缩放：setTransform 缩放整个编辑器，宿主窗口随比例变化。
void DualResonatorEditor::applyUiScale()
{
    setTransform(std::fabs(uiScale_ - 1.0f) < 0.001f
        ? juce::AffineTransform()
        : juce::AffineTransform::scale(uiScale_));
}

void DualResonatorEditor::setUiScale(float scale)
{
    scale = juce::jlimit(0.75f, 1.5f, scale);
    if (std::fabs(scale - uiScale_) < 0.001f) return;
    uiScale_ = scale;
    applyUiScale();
    repaint();
}

void DualResonatorEditor::storeGlobalScale()
{
    if (globalProps_ == nullptr) return;
    globalProps_->setValue("uiScale", static_cast<double>(uiScale_));
    globalProps_->saveIfNeeded();
}

void DualResonatorEditor::choosePreset(bool save)
{
    chooser_ = std::make_unique<juce::FileChooser>(save ? "Save MASTER SPARK preset" : "Load MASTER SPARK preset", juce::File{}, "*.resonator");
    const int flags = save ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting
                          : juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    chooser_->launchAsync(flags, [safe = juce::Component::SafePointer<DualResonatorEditor>(this), save](const juce::FileChooser& chooser)
    {
        if (safe == nullptr) return;
        auto file = chooser.getResult(); if (file == juce::File{}) return;
        bool success = false; juce::MemoryBlock state;
        if (save)
        {
            if (file.getFileExtension().isEmpty()) file = file.withFileExtension(".resonator");
            safe->processor_.getPresetInformation(state); success = file.replaceWithData(state.getData(), state.getSize());
        }
        else if (file.loadFileAsData(state)) success = safe->processor_.setPresetInformation(state.getData(), static_cast<int>(state.getSize()));
#if MS_ENABLE_VISAGE
        if (success && safe->visageHost_ != nullptr) safe->visageHost_->presetFileLoaded(file);
#endif
        if (!success) juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "MASTER SPARK preset", "Could not save or load this product's preset.");
    });
}
