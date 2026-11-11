#include "DualResonatorEditor.h"
#include <cmath>
#include <map>
#include <set>

namespace
{
using Style = ParameterControl::Style;
struct Field { const char* id; const char* title; };
using Fields = std::vector<Field>;
// These lists mirror the active DSP branches, not just the parameter names.
// Hiding a field never writes its parameter: switching models preserves presets
// and automation, and returning to a model restores its previous settings.
// 0.6.21: main knobs per model. Strings keeps Decay/Brightness (shared loop),
// Inharmonicity (dispersive main string) and Spread (sympathetic body).
const std::array<Fields, 3> modalMain {{
    {{"modal_shape", "Shape"}, {"modal_mat", "Material"}, {"modal_decay", "Decay"}, {"modal_bright", "Brightness"}},
    {{"modal_decay", "Decay"}, {"modal_bright", "Brightness"}, {"modal_inharm", "Inharmonicity"}, {"modal_spread", "Spread"}},
    {{"modal_decay", "Decay"}, {"modal_inharm", "Inharmonicity"}}
}};
const std::array<Fields, 3> modalSecondary {{
    {{"modal_stretch", "Structure"}, {"modal_spread", "Spread"}, {"modal_inharm", "Inharmonicity"}, {"modal_tension", "Tension"}},
    {},
    {{"modal_excite", "Excitation position"}, {"modal_hitY", "Strike position Y"}, {"modal_listen", "Listening position"}}
}};
const std::array<Fields, 3> modalDetail {{
    {{"modal_modes", "Modes"}, {"modal_excite", "Excitation position"}, {"modal_listen", "Listening position"},
     {"modal_stereo", "Odd / even stereo"}, {"modal_decEnv", "Decay envelope"}},
    {{"modal_pipe", "Pipe mode"}},
    {}
}};
const Fields modalInput {{"modal_harmonics", "Drive"}, {"modal_excFiltMode", "Input filter"},
    {"modal_excFiltCut", "Cutoff"}, {"modal_excShelfGain", "Shelf gain"}};
const Fields modalMidi {{"modal_exciter", "MIDI exciter"}, {"modal_excPitch", "Exciter pitch"},
    {"modal_hammer", "Hammer"}, {"modal_hardness", "Hardness"}, {"modal_velBright", "Velocity brightness"}};
}

class DualResonatorEditor::EnginePage final : public juce::Component
{
public:
    EnginePage(DualResonatorProcessor& processor, bool modal) : processor_(processor), modal_(modal)
    {
        setComponentID(modal ? "modalPage" : "resoPage");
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
                button.onClick = [this, section] { selectSection(static_cast<int>(section)); };
                addAndMakeVisible(button);
            }
            primary_ = {add("modal_scMode", "Pitch mode"), add("modal_scRoot", "Root"), add("modal_scType", "Scale"),
                add("modal_freq", "Frequency", Style::Frequency), add("modal_subMode", "Model")};
            const auto addUnique = [this](const Field& field, Style style)
            {
                if (modalControls_.find(field.id) == modalControls_.end())
                    modalControls_[field.id] = add(field.id, field.title, style);
            };
            for (const auto& group : modalMain) for (const auto& field : group) addUnique(field, Style::Macro);
            for (const auto& group : modalSecondary) for (const auto& field : group) addUnique(field, Style::Macro);
            for (const auto& group : modalDetail) for (const auto& field : group) addUnique(field, Style::Macro);
            for (const auto& field : modalInput) addUnique(field, Style::Field);
            for (const auto& field : modalMidi)
                addUnique(field, juce::String(field.id) == "modal_hammer" || juce::String(field.id) == "modal_hardness" ? Style::Macro : Style::Field);
            modalControls_["modal_freeze"] = add("modal_freeze", "Freeze");
            selectSection(0);
        }
        else
        {
            primary_ = {add("reso_scMode", "Pitch mode"), add("reso_scRoot", "Root"), add("reso_scType", "Scale / Chord"),
                add("reso_combLink", "Comb Link"), add("reso_combMode", "String model", Style::Macro),
                add("reso_strike", "Strike", Style::Macro), add("reso_tilt", "Tilt", Style::Macro),
                add("reso_combSpread", "Stereo spread", Style::Macro), add("reso_exciteAir", "Excite Air", Style::Macro),
                add("reso_detuneSens", "String detune"), add("reso_stringLoop", "String Loop")};
            for (const auto& field : Fields {{"reso_softness", "Softness"}, {"reso_outputPosition", "Pickup position"},
                {"reso_buzz", "Buzz"}, {"reso_evenLevel", "Even Level"}, {"reso_shimmer", "Shimmer"},
                {"reso_bow", "Bow"}, {"reso_bowPressure", "Pressure"}})
                colors_.push_back(add(field.id, field.title, Style::Macro));
            for (int string = 0; string < 6; ++string)
            {
                const auto number = juce::String(string + 1);
                const auto prefix = "reso_c" + number;
                auto& channel = strings_[static_cast<size_t>(string)];
                channel = {add(prefix + "On", ""), add(prefix + "Freq", "Frequency", Style::Frequency),
                    add(prefix + "Fb", "Feedback", Style::Macro), add(prefix + "Damp", "Damping", Style::Macro),
                    add(prefix + "Lv", "Level", Style::Fader), add("reso_det" + number, "Detune", Style::Channel)};
                auto& select = stringButtons_[static_cast<size_t>(string)];
                select.setButtonText("STRING " + number);
                select.setComponentID("reso.select." + number);
                select.setTooltip("Edit string " + number + " frequency, feedback, damping and detune. Selection is not solo and does not change the sound.");
                select.onClick = [this, string] { selectString(string); };
                addAndMakeVisible(select);
            }
            selectString(0);
        }
        refreshContext();
    }

    void selectString(int string)
    {
        for (auto& channel : strings_) for (auto* control : channel) control->cancelEdit();
        selectedString_ = juce::jlimit(0, 5, string);
        for (size_t index = 0; index < strings_.size(); ++index)
        {
            stringButtons_[index].setToggleState(static_cast<int>(index) == selectedString_, juce::dontSendNotification);
            for (size_t field = 0; field < strings_[index].size(); ++field)
                strings_[index][field]->setVisible(field == 0 || field == 4 || static_cast<int>(index) == selectedString_);
        }
        refreshContext();
        repaint();
    }

    int selectedString() const noexcept { return selectedString_; }

    void visibilityChanged() override
    {
        if (!isVisible()) for (auto& control : controls_) control->cancelEdit();
    }

    void selectSection(int section)
    {
        if (!modal_) return;
        for (auto& control : controls_) control->cancelEdit();
        selected_ = juce::jlimit(0, 1, section);
        for (size_t index = 0; index < sectionButtons_.size(); ++index)
            sectionButtons_[index].setToggleState(static_cast<int>(index) == selected_, juce::dontSendNotification);
        layoutModal();
        repaint();
    }

    void refreshContext()
    {
        if (modal_)
        {
            const int model = juce::roundToInt(processor_.apvts.getRawParameterValue("modal_subMode")->load());
            const int filter = juce::roundToInt(processor_.apvts.getRawParameterValue("modal_excFiltMode")->load());
            const bool exciter = processor_.apvts.getRawParameterValue("modal_exciter")->load() > 0.5f;
            const bool hammer = processor_.apvts.getRawParameterValue("modal_hammer")->load() > 0.0f;
            if (model != modalModel_ || filter != modalFilter_ || exciter != midiEnabled_ || hammer != hammerEnabled_)
            {
                modalModel_ = juce::jlimit(0, 3, model);
                modalFilter_ = filter;
                midiEnabled_ = exciter;
                hammerEnabled_ = hammer;
                layoutModal();
                repaint();
            }
            return;
        }
        primary_[2]->refreshChoice();
        const bool linked = processor_.apvts.getRawParameterValue("reso_combLink")->load() > 0.5f;
        const int pitchMode = juce::roundToInt(processor_.apvts.getRawParameterValue("reso_scMode")->load());
        for (size_t index = 0; index < strings_.size(); ++index)
        {
            strings_[index][1]->setEnabled(pitchMode != 2 || index == 0);
            for (const size_t field : {size_t(2), size_t(3)})
                strings_[index][field]->setEnabled(!linked || index == 0);
            const float published = processor_.getStringHz(static_cast<int>(index));
            const float frequency = published > 0 ? published : processor_.apvts.getRawParameterValue("reso_c" + juce::String(static_cast<int>(index) + 1) + "Freq")->load();
            if (frequency != frequencies_[index]) { frequencies_[index] = frequency; repaint(); }
        }
    }

    void resized() override
    {
        if (primary_.empty()) return;
        const int width = getWidth();
        if (modal_)
        {
            primary_[0]->setBounds(12, 8, 158, 72);
            primary_[1]->setBounds(184, 8, 94, 72);
            primary_[2]->setBounds(292, 8, 264, 72);
            primary_[3]->setBounds(580, 8, 264, 72);
            primary_[4]->setBounds(872, 8, 172, 72);
            for (size_t index = 0; index < sectionButtons_.size(); ++index)
                sectionButtons_[index].setBounds(12 + static_cast<int>(index) * 166, 94, 158, 30);
            layoutModal();
        }
        else
        {
            primary_[0]->setBounds(12, 8, 158, 72);
            primary_[1]->setBounds(184, 8, 94, 72);
            primary_[2]->setBounds(292, 8, 264, 72);
            primary_[9]->setBounds(580, 8, 156, 72);
            primary_[3]->setBounds(750, 8, 128, 32);
            primary_[10]->setBounds(750, 44, 128, 32);
            primary_[4]->setBounds(892, 2, 152, 88);
            constexpr int mixer = 732, inspectorX = 756, inspector = 288;
            for (size_t string = 0; string < strings_.size(); ++string)
            {
                const int left = 8 + static_cast<int>(string) * mixer / 6;
                auto& channel = strings_[string];
                stringButtons_[string].setBounds(left + 4, 110, 114, 27);
                channel[0]->setBounds(left + 42, 173, 38, 28);
                channel[4]->setBounds(left + 10, 201, 102, 147);
                channel[1]->setBounds(inspectorX + 12, 132, inspector - 24, 64);
                channel[2]->setBounds(inspectorX + 8, 203, 132, 104);
                channel[3]->setBounds(inspectorX + 148, 203, 132, 104);
                channel[5]->setBounds(inspectorX + 16, 318, inspector - 32, 64);
            }
            for (int index = 0; index < 4; ++index)
                primary_[static_cast<size_t>(index + 5)]->setBounds(12 + index * 183, 352, 171, 88);
            for (size_t index = 0; index < colors_.size(); ++index)
                colors_[index]->setBounds(12 + static_cast<int>(index) * 149, 442, 137, 86);
        }
        juce::ignoreUnused(width);
    }

    void paint(juce::Graphics& graphics) override
    {
        const auto& colors = static_cast<ResonatorLookAndFeel&>(getLookAndFeel()).palette();
        graphics.fillAll(colors.canvas);
        graphics.setColour(colors.panel);
        if (modal_)
        {
            graphics.fillRoundedRectangle(8.0f, 138.0f, selected_ == 0 ? 724.0f : 524.0f, 382.0f, 6.0f);
            graphics.fillRoundedRectangle(selected_ == 0 ? 744.0f : 544.0f, 138.0f,
                selected_ == 0 ? 304.0f : 504.0f, 382.0f, 6.0f);
            graphics.setColour(colors.modal);
            graphics.setFont(ResonatorLookAndFeel::font(12.0f));
            static const char* titles[] {"MODAL BODY", "SYMPATHETIC STRINGS", "INHARMONIC STRING", "GRID MEMBRANE"};
            graphics.drawText(selected_ == 0 ? titles[juce::jlimit(0, 2, modalModel_)] : "MIDI EXCITER", 24, 148, 400, 22, juce::Justification::centredLeft);
            graphics.drawText(selected_ == 0 ? "DRIVE / INPUT FILTER" : "MIDI EXPRESSION",
                selected_ == 0 ? 764 : 568, 148, 260, 22, juce::Justification::centredLeft);
            graphics.setColour(colors.muted);
            graphics.setFont(ResonatorLookAndFeel::font(11.5f));
            if (selected_ == 0 && modalModel_ == 0)
            {
                graphics.setColour(colors.border);
                graphics.drawHorizontalLine(416, 24, 716);
            }
            if (selected_ != 0)
            {
                graphics.drawText("Pulse / physical hammer", 24, 178, 480, 22, juce::Justification::centredLeft);
                graphics.drawText("Hammer blends the pulse into physical contact.", 24, 464, 480, 22, juce::Justification::centredLeft);
                graphics.drawText("Hardness shapes the hammer's attack.", 24, 486, 480, 22, juce::Justification::centredLeft);
                graphics.drawText(modalModel_ == 0 ? "Velocity changes the body's brightness."
                    : "Pitch follows the common Pitch mode above.", 568, 420, 452, 22, juce::Justification::centredLeft);
                graphics.drawText(modalModel_ == 0 ? "Works with the MIDI exciter on or off."
                    : "This model has no velocity brightness control.", 568, 446, 452, 22, juce::Justification::centredLeft);
            }
        }
        else
        {
            graphics.fillRoundedRectangle(756.0f, 108.0f, 288.0f, 330.0f, 6.0f);
            graphics.setColour(colors.strings);
            graphics.setFont(ResonatorLookAndFeel::font(12.0f));
            graphics.drawText("STRING " + juce::String(selectedString_ + 1), 772, 109, 250, 22, juce::Justification::centredLeft);
            for (int string = 0; string < 6; ++string)
            {
                const int left = 8 + string * 122;
                graphics.setColour(string == selectedString_ ? colors.raised : colors.panel);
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
    void layoutModal()
    {
        if (!modal_ || modalControls_.empty()) return;
        // Compute the final set before hiding controls. A host change to an
        // unrelated filter must not interrupt a visible knob drag/numeric edit.
        std::set<ParameterControl*> shown;
        for (auto& entry : modalControls_)
        {
            if (entry.second->getBounds().isEmpty()) entry.second->setBounds(24, 186, 160, 80);
            entry.second->setEnabled(true);
        }
        const auto show = [this, &shown](const char* id, int x, int y, int w, int h, Style style = Style::Macro)
        {
            auto* control = modalControls_.at(id);
            control->setStyle(style);
            control->setBounds(x, y, w, h);
            shown.insert(control);
            return control;
        };
        if (selected_ == 0)
        {
            show("modal_freeze", 580, 144, 136, 32);
            const auto& main = modalMain[static_cast<size_t>(juce::jlimit(0, 2, modalModel_))];
            const int cell = 696 / static_cast<int>(main.size());
            for (size_t index = 0; index < main.size(); ++index)
                show(main[index].id, 24 + static_cast<int>(index) * cell,
                    modalModel_ == 1 ? 230 : 180, cell - 16,
                    modalModel_ == 1 ? 170 : 112);
            const auto& secondary = modalSecondary[static_cast<size_t>(juce::jlimit(0, 2, modalModel_))];
            if (!secondary.empty())
            {
                const int secondaryCell = 696 / static_cast<int>(secondary.size());
                for (size_t index = 0; index < secondary.size(); ++index)
                    show(secondary[index].id, 24 + static_cast<int>(index) * secondaryCell,
                        modalModel_ == 2 ? 344 : 300, secondaryCell - 16, modalModel_ == 2 ? 150 : 104);
            }
            const auto& detail = modalDetail[static_cast<size_t>(juce::jlimit(0, 2, modalModel_))];
            for (size_t index = 0; index < detail.size(); ++index)
                if (modalModel_ == 0)
                    show(detail[index].id, 24 + static_cast<int>(index) * 138, 430, 126, 76, Style::Field);
                else show(detail[index].id, 436, 144, 128, 32, Style::Field);
            // Fixed right column: never reflow when filter mode/model changes.
            show("modal_harmonics", 768, 180, 256, 104);
            show("modal_excFiltMode", 768, 300, 256, 64, Style::Field);
            show("modal_excFiltCut", 768, 374, 256, 64, Style::Field)->setEnabled(modalFilter_ > 0);
            show("modal_excShelfGain", 768, 448, 256, 64, Style::Field)->setEnabled(modalFilter_ == 6);
        }
        else
        {
            show("modal_exciter", 24, 216, 216, 32, Style::Field);
            show("modal_excPitch", 280, 216, 216, 32, Style::Field)->setEnabled(midiEnabled_);
            show("modal_hammer", 24, 280, 232, 156)->setEnabled(midiEnabled_);
            show("modal_hardness", 280, 280, 232, 156)->setEnabled(midiEnabled_ && hammerEnabled_);
            if (modalModel_ == 0) show("modal_velBright", 568, 280, 452, 108, Style::Field);
        }
        for (const auto& entry : modalControls_)
        {
            const bool visible = shown.count(entry.second) != 0;
            if (!visible && entry.second->isVisible()) entry.second->cancelEdit();
            entry.second->setVisible(visible);
        }
    }

    ParameterControl* add(const juce::String& id, const juce::String& title, Style style = Style::Field)
    {
        auto control = std::make_unique<ParameterControl>(processor_.apvts, id, title, style);
        auto* result = control.get();
        addAndMakeVisible(*result);
        controls_.push_back(std::move(control));
        return result;
    }
    DualResonatorProcessor& processor_;
    const bool modal_;
    std::vector<std::unique_ptr<ParameterControl>> controls_;
    std::vector<ParameterControl*> primary_, colors_;
    std::array<std::vector<ParameterControl*>, 6> strings_;
    std::map<juce::String, ParameterControl*> modalControls_;
    std::array<juce::TextButton, 2> sectionButtons_;
    std::array<juce::TextButton, 6> stringButtons_;
    std::array<float, 6> frequencies_ {};
    int selected_ = 0, selectedString_ = 0;
    int modalModel_ = -1, modalFilter_ = -1;
    bool midiEnabled_ = false, hammerEnabled_ = false;
};

DualResonatorEditor::DualResonatorEditor(DualResonatorProcessor& processor)
    : AudioProcessorEditor(processor), processor_(processor),
      resochordPage_(std::make_unique<EnginePage>(processor, false)), modalPage_(std::make_unique<EnginePage>(processor, true))
{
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
    blendControl_ = std::make_unique<ParameterControl>(processor_.apvts, "blend", "Blend", Style::Blend);
    mixControl_ = std::make_unique<ParameterControl>(processor_.apvts, "mix", "Dry / Wet");
    outputControl_ = std::make_unique<ParameterControl>(processor_.apvts, "outputDb", "Output");
    limiterControl_ = std::make_unique<ParameterControl>(processor_.apvts, "reso_outGuard", "Limiter");
    bypassControl_ = std::make_unique<ParameterControl>(processor_.apvts, "bypass", "Bypass");
    for (auto* control : {blendControl_.get(), mixControl_.get(), outputControl_.get(), limiterControl_.get(), bypassControl_.get()}) addAndMakeVisible(*control);
    modalTab_.getProperties().set("modal", true);
    resochordTab_.onClick = [this] { showEnginePage(false); };
    modalTab_.onClick = [this] { showEnginePage(true); };
    addAndMakeVisible(*resochordPage_); addAndMakeVisible(*modalPage_);
    skin_ = processor_.getEditorPreferences().skin;
    lookAndFeel_.setSkin(skin_);
    showEnginePage(false);
    setResizable(false, false);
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
    startTimerHz(15);
}

DualResonatorEditor::~DualResonatorEditor() { stopTimer(); setLookAndFeel(nullptr); }

void DualResonatorEditor::setSkin(int skin)
{
    skin_ = juce::jlimit(0, 1, skin);
    auto preferences = processor_.getEditorPreferences(); preferences.skin = skin_; processor_.setEditorPreferences(preferences);
    lookAndFeel_.setSkin(skin_); sendLookAndFeelChange(); repaint();
}

void DualResonatorEditor::showEnginePage(bool modal)
{
    showingModal_ = modal;
    resochordPage_->setVisible(!modal); modalPage_->setVisible(modal);
    resochordTab_.setToggleState(!modal, juce::dontSendNotification); modalTab_.setToggleState(modal, juce::dontSendNotification);
    refreshContext(); repaint();
}

void DualResonatorEditor::showSection(bool modal, int section) { showEnginePage(modal); (modal ? modalPage_ : resochordPage_)->selectSection(section); }
void DualResonatorEditor::selectString(int string) { resochordPage_->selectString(string); }
int DualResonatorEditor::selectedString() const noexcept { return resochordPage_->selectedString(); }
void DualResonatorEditor::refreshContext() { resochordPage_->refreshContext(); modalPage_->refreshContext(); }
void DualResonatorEditor::timerCallback()
{
    const int requestedSkin = processor_.getEditorPreferences().skin;
    if (requestedSkin != skin_) { skin_ = requestedSkin; lookAndFeel_.setSkin(skin_); sendLookAndFeelChange(); repaint(); }
    refreshContext();
}

void DualResonatorEditor::resized()
{
    if (getWidth() != DualResonatorProcessor::editorWidth || getHeight() != DualResonatorProcessor::editorHeight)
    {
        setSize(DualResonatorProcessor::editorWidth, DualResonatorProcessor::editorHeight);
        return;
    }
    if (!blendControl_) return;
    resetButton_.setBounds(760, 14, 66, 30); loadButton_.setBounds(833, 14, 66, 30);
    saveButton_.setBounds(906, 14, 66, 30); settingsButton_.setBounds(979, 14, 81, 30);
    resochordTab_.setBounds(20, 61, 150, 28); modalTab_.setBounds(178, 61, 150, 28);
    resochordPage_->setBounds(12, 96, 1056, 530); modalPage_->setBounds(12, 96, 1056, 530);
    blendControl_->setBounds(28, 640, 500, 70); mixControl_->setBounds(552, 640, 118, 70);
    outputControl_->setBounds(696, 640, 118, 70); limiterControl_->setBounds(838, 658, 112, 36);
    bypassControl_->setBounds(964, 658, 94, 36);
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
    menu.addItem(1, "Graphite / Sea Glass", true, skin_ == 0); menu.addItem(2, "Neutral / Warm Porcelain", true, skin_ == 1);
    menu.addSeparator();
    menu.addSectionHeader("UI Scale / this instance");
    const float scales[] = { 0.75f, 0.90f, 1.00f, 1.10f, 1.25f, 1.50f };
    for (int i = 0; i < 6; ++i)
        menu.addItem(10 + i, juce::String(juce::roundToInt(scales[i] * 100.0f)) + "%", true,
                     std::fabs(uiScale_ - scales[i]) < 0.001f);
    menu.addItem(20, "Set current scale as global default (all instances, permanent)",
                 std::fabs(uiScale_ - 1.0f) > 0.001f || globalProps_ == nullptr
                     || std::fabs(globalProps_->getDoubleValue("uiScale", 1.0) - uiScale_) > 0.001f);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(settingsButton_),
        [safe = juce::Component::SafePointer<DualResonatorEditor>(this)](int result)
        {
            if (safe == nullptr) return;
            if (result == 1 || result == 2) { safe->setSkin(result - 1); return; }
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
        if (!success) juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "MASTER SPARK preset", "Could not save or load this product's preset.");
    });
}
