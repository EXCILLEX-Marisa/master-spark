#include "DualResonatorEditor.h"
#include "ui/visage_shell/kit/Theme.h"
#include <iostream>
#include <set>
#include <stdexcept>
#include <string_view>
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

static void require(bool condition, const juce::String& message)
{
    if (!condition) throw std::runtime_error(message.toStdString());
}

static void set(DualResonatorProcessor& processor, const char* id, float value)
{
    auto* parameter = processor.apvts.getParameter(id);
    require(parameter != nullptr, id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

// P1: assertions go through the framework-neutral EditorModel. Only native text entry and the
// readout hit box are view-level checks (they need the JUCE view and a Win32 peer).
using ms::model::ControlModel;
using ms::model::EditorModel;
using ms::model::Style;

static ControlModel& control(DualResonatorEditor& editor, const juce::String& id)
{
    return editor.model().control(id);
}

static ParameterControl& view(DualResonatorEditor& editor, const juce::String& id)
{
    if (auto* result = editor.viewFor(id)) return *result;
    throw std::runtime_error("missing view " + id.toStdString());
}

struct Gestures final : juce::AudioProcessorParameter::Listener
{
    void parameterValueChanged(int, float) override { ++values; }
    void parameterGestureChanged(int, bool begin) override { begin ? ++starts : ++ends; }
    int starts = 0, ends = 0, values = 0;
};

static void editingContract()
{
    DualResonatorProcessor processor;
    DualResonatorEditor editor(processor);
    auto& output = control(editor, "outputDb");
    auto* parameter = processor.apvts.getParameter("outputDb");
    Gestures gestures;
    parameter->addListener(&gestures);
    const auto initial = parameter->getValue();
    for (const auto* text : {"", "nan", "inf", "1e999", "22junk", "13 dB", "-25 dB", "2 kHz"})
    {
        require(!output.commitText(text), "invalid input rejected");
        require(parameter->getValue() == initial, "invalid input changed parameter");
        require(output.hasInputError(), "invalid input has visible error state");
    }
    require(gestures.starts == 0 && gestures.ends == 0, "invalid input sent gestures");
    require(output.commitText("-7.2 dB"), "valid dB input");
    require(std::abs(processor.apvts.getRawParameterValue("outputDb")->load() + 7.2f) < 0.001f, "physical value committed");
    require(gestures.starts == 1 && gestures.ends == 1 && gestures.values > 0, "balanced numeric host gesture");
    parameter->removeListener(&gestures);
    require(control(editor, "reso_c1Freq").commitText("1.23 kHz"), "kHz entry");
    require(std::abs(processor.apvts.getRawParameterValue("reso_c1Freq")->load() - 1230.0f) < .2f, "kHz conversion");
    require(control(editor, "reso_c1Fb").commitText("80%"), "percentage entry");
    require(std::abs(processor.apvts.getRawParameterValue("reso_c1Fb")->load() - .8f) < .001f, "percentage conversion");
    require(control(editor, "reso_bow").commitText("0.37"), "Bow remains continuous");
    require(control(editor, "modal_shape").commitText("2.37"), "continuous shape entry");
    require(control(editor, "modal_shape").displayText().contains("Membrane / Bell"), "continuous shape name");
    require(control(editor, "modal_mat").commitText("1.65"), "continuous material entry");
    require(control(editor, "reso_combMode").commitText("0.37"), "continuous Resochord model entry");
    require(control(editor, "reso_combMode").displayText().contains("Harmonic / Negative"), "continuous string model name");
    set(processor, "reso_classicDispersion", 1.0f);
    require(control(editor, "reso_combMode").displayText() == "Classic Dispersion", "Classic has a dedicated model readout");
    set(processor, "reso_modelExtension", 1.0f);
    require(control(editor, "reso_combMode").displayText() == "Coupled Strings", "Coupled has a dedicated model readout");
    require(control(editor, "reso_combMode").commitText("0.37"), "typed model position exits extended models");
    require(control(editor, "reso_combMode").displayText().contains("Harmonic / Negative"), "typed position restores the morph");
    require(control(editor, "reso_c1Lv").style() == Style::Fader, "level is a vertical mixer fader");
    require(control(editor, "reso_c1Fb").style() == Style::Macro, "feedback is an inspector knob");
    juce::MemoryBlock selectionBefore, selectionAfter;
    processor.getPresetInformation(selectionBefore);
    for (int string = 0; string < 6; ++string)
    {
        editor.selectString(string);
        require(editor.selectedString() == string, "selected string index");
        for (int other = 0; other < 6; ++other)
        {
            const auto prefix = "reso_c" + juce::String(other + 1);
            require(control(editor, prefix + "Freq").isVisible() == (other == string), "only selected frequency visible");
            require(control(editor, prefix + "Lv").isVisible(), "all six level faders remain visible");
        }
    }
    processor.getPresetInformation(selectionAfter);
    require(selectionBefore == selectionAfter, "selection changed a sound parameter");
    set(processor, "reso_combLink", 1);
    editor.showEnginePage(false);
    require(control(editor, "reso_c1Fb").isEnabled() && !control(editor, "reso_c6Fb").isEnabled()
        && !control(editor, "reso_c6Damp").isEnabled(), "Link affects feedback and damping only");
    for (int string = 1; string <= 6; ++string)
    {
        auto& level = control(editor, "reso_c" + juce::String(string) + "Lv");
        require(level.isEnabled() && level.isVisible(), "all six Level faders remain editable while linked");
        require(level.commitText(juce::String(string * 10) + "%"), "independent linked Level entry");
    }
    for (int string = 1; string <= 6; ++string)
        require(std::abs(processor.apvts.getRawParameterValue("reso_c" + juce::String(string) + "Lv")->load() - string * .1f) < .001f, "linked Level edit changed another string");
    set(processor, "reso_combLink", 0);
    editor.showEnginePage(false);
    require(control(editor, "reso_c6Fb").isEnabled(), "unlink restores independent editability");
    for (const auto* id : {"modal_decay", "modal_freq", "reso_c1Freq", "outputDb"})
    {
        auto* ranged = processor.apvts.getParameter(id);
        const auto expected = ranged->convertFrom0to1(ranged->getDefaultValue());
        require(std::abs(control(editor, id).doubleClickDefault() - expected) < .001, "physical double-click default");
    }
    set(processor, "modal_scMode", 2.0f);
    require(control(editor, "modal_scMode").selectedChoiceText() == "Scale All", "modal scale semantics");
    set(processor, "reso_scMode", 2.0f);
    require(control(editor, "reso_scMode").selectedChoiceText() == "Chord", "Resochord scale semantics");
    set(processor, "routing", 1.0f);
    editor.showEnginePage(false);
    require(control(editor, "blend").isEnabled(), "retired routing cannot disable Blend");
    set(processor, "routing", 0.0f);
    editor.showEnginePage(false);
    require(control(editor, "blend").isEnabled(), "Blend always available");
    auto& scale = control(editor, "reso_scType");
    scale.selectChoice(107);
    require(processor.apvts.getRawParameterValue("reso_chordTable")->load() == 7 && processor.apvts.getRawParameterValue("reso_scMode")->load() == 2, "Chord menu changes voicing only");
    for (const auto& item : scale.choiceItems())
        require(item.id > 100, "Chord mode contains no scales");
    set(processor, "reso_scMode", 1);
    editor.showEnginePage(false);
    for (const auto& item : scale.choiceItems())
        require(item.id < 100, "Scale mode contains no chords");
    scale.selectChoice(2);
    require(processor.apvts.getRawParameterValue("reso_chordTable")->load() == 7 && processor.apvts.getRawParameterValue("reso_scType")->load() == 1, "scale selection preserves remembered chord");
    set(processor, "reso_scMode", 2);
    set(processor, "reso_chordTable", 7);
    scale.refreshChoice();
    require(scale.selectedChoiceId() == 107, "host automation refreshes contextual menu");
    set(processor, "reso_chordTable", 0);
    juce::MemoryBlock beforeCustom, afterCustom;
    processor.getPresetInformation(beforeCustom);
    scale.refreshChoice();
    require(scale.selectedChoiceId() == 0 && scale.choicePlaceholder() == "Custom (saved)", "legacy custom chord remains identifiable");
    processor.getPresetInformation(afterCustom);
    require(beforeCustom == afterCustom, "menu refresh changed legacy custom sound");
    auto& outputView = view(editor, "outputDb");
    require(outputView.valueBounds().getWidth() < outputView.getWidth() - 20, "value hitbox stays near digits");
#if JUCE_WINDOWS
    editor.addToDesktop(0);
    outputView.beginEdit();
    auto window = static_cast<HWND>(outputView.nativeEditorHandle());
    wchar_t className[32] {};
    require(window != nullptr && GetClassNameW(window, className, 32) > 0 && juce::String(className).equalsIgnoreCase("Edit"), "Windows system EDIT is used");
    SetWindowTextW(window, L"-3.4 dB");
    SendMessageW(window, WM_KEYDOWN, VK_RETURN, 0);
    const auto dispatch = []
    {
        MSG message {};
        for (int pass = 0; pass < 100; ++pass)
        {
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
            juce::Thread::sleep(1);
        }
    };
    dispatch();
    require(std::abs(processor.apvts.getRawParameterValue("outputDb")->load() + 3.4f) < .001f && outputView.nativeEditorHandle() == nullptr, "native Enter commits and closes");
    outputView.beginEdit();
    SetWindowTextW(static_cast<HWND>(outputView.nativeEditorHandle()), L"5");
    SendMessageW(static_cast<HWND>(outputView.nativeEditorHandle()), WM_KEYDOWN, VK_ESCAPE, 0);
    dispatch();
    require(std::abs(processor.apvts.getRawParameterValue("outputDb")->load() + 3.4f) < .001f, "native Escape cancels");
    outputView.beginEdit();
    SendMessageW(static_cast<HWND>(outputView.nativeEditorHandle()), WM_KEYDOWN, VK_ESCAPE, 0);
    outputView.cancelEdit(); outputView.beginEdit(); dispatch();
    require(outputView.nativeEditorHandle() != nullptr, "stale native callback cannot cancel reopened edit");
    outputView.cancelEdit();
    editor.showEnginePage(true);
    auto& modes = view(editor, "modal_modes");
    modes.beginEdit();
    require(modes.nativeEditorHandle() != nullptr, "native detail editor opened");
    set(processor, "modal_excFiltMode", 6);
    dispatch();
    require(modes.nativeEditorHandle() != nullptr, "unrelated filter automation preserves active numeric edit");
    set(processor, "modal_subMode", 3);
    dispatch();
    require(!modes.isVisible() && modes.nativeEditorHandle() == nullptr, "timer follows model automation and closes hidden native edit");
    set(processor, "modal_subMode", 0);
    dispatch();
    modes.beginEdit();
    editor.showMasterPage();
    require(modes.nativeEditorHandle() == nullptr, "page switch closes the hidden native input");
    editor.removeFromDesktop();
#endif
}

#if MS_ENABLE_VISAGE
#include "ui/ControlModelBinding.h"
#include "ui/VisageHostComponent.h"

// P2: the kit-to-model adapter keeps the host contract (balanced gestures, no writes outside a
// gesture, disabled = inert) and maps contextual choices by index.
static void kitBindingContract()
{
    DualResonatorProcessor processor;
    DualResonatorEditor editor(processor);
    auto& output = control(editor, "outputDb");
    Gestures gestures;
    output.parameter().addListener(&gestures);
    ms::model::ControlModel* edited = nullptr;
    ControlModelBinding binding(output, [&](ms::model::ControlModel& m, ms::ui::kit::DesignRect) { edited = &m; });
    binding.set(0.1f);
    require(gestures.values == 0, "kit binding writes nothing outside a gesture");
    binding.begin(); binding.begin();
    binding.set(0.25f); binding.set(0.5f);
    binding.end(); binding.end();
    require(gestures.starts == 1 && gestures.ends == 1 && gestures.values >= 2, "kit drag is one balanced host gesture");
    require(std::abs(binding.normalised() - 0.5f) < .01f && binding.valueText() == output.displayText().toStdString(), "kit reads the model value and text");
    binding.requestTextEdit({});
    require(edited == &output, "kit typed-entry request reaches the host");
    output.parameter().removeListener(&gestures);

    set(processor, "reso_combLink", 1);
    editor.showEnginePage(false);
    ControlModelBinding linked(control(editor, "reso_c6Fb"));
    Gestures linkedGestures;
    control(editor, "reso_c6Fb").parameter().addListener(&linkedGestures);
    linked.begin(); linked.set(0.9f); linked.end();
    require(!linked.enabled() && linkedGestures.starts == 0 && linkedGestures.values == 0, "disabled model is inert through the kit");
    control(editor, "reso_c6Fb").parameter().removeListener(&linkedGestures);

    set(processor, "reso_scMode", 2);
    editor.showEnginePage(false);
    ControlModelBinding chord(control(editor, "reso_scType"));
    const auto items = chord.choices();
    require(!items.empty() && items.size() == control(editor, "reso_scType").choiceItems().size(), "kit sees the chord voicings");
    chord.selectChoice(6);
    require(processor.apvts.getRawParameterValue("reso_chordTable")->load() == 7 && chord.choiceIndex() == 6, "kit choice index maps to chord table id 107");
    require(ControlModelBinding(control(editor, "reso_combMode")).label() == "String model", "kit label is the model title");

    const auto modal = [&editor](const char* id) { return ControlModelBinding(control(editor, id), {}, {}, &editor.model()); };
    editor.showEnginePage(true);
    auto filter = modal("modal_excFiltMode");
    auto cutoff = modal("modal_excFiltCut");
    auto shelf = modal("modal_excShelfGain");
    auto hammer = modal("modal_hammer");
    auto hardness = modal("modal_hardness");
    require(filter.choices() == std::vector<std::string>({ "Off", "LP", "HP", "BP", "Comb", "Formant", "Hi Shelf" }),
            "Visage TYPE uses the host's complete filter list");
    require(!cutoff.enabled() && !shelf.enabled() && hammer.visible() && !hammer.enabled(),
            "ModalSynth honours filter dependencies and hides writes to the Master MIDI controls");
    filter.selectChoice(6);
    editor.model().refreshContext();
    require(cutoff.enabled() && shelf.enabled(), "Visage enables cutoff and shelf after selecting Hi Shelf");
    require(cutoff.enabled() && !hardness.enabled(), "the engines and Master have separate interactive pages");
    juce::MemoryBlock before, after;
    processor.getPresetInformation(before);
    editor.showMasterPage();
    processor.getPresetInformation(after);
    require(before == after && !cutoff.enabled(), "Master is navigation only and cannot edit hidden engine controls");
    auto pitchedPulse = modal("modal_excPitch");
    auto velBright = modal("modal_velBright");
    auto source = modal("modal_exciter");
    auto target = modal("exciter_target");
    auto articulation = modal("exciter_articulation");
    require(source.choices() == std::vector<std::string>({ "Audio", "MIDI", "Audio + MIDI" }), "three excitation sources");
    for (const int pitchMode : { 0, 3 })
        for (int i = 0; i < 3; ++i)
        {
            set(processor, "modal_scMode", static_cast<float>(pitchMode));
            source.selectChoice(i);
            set(processor, "exciter_articulation", 0);
            set(processor, "modal_hammer", 0.0f);
            editor.model().refreshContext();
            const bool midi = i != 0;
            require(source.choiceIndex() == i && target.enabled() == midi && articulation.enabled() == midi
                    && pitchedPulse.enabled() == midi && hammer.enabled() == midi && !hardness.enabled()
                    && !velBright.enabled(), "strike enablement follows Source independently of Pitch");
            set(processor, "modal_hammer", 0.5f);
            editor.model().refreshContext();
            require(hardness.enabled() == midi, "Hardness requires a nonzero hammer");
            set(processor, "exciter_articulation", 1);
            editor.model().refreshContext();
            require(!pitchedPulse.enabled() && !hammer.enabled() && !hardness.enabled(), "Sustain disables strike controls");
        }
    set(processor, "exciter_articulation", 0);
    editor.model().refreshContext();
    for (int model = 0; model < 3; ++model)
    {
        set(processor, "modal_subMode", static_cast<float>(model));
        editor.model().refreshContext();
        require(hammer.enabled() && pitchedPulse.enabled()
            && modal("modal_shape").visible() == (model == 0) && modal("modal_velBright").visible() == (model == 0)
            && modal("modal_pipe").visible() == (model == 1) && modal("modal_hitY").visible() == (model == 2),
            "Visage uses the model-specific restored control set");
    }
    editor.showEnginePage(false);
    filter.selectChoice(0);
    require(filter.choiceIndex() == 6 && !filter.enabled() && !hammer.enabled(), "hidden pages cannot change Modal or Master parameters");
    require(binding.zeroPosition() && std::abs(*binding.zeroPosition() - output.parameter().convertTo0to1(0)) < 0.0001f,
            "output's signed arc uses the APVTS zero position");
}
#if JUCE_WINDOWS
static void visageHostSmoke(const juce::File& captures)
{
    auto checkHost = [](DualResonatorEditor& editor)
    {
        auto* host = dynamic_cast<VisageHostComponent*>(editor.findChildWithID("visageHost"));
        require(editor.isVisageRendering() && host != nullptr, "Visage attaches by default to the editor peer");
        RECT bounds {};
        const auto child = static_cast<HWND>(host->visageNativeHandle());
        require(child != nullptr && GetClientRect(child, &bounds) && bounds.right > 0 && bounds.bottom > 0,
                "nonzero native Visage client");
        require(std::abs(bounds.right * 2 - bounds.bottom * 3) <= 5, "Visage child is sized at 1080:720");
        return bounds.right;
    };
    DualResonatorProcessor first, second;
    juce::Component firstHost, secondHost;
    DualResonatorEditor editor(first), other(second);
    firstHost.setSize(1080, 720);
    secondHost.setSize(1080, 720);
    firstHost.addAndMakeVisible(editor);
    secondHost.addAndMakeVisible(other);
    firstHost.addToDesktop(0);
    secondHost.addToDesktop(0);
    firstHost.setVisible(true);
    secondHost.setVisible(true);
    checkHost(editor);
    checkHost(other);
    if (captures != juce::File{})
    {
        require(captures.createDirectory().wasOk(), "create native Visage capture directory");
        auto* host = dynamic_cast<VisageHostComponent*>(editor.findChildWithID("visageHost"));
        for (int skin : { 0, 1 })
            for (const auto page : { ms::ui::Page::Master, ms::ui::Page::Resochord, ms::ui::Page::Modal })
            {
                editor.setSkin(skin);
                if (page == ms::ui::Page::Master) editor.showMasterPage();
                else editor.showEnginePage(page == ms::ui::Page::Modal);
                const auto pageName = page == ms::ui::Page::Master ? "master" : page == ms::ui::Page::Resochord ? "reso" : "modal";
                const auto name = juce::String(skin == 0 ? "carbon_" : "limestone_") + pageName + "_init.png";
                const auto path = captures.getChildFile(name);
                require(host->saveVisageScreenshot(path), "capture attached Visage editor");
                const auto image = juce::ImageFileFormat::loadFrom(path);
                require(image.isValid(), "capture is a readable PNG");
                const auto background = image.getPixelAt(6, 6);
                const auto expected = juce::Colour(ms::ui::kit::themeFor(skin).bg);
                require(std::abs(int(background.getRed()) - int(expected.getRed())) <= 1
                        && std::abs(int(background.getGreen()) - int(expected.getGreen())) <= 1
                        && std::abs(int(background.getBlue()) - int(expected.getBlue())) <= 1,
                        "each Visage page renders the selected theme background");
                bool containsContent = false;
                for (int x = 20; x < image.getWidth(); x += 13)
                    for (int y = 20; y < image.getHeight(); y += 11)
                        containsContent |= image.getPixelAt(x, y) != background;
                require(containsContent, "capture contains rendered Visage pixels");
            }
    }
    int previous = 0;
    for (const auto scale : { 0.75f, 1.0f, 1.25f, 1.5f })
    {
        firstHost.setSize(static_cast<int>(1080 * scale), static_cast<int>(720 * scale));
        editor.setScaleFactor(scale);
        editor.setVisageRendererRequested(false);
        require(!editor.isVisageRendering() && view(editor, "outputDb").isVisible(), "JUCE fallback renders");
        editor.setVisageRendererRequested(true);
        const int width = checkHost(editor);
        require(width > previous, "native child follows host scaling");
        previous = width;
    }
    for (int i = 0; i < 20; ++i)
    {
        editor.setVisible(false);
        require(!editor.isVisageRendering(), "closing the editor detaches its child");
        editor.setVisible(true);
        checkHost(editor);
        checkHost(other);
    }
    firstHost.removeFromDesktop();
    secondHost.removeFromDesktop();
    std::cout << "PASS: default Visage attachment, two live instances, 20 close/reopen cycles, 75/100/125/150% host scale, JUCE fallback\n";
}
#endif

#endif

static void stateContract()
{
    DualResonatorProcessor first, second;
    DualResonatorEditor firstEditor(first), secondEditor(second);
    juce::MemoryBlock before, after, host;
    first.getPresetInformation(before);
    const auto secondColors = secondEditor.palette();
    firstEditor.setSkin(1);
    const auto& limestone = ms::ui::kit::kLimestone;
    require(firstEditor.palette().canvas.getARGB() == limestone.bg
            && firstEditor.palette().panel.getARGB() == limestone.surface
            && firstEditor.palette().text.getARGB() == limestone.ink
            && firstEditor.palette().modal.getARGB() == limestone.modal
            && secondColors.canvas.getARGB() == ms::ui::kit::kCarbon.bg,
            "JUCE and Visage share Carbon and Limestone palette roles");
    firstEditor.showMasterPage();
    firstEditor.setSize(1500, 1000);
    require(firstEditor.getWidth() == 1080 && firstEditor.getHeight() == 720 && !firstEditor.isResizable(), "fixed editor rejects host resize");
    first.getPresetInformation(after);
    require(before == after, "UI operations polluted sound preset");
    require(secondEditor.getSkin() == 0 && secondEditor.palette().canvas == secondColors.canvas, "skin leaked to another instance");
    require(firstEditor.palette().canvas != secondColors.canvas, "skin did not change palette");
    first.getStateInformation(host);
    DualResonatorProcessor restored;
    restored.setStateInformation(host.getData(), static_cast<int>(host.getSize()));
    require(restored.getEditorPreferences().skin == 1 && restored.getEditorPreferences().width == 1080
             && restored.getEditorPreferences().height == 720, "host restores skin with fixed dimensions");
    {
        DualResonatorEditor reopened(restored);
        require(reopened.getSkin() == 1 && reopened.getWidth() == 1080 && reopened.getHeight() == 720, "reopened fixed editor");
    }
    restored.setEditorPreferences({0, 760, 640});
    require(restored.setPresetInformation(host.getData(), static_cast<int>(host.getSize())), "legacy host-state preset loading");
    require(restored.getEditorPreferences().skin == 0 && restored.getEditorPreferences().width == 1080, "preset changed UI preferences");
    require(restored.setPresetInformation(before.getData(), static_cast<int>(before.getSize())), "sound preset loading");
    require(restored.getEditorPreferences().skin == 0, "sound preset changed skin");
    first.setStateInformation(before.getData(), static_cast<int>(before.getSize()));
    require(first.getEditorPreferences().skin == 0 && first.getEditorPreferences().width == 1080, "old host state fixed defaults");
    const char invalid[] = "wrong product";
    first.getPresetInformation(before);
    require(!first.setPresetInformation(invalid, sizeof(invalid)), "invalid preset accepted");
    first.getPresetInformation(after);
    require(before == after, "invalid preset changed state");
    require(!first.apvts.copyState().getChildWithName("EDITOR_UI").isValid(), "APVTS contains UI metadata");
    first.setEditorPreferences({999, -1, 99999});
    const auto bounded = first.getEditorPreferences();
    require(bounded.skin == 1 && bounded.width == 1080 && bounded.height == 720, "corrupt preferences fixed");
}

static void adaptiveLayoutContract()
{
    DualResonatorProcessor processor;
    DualResonatorEditor editor(processor);
    for (const auto* id : {"reso_combLink", "reso_stringLoop"})
        require(processor.apvts.getRawParameterValue(id)->load() == 1, "new instance enables Link and String Loop");
    const auto detune = control(editor, "reso_detuneSens").bounds();
    for (const auto* id : {"reso_combLink", "reso_stringLoop"})
        require(control(editor, id).isVisible() && control(editor, id).bounds().x > detune.right(), "compact switches sit beside String detune");
    set(processor, "reso_combLink", 0); set(processor, "reso_stringLoop", 0);
    juce::MemoryBlock offState;
    processor.getStateInformation(offState);
    DualResonatorProcessor restored;
    restored.setStateInformation(offState.getData(), static_cast<int>(offState.getSize()));
    require(restored.apvts.getRawParameterValue("reso_combLink")->load() == 0
        && restored.apvts.getRawParameterValue("reso_stringLoop")->load() == 0, "explicit Off state survives new defaults");

    // The old parameter still addresses all three saved layouts in the host.
    for (const auto* component : editor.model().controls())
        require(component->parameterId() != "modal_subMode", "legacy model selector returned to the editor");
    require(processor.apvts.getRawParameterValue("modal_subMode")->load() == 0.0f,
            "new projects open in Modal");
    const std::array<juce::StringArray, 3> exclusive {{
        {"modal_shape", "modal_mat", "modal_stretch", "modal_modes", "modal_tension", "modal_decEnv", "modal_stereo"},
        {"modal_pipe"}, {"modal_hitY"}
    }};
    // Inharmonicity and Spread are shared by Modal and Strings, not exclusive.
    for (int model = 0; model < 3; ++model)
    {
        set(processor, "modal_subMode", static_cast<float>(model));
        set(processor, "modal_excFiltMode", 6);
        set(processor, "modal_exciter", 1);
        set(processor, "modal_hammer", .5f);
        juce::MemoryBlock before, after;
        processor.getPresetInformation(before);
        editor.showEnginePage(true);
        for (const auto* id : {"modal_scMode", "modal_scRoot", "modal_scType"})
        {
            const auto resoId = juce::String(id).replace("modal_", "reso_");
            require(control(editor, id).bounds() == control(editor, resoId).bounds(), "shared pitch layout language");
        }
        for (const auto& ids : exclusive)
            for (const auto& id : ids)
            {
                const bool expected = exclusive[static_cast<size_t>(model)].contains(id);
                require(control(editor, id).isVisible() == expected, "inactive model parameter visible: " + id);
            }
        require(control(editor, "modal_bright").isVisible() == (model != 2), "Grid has no brightness control");
        require(control(editor, "modal_spread").isVisible() == (model < 2), "Spread only in Modal/Strings");
        for (const auto* id : {"modal_excite", "modal_listen"})
            require(control(editor, id).isVisible() == (model == 0 || model == 2), "positions only in body models");
        require(!editor.model().isEffectivelyVisible(control(editor, "modal_hammer")), "global Exciter controls are off the Modal page");
        require(editor.model().isEffectivelyVisible(control(editor, "modal_velBright")) == (model == 0),
                "velocity brightness belongs to the Modal body");
        editor.showMasterPage();
        for (const auto* id : {"modal_exciter", "modal_excPitch", "modal_hammer", "modal_hardness"})
            require(control(editor, id).isVisible() && control(editor, id).isEnabled(), "MIDI control grouped and available");
        require(control(editor, "modal_velBright").isVisible() == (model == 0), "velocity brightness is Modal-only");
        require(!editor.model().isEffectivelyVisible(control(editor, "modal_decay"))
                && !editor.model().isEffectivelyVisible(control(editor, "modal_excFiltMode")), "Sound controls stay on ModalSynth");
        processor.getPresetInformation(after);
        require(before == after, "adaptive layout changed saved sound parameters");
    }
    set(processor, "modal_subMode", 0);
    std::array<ms::model::Bounds, 4> fixedInput;
    const juce::StringArray inputIds {"modal_harmonics", "modal_excFiltMode", "modal_excFiltCut", "modal_excShelfGain"};
    editor.showEnginePage(true);
    for (int index = 0; index < inputIds.size(); ++index) fixedInput[static_cast<size_t>(index)] = control(editor, inputIds[index]).bounds();
    for (int model = 0; model < 3; ++model)
      for (int filter = 0; filter <= 6; ++filter)
    {
        set(processor, "modal_subMode", static_cast<float>(model));
        set(processor, "modal_excFiltMode", static_cast<float>(filter));
        editor.showEnginePage(true);
        for (int index = 0; index < inputIds.size(); ++index)
            require(control(editor, inputIds[index]).isVisible() && control(editor, inputIds[index]).bounds() == fixedInput[static_cast<size_t>(index)], "Drive/filter layout fixed across all models and filter modes");
        require(control(editor, "modal_excFiltCut").isEnabled() == (filter != 0), "cutoff enabled for active filter");
        require(control(editor, "modal_excShelfGain").isEnabled() == (filter == 6), "shelf gain enabled only for Hi Shelf");
    }
    set(processor, "modal_subMode", 0);
    set(processor, "modal_exciter", 0);
    editor.showMasterPage();
    for (const auto* id : {"modal_excPitch", "modal_hammer", "modal_hardness"})
        require(!control(editor, id).isEnabled(), "exciter-off dependency");
    require(control(editor, "modal_velBright").isEnabled(), "velocity brightness works independently of exciter");
    set(processor, "modal_exciter", 1); set(processor, "modal_hammer", 0);
    editor.showEnginePage(true);
    require(!control(editor, "modal_hardness").isEnabled(), "hardness needs hammer blend");
    editor.showEnginePage(true);
    view(editor, "modal_modes").beginEdit();
    set(processor, "modal_subMode", 3);
    // The same refresh path is used by the editor timer after host automation.
    editor.showEnginePage(true);
    require(!control(editor, "modal_modes").isVisible() && !view(editor, "modal_modes").isVisible()
        && view(editor, "modal_modes").nativeEditorHandle() == nullptr, "model change closes hidden native editor");
}

static void audioContract()
{
    for (const bool series : {false, true})
    for (const bool exciter : {false, true})
    for (const int pitchMode : {0, 3})
    {
        DualResonatorProcessor subject, reference;
        for (auto* processor : {&subject, &reference})
        {
            set(*processor, "routing", series ? 1.0f : 0.0f);
            set(*processor, "modal_exciter", exciter ? 1.0f : 0.0f);
            set(*processor, "modal_scMode", static_cast<float>(pitchMode));
            processor->prepareToPlay(48000.0, 256);
        }
        DualResonatorEditor editor(subject);
        for (int block = 0; block < 192; ++block)
        {
            if (block % 16 == 0)
            {
                editor.setSkin((block / 16) % 2);
                editor.showEnginePage((block / 16) % 2 != 0);
                editor.selectString((block / 16) % 6);
                if (block % 32 == 0) editor.showMasterPage();
                editor.setSize(block % 32 ? 760 : 1120, block % 32 ? 640 : 880);
            }
            juce::AudioBuffer<float> actual(2, 256), expected(2, 256);
            actual.clear();
            if (block == 0 || block == 96)
                for (int channel = 0; channel < 2; ++channel) actual.setSample(channel, 0, .05f);
            expected.makeCopyOf(actual);
            juce::MidiBuffer midi, referenceMidi;
            if (block == 8) midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(80)), 31);
            if (block == 64) midi.addEvent(juce::MidiMessage::noteOff(1, 60), 127);
            referenceMidi = midi;
            subject.processBlock(actual, midi);
            reference.processBlock(expected, referenceMidi);
            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < 256; ++sample)
                    require(actual.getSample(channel, sample) == expected.getSample(channel, sample), "UI operation changed audio samples");
        }
    }
}

static void screenshots(const juce::File& directory)
{
    require(directory.createDirectory().wasOk(), "create screenshot directory");
    DualResonatorProcessor processor;
    DualResonatorEditor editor(processor);
    const auto& controls = editor.model().controls();
    require(controls.size() == 92 && processor.getParameters().size() == 105, "92 editing surfaces, 105 parameter IDs");
    for (auto* child : editor.getChildren()) require(dynamic_cast<juce::Viewport*>(child) == nullptr, "no scroll viewport");
    for (const auto* hidden : {"routing", "bridge", "bodyGain", "reso_crossFb", "reso_oct", "reso_chordTable", "modal_subMode"})
        for (auto* item : controls) require(item->parameterId() != hidden, "retired control still present");
    for (auto* item : controls) require(!item->parameterId().startsWith("reso_chInt"), "no per-string scale steps in product UI");
    for (auto* item : controls) require(editor.viewFor(item->parameterId()) != nullptr, "every model control is rendered: " + item->parameterId());
    set(processor, "reso_scMode", 2); set(processor, "reso_chordTable", 0);
    std::set<juce::String> ids, reached;
    for (auto* item : controls)
    {
        require(ids.insert(item->parameterId()).second, "duplicate parameter editing surface");
        const auto help = item->tooltip();
        require(help.length() > 40 && !help.contains("Range:"), "missing functional tooltip: " + item->parameterId());
    }
    juce::Array<juce::var> captures;
    for (const int skin : {0, 1})
        for (const auto size : {juce::Point<int>(1080, 720)})
            for (const auto page : {ms::ui::Page::Resochord, ms::ui::Page::Modal, ms::ui::Page::Master})
                for (int variant = 0; variant < (page == ms::ui::Page::Resochord ? 1 : 3); ++variant)
                {
                    const bool modal = page == ms::ui::Page::Modal;
                    const bool master = page == ms::ui::Page::Master;
                    const int model = modal ? variant : 0;
                    set(processor, "modal_subMode", static_cast<float>(model));
                    set(processor, "modal_excFiltMode", 6);
                    set(processor, "modal_exciter", !master || variant > 0 ? 1.0f : 0.0f);
                    set(processor, "exciter_articulation", master && variant == 2 ? 1.0f : 0.0f);
                    set(processor, "modal_hammer", .5f);
                    editor.setSkin(skin);
                    editor.setSize(size.x, size.y);
                    if (master) editor.showMasterPage();
                    else editor.showEnginePage(modal);
                    if (page == ms::ui::Page::Resochord)
                        for (int string = 0; string < 6; ++string)
                        {
                            editor.selectString(string);
                            for (auto* item : controls)
                                if (item->isVisible() && item->pageId() == EditorModel::kResochordPage)
                                    reached.insert(item->parameterId());
                        }
                    editor.selectString(0);
                    const auto& editorModel = editor.model();
                    for (auto* item : controls)
                    {
                        require(!item->bounds().isEmpty(), "zero-size parameter control: " + item->parameterId());
                        require(editorModel.pageBounds(item->pageId()).contains(item->bounds()), "control outside page: " + item->parameterId());
                        if (editorModel.isEffectivelyVisible(*item)) reached.insert(item->parameterId());
                        // The JUCE view must agree with the model it renders.
                        const auto* rendered = editor.viewFor(item->parameterId());
                        require(rendered->isVisible() == item->isVisible() && rendered->isEnabled() == item->isEnabled()
                                && rendered->getBounds() == juce::Rectangle<int>(item->bounds().x, item->bounds().y, item->bounds().w, item->bounds().h),
                                "view out of sync with model: " + item->parameterId());
                    }
                    for (auto* item : controls)
                        for (auto* other : controls)
                            if (item != other && item->isVisible() && other->isVisible() && item->pageId() == other->pageId())
                                require(!item->bounds().intersects(other->bounds()), "overlapping controls: " + item->parameterId() + "/" + other->parameterId());
                    for (const float scale : {1.0f, 1.5f, 2.0f})
                    {
                        const auto name = juce::String(skin == 0 ? "graphite" : "porcelain") + "_" + (master ? "master" : modal ? "modal" : "reso")
                            + "_" + juce::String(model) + "_" + juce::String(variant) + "_" + juce::String(size.x) + "x" + juce::String(size.y)
                            + "_" + juce::String(juce::roundToInt(scale * 100)) + ".png";
                        const double started = juce::Time::getMillisecondCounterHiRes();
                        auto image = editor.createComponentSnapshot(editor.getLocalBounds(), true, scale, juce::SoftwareImageType{});
                        const double renderMs = juce::Time::getMillisecondCounterHiRes() - started;
                        require(image.getWidth() == juce::roundToInt(static_cast<float>(size.x) * scale)
                                 && image.getHeight() == juce::roundToInt(static_cast<float>(size.y) * scale), "snapshot scale dimensions");
                        auto stream = directory.getChildFile(name).createOutputStream();
                        require(stream && stream->setPosition(0) && stream->truncate().wasOk()
                                 && juce::PNGImageFormat().writeImageToStream(image, *stream), "write native screenshot");
                        auto* row = new juce::DynamicObject();
                        row->setProperty("file", name);
                        row->setProperty("renderMs", renderMs);
                        row->setProperty("width", image.getWidth());
                        row->setProperty("height", image.getHeight());
                        captures.add(juce::var(row));
                    }
                }
    // Capture the owner's two explicit states as well: Scale-only menu and
    // the fixed filter column with Off/disabled Cutoff and Shelf gain.
    for (int skin = 0; skin < 2; ++skin)
      for (const bool modal : {false, true})
      {
        editor.setSkin(skin);
        set(processor, "reso_scMode", 1);
        set(processor, "modal_subMode", 0);
        set(processor, "modal_excFiltMode", 0);
        editor.showEnginePage(modal);
        for (const float scale : {1.0f, 1.5f, 2.0f})
        {
            const auto name = juce::String(skin == 0 ? "graphite" : "porcelain")
                + (modal ? "_modal_filter_off_" : "_reso_scale_") + "1080x720_"
                + juce::String(juce::roundToInt(scale * 100)) + ".png";
            auto image = editor.createComponentSnapshot(editor.getLocalBounds(), true, scale, juce::SoftwareImageType{});
            auto stream = directory.getChildFile(name).createOutputStream();
            require(stream && stream->setPosition(0) && stream->truncate().wasOk()
                && juce::PNGImageFormat().writeImageToStream(image, *stream), "write Off/Scale capture");
            auto* row = new juce::DynamicObject();
            row->setProperty("file", name); row->setProperty("width", image.getWidth()); row->setProperty("height", image.getHeight());
            captures.add(juce::var(row));
        }
      }
    require(reached == ids, "not all parameters reachable by navigation");
    juce::Array<juce::var> parameters;
    int parameterIndex = 0;
    for (auto* parameter : processor.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter);
        require(ranged != nullptr, "parameter inventory type");
        const auto& range = ranged->getNormalisableRange();
        auto* row = new juce::DynamicObject();
        row->setProperty("index", parameterIndex++);
        row->setProperty("id", ranged->paramID);
        row->setProperty("name", ranged->getName(128));
        row->setProperty("unit", ranged->getLabel());
        row->setProperty("minimum", range.start);
        row->setProperty("maximum", range.end);
        row->setProperty("interval", range.interval);
        row->setProperty("skew", range.skew);
        row->setProperty("defaultNormalized", ranged->getDefaultValue());
        row->setProperty("defaultValue", ranged->convertFrom0to1(ranged->getDefaultValue()));
        row->setProperty("defaultText", ranged->getText(ranged->getDefaultValue(), 128));
        row->setProperty("automatable", ranged->isAutomatable());
        row->setProperty("choices", ranged->getAllValueStrings());
        parameters.add(juce::var(row));
    }
    require(directory.getChildFile("parameters.json").replaceWithText(juce::JSON::toString(parameters)), "parameter manifest");
    require(directory.getChildFile("captures.json").replaceWithText(juce::JSON::toString(captures)), "capture manifest");
    std::cout << "PASS: fixed-size snapshots, 92 unique controls reachable, 105 parameter identities\n";
}

int main(int argc, char** argv)
{
    try
    {
        juce::ScopedJuceInitialiser_GUI gui;
#if MS_ENABLE_VISAGE && JUCE_WINDOWS
        if (argc >= 2 && std::string_view(argv[1]) == "--visage-host-smoke")
        {
            visageHostSmoke(argc > 2 ? juce::File(juce::String::fromUTF8(argv[2])) : juce::File{});
            return 0;
        }
#endif
        editingContract();
#if MS_ENABLE_VISAGE
        kitBindingContract();
#endif
        stateContract();
        adaptiveLayoutContract();
        audioContract();
        if (argc > 1) screenshots(juce::File(juce::String::fromUTF8(argv[1])));
        std::cout << "PASS: native numeric editing, unified harmony, fixed layout, host-only skin, exact navigation/audio invariance\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
