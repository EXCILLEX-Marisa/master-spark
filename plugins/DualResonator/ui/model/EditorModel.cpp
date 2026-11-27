#include "EditorModel.h"

#include <algorithm>
#include <set>
#include <stdexcept>

namespace ms::model
{
namespace
{
struct Field { const char* id; const char* title; };
using Fields = std::vector<Field>;
// These lists mirror the active DSP branches, not just the parameter names. Hiding a field never
// writes its parameter: switching models preserves presets and automation, and returning to a
// model restores its previous settings. Main knobs per model: Strings keeps Decay/Brightness
// (shared loop), Inharmonicity (dispersive main string) and Spread (sympathetic body).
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

struct Snapshot { Bounds bounds; Style style; bool visible, enabled; juce::String title; };
std::vector<Snapshot> snapshot(const std::vector<ControlModel*>& controls)
{
    std::vector<Snapshot> result;
    result.reserve(controls.size());
    for (auto* c : controls) result.push_back({ c->bounds(), c->style(), c->isVisible(), c->isEnabled(), c->title() });
    return result;
}
bool same(const std::vector<Snapshot>& a, const std::vector<Snapshot>& b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].bounds != b[i].bounds || a[i].style != b[i].style || a[i].visible != b[i].visible
            || a[i].enabled != b[i].enabled || a[i].title != b[i].title)
            return false;
    return true;
}
}

EditorModel::EditorModel(juce::AudioProcessorValueTreeState& state) : state_(state)
{
    // Global strip (editor coordinates).
    globals_ = { add(kEditorPage, "blend", "Blend", Style::Blend), add(kEditorPage, "mix", "Dry / Wet"),
                 add(kEditorPage, "outputDb", "Output"), add(kEditorPage, "reso_outGuard", "Limiter"),
                 add(kEditorPage, "bypass", "Bypass") };

    // Resochord.
    resoPrimary_ = { add(kResochordPage, "reso_scMode", "Pitch mode"), add(kResochordPage, "reso_scRoot", "Root"),
        add(kResochordPage, "reso_scType", "Scale / Chord"), add(kResochordPage, "reso_combLink", "Comb Link"),
        add(kResochordPage, "reso_combMode", "String model", Style::Macro), add(kResochordPage, "reso_strike", "Strike", Style::Macro),
        add(kResochordPage, "reso_tilt", "Tilt", Style::Macro), add(kResochordPage, "reso_combSpread", "Stereo spread", Style::Macro),
        add(kResochordPage, "reso_exciteAir", "Excite Air", Style::Macro), add(kResochordPage, "reso_detuneSens", "String detune"),
        add(kResochordPage, "reso_stringLoop", "String Loop") };
    for (const auto& field : Fields {{"reso_softness", "Softness"}, {"reso_outputPosition", "Pickup position"},
         {"reso_buzz", "Buzz"}, {"reso_evenLevel", "Even Level"}, {"reso_shimmer", "Shimmer"},
         {"reso_bow", "Bow"}, {"reso_bowPressure", "Pressure"}})
        resoColors_.push_back(add(kResochordPage, field.id, field.title, Style::Macro));
    for (int string = 0; string < 6; ++string)
    {
        const auto number = juce::String(string + 1);
        const auto prefix = "reso_c" + number;
        strings_[static_cast<size_t>(string)] = { add(kResochordPage, prefix + "On", ""),
            add(kResochordPage, prefix + "Freq", "Frequency", Style::Frequency), add(kResochordPage, prefix + "Fb", "Feedback", Style::Macro),
            add(kResochordPage, prefix + "Damp", "Damping", Style::Macro), add(kResochordPage, prefix + "Lv", "Level", Style::Fader),
            add(kResochordPage, "reso_det" + number, "Detune", Style::Channel) };
    }

    // ModalSynth.
    modalPrimary_ = { add(kModalPage, "modal_scMode", "Pitch mode"), add(kModalPage, "modal_scRoot", "Root"),
        add(kModalPage, "modal_scType", "Scale"), add(kModalPage, "modal_freq", "Frequency", Style::Frequency) };
    const auto addUnique = [this](const Field& field, Style style)
    {
        if (modal_.find(field.id) == modal_.end()) modal_[field.id] = add(kModalPage, field.id, field.title, style);
    };
    for (const auto& group : modalMain) for (const auto& field : group) addUnique(field, Style::Macro);
    for (const auto& group : modalSecondary) for (const auto& field : group) addUnique(field, Style::Macro);
    for (const auto& group : modalDetail) for (const auto& field : group) addUnique(field, Style::Macro);
    for (const auto& field : modalInput) addUnique(field, Style::Field);
    for (const auto& field : modalMidi)
        addUnique(field, juce::String(field.id) == "modal_hammer" || juce::String(field.id) == "modal_hardness" ? Style::Macro : Style::Field);
    modal_["modal_freeze"] = add(kModalPage, "modal_freeze", "Freeze");

    layoutGlobal();
    layoutResochord();
    selectString(0);
    showSection(true, 0);
    showEnginePage(false);
    refreshContext();
}

ControlModel* EditorModel::add(const juce::String& page, const juce::String& id, const juce::String& title, Style style)
{
    owned_.push_back(std::make_unique<ControlModel>(state_, id, title, style, page));
    all_.push_back(owned_.back().get());
    return all_.back();
}

std::vector<ControlModel*> EditorModel::pageControls(const juce::String& pageId) const
{
    std::vector<ControlModel*> result;
    for (auto* c : all_) if (c->pageId() == pageId) result.push_back(c);
    return result;
}

ControlModel* EditorModel::find(const juce::String& id) const
{
    for (auto* c : all_) if (c->parameterId() == id) return c;
    return nullptr;
}

ControlModel& EditorModel::control(const juce::String& id) const
{
    if (auto* c = find(id)) return *c;
    jassertfalse;
    throw std::runtime_error("missing control " + id.toStdString());
}

float EditorModel::raw(const char* id) const { return state_.getRawParameterValue(id)->load(); }

Bounds EditorModel::pageBounds(const juce::String& pageId) const
{
    if (pageId == kEditorPage) return { 0, 0, kEditorWidth, kEditorHeight };
    return { 0, 0, kPageWidth, kPageHeight };
}

bool EditorModel::isPageShown(const juce::String& pageId) const
{
    if (pageId == kEditorPage) return true;
    return (pageId == kModalPage) == showingModal_;
}

// ---- navigation --------------------------------------------------------------------------
void EditorModel::showEnginePage(bool modal)
{
    visagePage_ = modal ? ui::Page::Modal : ui::Page::Resochord;
    showingModal_ = modal;
    refreshContext();
    ++revision_;
}

void EditorModel::showSection(bool modal, int section)
{
    if (modal)
    {
        section_ = juce::jlimit(0, 1, section);
        layoutModal();
    }
    showEnginePage(modal);
}

void EditorModel::selectString(int string)
{
    selectedString_ = juce::jlimit(0, 5, string);
    for (size_t index = 0; index < strings_.size(); ++index)
        for (size_t field = 0; field < strings_[index].size(); ++field)
            strings_[index][field]->setVisible(field == On || field == Level || static_cast<int>(index) == selectedString_);
    refreshContext();
    ++revision_;
}

// ---- context -------------------------------------------------------------------------------
bool EditorModel::refreshContext()
{
    const auto before = snapshot(all_);
    // Resochord: contextual chord/scale menu and the Chord/Link enable rules.
    resoPrimary_[2]->refreshChoice();
    const bool linked = raw("reso_combLink") > 0.5f;
    const int pitchMode = juce::roundToInt(raw("reso_scMode"));
    for (size_t index = 0; index < strings_.size(); ++index)
    {
        strings_[index][Freq]->setEnabled(pitchMode != 2 || index == 0);
        strings_[index][Fb]->setEnabled(!linked || index == 0);
        strings_[index][Damp]->setEnabled(!linked || index == 0);
    }
    // ModalSynth: reflow only when one of the layout inputs changed.
    const int model = juce::roundToInt(raw("modal_subMode"));
    const int filter = juce::roundToInt(raw("modal_excFiltMode"));
    const bool exciter = raw("modal_exciter") > 0.5f;
    const bool hammer = raw("modal_hammer") > 0.0f;
    if (model != modalModel_ || filter != modalFilter_ || exciter != midiEnabled_ || hammer != hammerEnabled_)
    {
        modalModel_ = juce::jlimit(0, 2, model);
        modalFilter_ = filter;
        midiEnabled_ = exciter;
        hammerEnabled_ = hammer;
        layoutModal();
    }
    const bool changed = !same(before, snapshot(all_));
    if (changed) ++revision_;
    return changed;
}

// ---- layout (coordinates as in the 0.6.24 JUCE editor; v3 replaces them in P4/P5) ---------
void EditorModel::layoutGlobal()
{
    globals_[0]->setBounds({ 28, 640, 500, 70 });
    globals_[1]->setBounds({ 552, 640, 118, 70 });
    globals_[2]->setBounds({ 696, 640, 118, 70 });
    globals_[3]->setBounds({ 838, 658, 112, 36 });
    globals_[4]->setBounds({ 964, 658, 94, 36 });
}

void EditorModel::layoutResochord()
{
    resoPrimary_[0]->setBounds({ 12, 8, 158, 72 });
    resoPrimary_[1]->setBounds({ 184, 8, 94, 72 });
    resoPrimary_[2]->setBounds({ 292, 8, 264, 72 });
    resoPrimary_[9]->setBounds({ 580, 8, 156, 72 });
    resoPrimary_[3]->setBounds({ 750, 8, 128, 32 });
    resoPrimary_[10]->setBounds({ 750, 44, 128, 32 });
    resoPrimary_[4]->setBounds({ 892, 2, 152, 88 });
    constexpr int mixer = 732, inspectorX = 756, inspector = 288;
    for (size_t string = 0; string < strings_.size(); ++string)
    {
        const int left = 8 + static_cast<int>(string) * mixer / 6;
        auto& channel = strings_[string];
        channel[On]->setBounds({ left + 42, 173, 38, 28 });
        channel[Level]->setBounds({ left + 10, 201, 102, 147 });
        channel[Freq]->setBounds({ inspectorX + 12, 132, inspector - 24, 64 });
        channel[Fb]->setBounds({ inspectorX + 8, 203, 132, 104 });
        channel[Damp]->setBounds({ inspectorX + 148, 203, 132, 104 });
        channel[Detune]->setBounds({ inspectorX + 16, 318, inspector - 32, 64 });
    }
    for (int index = 0; index < 4; ++index)
        resoPrimary_[static_cast<size_t>(index + 5)]->setBounds({ 12 + index * 183, 352, 171, 88 });
    for (size_t index = 0; index < resoColors_.size(); ++index)
        resoColors_[index]->setBounds({ 12 + static_cast<int>(index) * 149, 442, 137, 86 });
}

bool EditorModel::isModalMidiControl(const juce::String& id) const
{
    return std::any_of(modalMidi.begin(), modalMidi.end(), [&id](const Field& field) { return id == field.id; });
}

bool EditorModel::modalControlAvailable(const juce::String& id) const
{
    const auto index = static_cast<size_t>(juce::jlimit(0, 2, modalModel_));
    const auto contains = [&id](const Fields& fields)
    {
        return std::any_of(fields.begin(), fields.end(), [&id](const Field& field) { return id == field.id; });
    };
    return std::any_of(modalPrimary_.begin(), modalPrimary_.end(), [&id](const auto* c) { return c->parameterId() == id; })
        || id == "modal_freeze" || contains(modalMain[index]) || contains(modalSecondary[index])
        || contains(modalDetail[index]) || contains(modalInput)
        || (isModalMidiControl(id) && (index == 0 || id != "modal_velBright"));
}

bool EditorModel::modalControlEnabled(const juce::String& id) const
{
    if (id == "modal_excFiltCut") return modalFilter_ > 0;
    if (id == "modal_excShelfGain") return modalFilter_ == 6;
    if (id == "modal_excPitch" || id == "modal_hammer") return midiEnabled_;
    if (id == "modal_hardness") return midiEnabled_ && hammerEnabled_;
    return true;
}

void EditorModel::layoutModal()
{
    if (modal_.empty()) return;
    modalPrimary_[0]->setBounds({ 12, 8, 158, 72 });
    modalPrimary_[1]->setBounds({ 184, 8, 94, 72 });
    modalPrimary_[2]->setBounds({ 292, 8, 264, 72 });
    modalPrimary_[3]->setBounds({ 580, 8, 264, 72 });
    const int model = juce::jlimit(0, 2, modalModel_);
    std::set<ControlModel*> shown;
    for (auto& entry : modal_)
        if (entry.second->bounds().isEmpty()) entry.second->setBounds({ 24, 186, 160, 80 });
    const auto show = [this, &shown](const char* id, int x, int y, int w, int h, Style style = Style::Macro)
    {
        auto* c = modal_.at(id);
        c->setStyle(style);
        c->setBounds({ x, y, w, h });
        shown.insert(c);
        return c;
    };
    if (section_ == 0)
    {
        show("modal_freeze", 580, 144, 136, 32);
        const auto& main = modalMain[static_cast<size_t>(model)];
        const int cell = 696 / static_cast<int>(main.size());
        for (size_t index = 0; index < main.size(); ++index)
            show(main[index].id, 24 + static_cast<int>(index) * cell, model == 1 ? 230 : 180, cell - 16, model == 1 ? 170 : 112);
        const auto& secondary = modalSecondary[static_cast<size_t>(model)];
        if (!secondary.empty())
        {
            const int secondaryCell = 696 / static_cast<int>(secondary.size());
            for (size_t index = 0; index < secondary.size(); ++index)
                show(secondary[index].id, 24 + static_cast<int>(index) * secondaryCell, model == 2 ? 344 : 300,
                     secondaryCell - 16, model == 2 ? 150 : 104);
        }
        const auto& detail = modalDetail[static_cast<size_t>(model)];
        for (size_t index = 0; index < detail.size(); ++index)
            if (model == 0) show(detail[index].id, 24 + static_cast<int>(index) * 138, 430, 126, 76, Style::Field);
            else show(detail[index].id, 436, 144, 128, 32, Style::Field);
        // Fixed right column: never reflows when filter mode or model changes.
        show("modal_harmonics", 768, 180, 256, 104);
        show("modal_excFiltMode", 768, 300, 256, 64, Style::Field);
        show("modal_excFiltCut", 768, 374, 256, 64, Style::Field);
        show("modal_excShelfGain", 768, 448, 256, 64, Style::Field);
    }
    else
    {
        show("modal_exciter", 24, 216, 216, 32, Style::Field);
        show("modal_excPitch", 280, 216, 216, 32, Style::Field);
        show("modal_hammer", 24, 280, 232, 156);
        show("modal_hardness", 280, 280, 232, 156);
        if (model == 0) show("modal_velBright", 568, 280, 452, 108, Style::Field);
    }
    // Apply the final state in one pass, so a control never flickers disabled -> enabled.
    for (auto& entry : modal_)
    {
        const bool visible = shown.count(entry.second) != 0;
        entry.second->setVisible(visible);
        entry.second->setEnabled(!visible || modalControlEnabled(entry.first));
    }
}
}
