#include "ControlModel.h"
#include "dsp/ModalSynth.h"

#include <cmath>
#include <cstdlib>

namespace ms::model
{
ControlModel::ControlModel(juce::AudioProcessorValueTreeState& state, juce::String id, juce::String title, Style style,
                           juce::String pageId)
    : state_(state), parameter_(*state.getParameter(id)), id_(std::move(id)),
      title_(title.isEmpty() ? state.getParameter(id_)->getName(128) : std::move(title)), pageId_(std::move(pageId)), style_(style)
{
    if (id_ == "modal_exciter" || dynamic_cast<juce::AudioParameterChoice*>(&parameter_) != nullptr) kind_ = Kind::Choice;
    else if (dynamic_cast<juce::AudioParameterBool*>(&parameter_) != nullptr) kind_ = Kind::Toggle;
    refreshChoice();
}

bool ControlModel::percentage() const
{
    return id_ == "blend" || id_ == "mix" || id_.endsWith("Fb") || id_.endsWith("Lv");
}

bool ControlModel::frequency() const
{
    return id_.endsWith("Freq") || id_.endsWith("Damp") || id_ == "modal_freq" || id_ == "modal_excFiltCut";
}

bool ControlModel::chordMenu() const
{
    return id_ == "reso_scType" && state_.getRawParameterValue("reso_scMode")->load() == 2.0f;
}

double ControlModel::value() const { return parameter_.convertFrom0to1(parameter_.getValue()); }

juce::String ControlModel::displayText() const
{
    if (id_ == "modal_exciter") return selectedChoiceText();
    const double v = value();
    if (id_ == "blend")
        return juce::String(juce::roundToInt((1.0 - v) * 100.0)) + "% R / " + juce::String(juce::roundToInt(v * 100.0)) + "% M";
    if (id_ == "reso_combMode")
    {
        if (state_.getRawParameterValue("reso_modelExtension")->load() == 1.0f) return "Coupled Strings";
        return state_.getRawParameterValue("reso_classicDispersion")->load() > 0.5f
            ? juce::String("Classic Dispersion") : parameter_.getText(parameter_.convertTo0to1(static_cast<float>(v)), 128);
    }
    if (id_ == "modal_shape" || id_ == "modal_mat")
    {
        const bool shape = id_ == "modal_shape";
        const auto* names = shape ? ModalSynth::shapeNames : ModalSynth::materialNames;
        const int last = shape ? ModalSynth::NUM_SHAPES - 1 : ModalSynth::NUM_MATERIALS - 1;
        const int index = juce::jlimit(0, last, static_cast<int>(v));
        const double fraction = v - index;
        return fraction < 0.005 || index == last ? juce::String(names[index])
            : juce::String(names[index]) + " / " + names[index + 1] + " " + juce::String(fraction, 2);
    }
    if (kind_ == Kind::Choice) return selectedChoiceText();
    if (kind_ == Kind::Toggle) return v > 0.5 ? "On" : "Off";
    if (percentage()) return juce::String(v * 100.0, id_ == "reso_crossFb" ? 1 : 0) + "%";
    if (frequency()) return v >= 1000.0 ? juce::String(v / 1000.0, 2) + " kHz" : juce::String(v, 1) + " Hz";
    if (id_ == "outputDb" || id_ == "modal_excShelfGain") return (v > 0.0 ? "+" : "") + juce::String(v, 1) + " dB";
    if (id_.startsWith("reso_det") && id_ != "reso_detuneSens") return (v > 0.0 ? "+" : "") + juce::String(v, 1) + " ct";
    if (id_ == "modal_decay") return juce::String(v, 2) + " s";
    if (parameter_.isDiscrete() || dynamic_cast<const juce::AudioParameterInt*>(&parameter_) != nullptr)
        return juce::String(juce::roundToInt(v));
    return juce::String(v, 2);
}

double ControlModel::doubleClickDefault() const { return parameter_.convertFrom0to1(parameter_.getDefaultValue()); }

juce::String ControlModel::tooltip() const
{
    const auto& range = parameter_.getNormalisableRange();
    juce::String help = parameter_.getName(128) + "\nRange: " + juce::String(range.start) + " to " + juce::String(range.end);
    if (id_ == "modal_exciter") return "Choose audio, MIDI, or both for wet excitation. Pitch and the dry signal are independent.";
    if (id_ == "exciter_target") return "Select which engine receives the internal MIDI excitation.";
    if (id_ == "exciter_articulation") return "Strike fires once per note. Sustain supplies broadband energy while keys are held.";
    if (id_ == "blend") help = "Balances the two parallel wet engines: left Resochord, right ModalSynth. Both engines keep processing; Mix adds dry input only once.";
    if (id_ == "mix") help = "Global dry/wet. The dry input is mixed only once.";
    if (id_ == "reso_stringLoop") help = "Pitch-compensated string loop. Switching this can change the string tone.";
    if (id_ == "reso_outGuard") help = "Stereo-linked master sample-peak limiter after Dry/Wet and Output gain. Ceiling -0.3 dBFS, instant attack, 80 ms release, zero lookahead/latency. Not true-peak protection. Bypass returns the original input.";
    if (id_ == "reso_combLink") help = "Use string 1 feedback and damping for all enabled strings. Each string's Level remains independent and editable, including while Link is on.";
    if (id_ == "reso_bow") help = "Adds smooth bowed sustain while external audio is present. Follows input activity and releases after silence; not a permanent noise generator. Pressure controls friction strength in real time.";
    if (id_ == "reso_combMode") help = "Morph between Harmonic, Negative and Dispersion. Classic Dispersion has its own selector.";
    if (id_ == "reso_classicDispersion") help = "Classic Dispersion adds a mild pitch and overtone offset to the harmonic string loop.";
    if (id_ == "reso_modelExtension") help = "Coupled Strings adds a second string a fifth above. Its bridge transfers energy between both strings.";
    if (id_ == "modal_modes") help = "Modal mode count. The engine uses an even effective count.";
    static const std::pair<const char*, const char*> explanations[] {
        {"outputDb", "Master output gain in dB, after Dry/Wet and before Limiter. Raising this also drives the master limiter when it is enabled."},
        {"bypass", "Return the original unprocessed input with a short transition. Engines continue advancing; bypass does not erase their tails. Limiter is bypassed too."},
        {"reso_scMode", "Free: independent string tuning. Scale: quantize strings to Root/Scale. Chord: build a voicing from String 1, including its octave. MIDI / MIDI All follow played notes."},
        {"reso_scRoot", "Tonal root used for scale quantization and chord tuning. String 1 Frequency sets the chord register, not a separate octave control."},
        {"reso_scType", "Pitch mode chooses this menu's contents: Chord shows chord voicings only; Scale shows scales only. The two selections are remembered independently. Custom (saved) identifies a legacy custom chord without changing its sound."},
        {"reso_detuneSens", "Global structured string detune depth: offsets each string by a different amount for a wider, less perfectly aligned chord. Individual Detune remains in the selected string inspector."},
        {"reso_strike", "Adds a brief, band-limited strike on a new input onset, exciting the strings rather than passing the dry attack through. Top of the range is deliberately stronger; a held note does not keep producing noise."},
        {"reso_tilt", "Tilts resonator colour toward low frequencies at the left and high frequencies at the right. Centre is neutral; this is not a global output gain."},
        {"reso_combSpread", "Offsets string pickup panning between left and right. Zero keeps the strings centred; higher values widen the resonances, not the dry input."},
        {"reso_exciteAir", "Adds upper-frequency compensation to the external string excitation. Helps dull sources excite high resonances without boosting the cross-feedback path."},
        {"reso_softness", "Plasmonic-style soft voice (RHI-RE-001): relaxes the loop/output saturation, removes Buzz nonlinear saturation while keeping its linear moving-pickup high-frequency sparkle, scales per-string excitation with damping, and deepens the even-tail 2/(1+L) levelling. It does not add a fixed low-pass or override Excite Air. Zero is the exact legacy voice."},
        {"reso_outputPosition", "Moves the virtual string pickup position, changing harmonic cancellations and the balance of the resonant tail."},
        {"reso_buzz", "Adds nonlinear buzz texture to the resonant pickup's upper band. Low and low-mid frequencies are protected by the 350 Hz split; this does not add an extra copy of the original attack or feed distortion back into the string."},
        {"reso_evenLevel", "Adaptive tail levelling: raises quiet decaying resonance relative to loud early resonance. Higher values make sustained details more audible; not a fixed compressor on the dry input."},
        {"reso_shimmer", "Adds stereo width and a longer tail using the original Shimmer mechanisms: a stronger right-channel Buzz pickup phase offset for decorrelation, a stronger level-linked feedback Swell, and a 6.8 kHz sparkle shelf. Zero is the exact legacy voice."},
        {"reso_bowPressure", "Bowing friction pressure, updated smoothly while audio plays. Works with Bow amount; does not create an always-on noise source when the input is silent."},
        {"modal_freq", "Fundamental tuning of the modal body in Hz. Pitch mode, Root and Scale can quantize it or let MIDI determine the played pitch."},
        {"modal_decay", "Resonance decay time in seconds. Material, Brightness and Decay envelope shape how individual modes fade; Freeze can extend the tail independently."},
        {"modal_shape", "Continuously morphs body geometry and its modal frequency pattern. Intermediate values blend adjacent shapes without a hard model switch."},
        {"modal_mat", "Continuously morphs material character, changing modal damping and spectral balance. Intermediate values blend adjacent materials."},
        {"modal_pipe", "Invert feedback-loop polarity in Sympathetic and Inharmonic strings for a closed-pipe style resonance. Available only in those two models."},
        {"modal_bright", "Controls high-mode damping and body brightness. Higher values retain more upper resonance; it is not simply output treble gain."},
        {"modal_spread", "Controls spacing and spread of the body resonances. The audible effect depends on the selected model and geometry."},
        {"modal_modes", "Number of resonant modes, 4 to 32; effective count is even. More modes add spectral density and CPU cost, not necessarily more fundamental level."},
        {"modal_excite", "Virtual excitation position on the body: changes the strengths of the modes driven by incoming audio or a strike."},
        {"modal_listen", "Virtual pickup position on the body: changes how strongly each resonant mode is heard."},
        {"modal_inharm", "Detunes mode relationships away from a harmonic series. Most useful in the Inharmonic model for metallic and irregular body spectra."},
        {"modal_tension", "Input-driven pitch shift in the Modal body: stronger excitation raises all modal frequencies, then relaxes. Zero leaves static tuning unchanged."},
        {"modal_decEnv", "Amount of input-envelope modulation of modal decay. Higher settings make decay respond more strongly to source dynamics."},
        {"modal_velBright", "MIDI velocity changes the Modal body's brightness, including with MIDI exciter off. Available only in the Modal model; other models do not use this control."},
        {"modal_exciter", "Enable the internal MIDI-triggered exciter. Incoming audio still excites the body; this switch adds note-triggered strikes rather than muting audio input."},
        {"modal_excPitch", "Let the internal exciter track played pitch instead of using a fixed excitation pitch. Mainly relevant when MIDI exciter is enabled."},
        {"modal_harmonics", "Drive adds normalized tanh saturation to the excitation before it reaches the resonator. Applies after the input filter and MIDI exciter; the dry input is not driven."},
        {"modal_excFiltMode", "Filter for external audio before MIDI excitation is added: Off, LP, HP, BP, Comb, Formant or Hi Shelf. The layout stays fixed: Cutoff is disabled when Off; Shelf gain is enabled only for Hi Shelf."},
        {"modal_excFiltCut", "Frequency of the excitation filter in Hz. Effect depends on Excitation filter mode; Off leaves excitation unfiltered."},
        {"modal_excShelfGain", "High-shelf gain in dB for the excitation filter's Hi Shelf mode. Other filter modes do not use this shelf gain."},
        {"modal_freeze", "Extend the existing resonator state toward near-infinite sustain. Does not generate a note by itself; feed audio or MIDI excitation first."},
        {"modal_stretch", "Stretches the body structure's mode relationships. Useful for moving between more harmonic and more dispersive resonance patterns."},
        {"modal_stereo", "Separates odd and even modal components in stereo. Zero reduces this split; higher settings widen the resonant body, not the original dry source."},
        {"modal_hammer", "Blend the internal MIDI pulse with a physical hammer strike."},
        {"modal_hardness", "Hardness of the internal hammer: changes attack bandwidth and brightness. Requires an excitation event; does not add continuous noise."},
        {"modal_hitY", "Second strike-position coordinate used by the Grid membrane. Changes the spatial pattern excited on the grid; other models may not use it."},
        {"modal_scMode", "Choose free tuning, scale quantization or MIDI pitch control for ModalSynth. This is independent of Resochord's pitch mode."},
        {"modal_scRoot", "Root note for ModalSynth scale quantization. Does not change the independent Resochord root."},
        {"modal_scType", "Scale used by ModalSynth pitch quantization. Active according to Pitch mode; does not change Resochord's Scale / Chord menu."}
    };
    for (const auto& explanation : explanations) if (id_ == explanation.first) help = explanation.second;
    if (id_.startsWith("reso_c") && id_.length() > 7 && juce::CharacterFunctions::isDigit(id_[6]))
    {
        if (id_.endsWith("On")) help = "Enable this string's resonant output. Selecting its header only changes which controls are displayed; this switch changes the sound.";
        if (id_.endsWith("Freq")) help = "String tuning in Hz. In Chord mode String 1 sets the whole chord's register; other strings follow the selected voicing. Free mode allows independent tuning.";
        if (id_.endsWith("Fb")) help = "String feedback / sustain amount. Higher values make the tail longer and more resonant. With Link enabled, String 1 supplies feedback for all enabled strings.";
        if (id_.endsWith("Damp")) help = "String damping cutoff in Hz. Lower values darken the recirculating tail. With Link enabled, String 1 supplies damping for all enabled strings.";
        if (id_.endsWith("Lv")) help = "This string's resonant level, not dry input level. Always independent, including when Link is enabled. Lowering String 1 Level does not lower any other string; selection is never a solo operation.";
    }
    if (id_.startsWith("reso_det") && id_ != "reso_detuneSens") help = "Fine tuning of this individual string in cents, added to its tuned pitch. Separate from the global structured String detune depth in the tuning row.";
    if (id_.startsWith("reso_chInt")) help = "Custom chord interval in scale degrees relative to String 1. Used only in Chord mode when Scale / Chord selects a scale, not a named chord voicing.";
    return help;
}

juce::String ControlModel::readoutTooltip() const
{
    return tooltip() + "\nDouble-click the value to type; double-click the track or knob to reset; right-click for default.";
}

void ControlModel::beginGesture() { parameter_.beginChangeGesture(); }
void ControlModel::setNormalised(float v) { parameter_.setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v)); }
void ControlModel::endGesture() { parameter_.endChangeGesture(); }

void ControlModel::writeWithGesture(juce::RangedAudioParameter& target, float physical)
{
    target.beginChangeGesture();
    target.setValueNotifyingHost(target.convertTo0to1(physical));
    target.endChangeGesture();
}

void ControlModel::restoreDefault()
{
    if (chordMenu())
    {
        auto* voicing = state_.getParameter("reso_chordTable");
        voicing->beginChangeGesture();
        voicing->setValueNotifyingHost(voicing->getDefaultValue());
        voicing->endChangeGesture();
    }
    else
    {
        parameter_.beginChangeGesture();
        parameter_.setValueNotifyingHost(parameter_.getDefaultValue());
        parameter_.endChangeGesture();
    }
    refreshChoice();
}

bool ControlModel::commitText(const juce::String& input)
{
    if (!acceptsText()) return false;
    const auto trimmed = input.trim();
    const auto utf8 = trimmed.toRawUTF8();
    char* end = nullptr;
    double v = std::strtod(utf8, &end);
    const auto suffix = juce::String::fromUTF8(end).trim().toLowerCase();
    bool valid = end != utf8 && std::isfinite(v);
    if (suffix == "%" && percentage()) v /= 100.0;
    else if (suffix == "khz" && frequency()) v *= 1000.0;
    else if (suffix == "hz" && frequency()) {}
    else if (suffix == "db" && (id_ == "outputDb" || id_ == "modal_excShelfGain")) {}
    else if (suffix == "ct" && id_.startsWith("reso_det") && id_ != "reso_detuneSens") {}
    else if (suffix == "s" && id_ == "modal_decay") {}
    else if (!suffix.isEmpty()) valid = false;
    const auto& range = parameter_.getNormalisableRange();
    valid = valid && std::isfinite(v) && v >= range.start && v <= range.end;
    if (!valid)
    {
        inputError_ = true;
        return false;
    }
    inputError_ = false;
    writeWithGesture(parameter_, static_cast<float>(v));
    if (id_ == "reso_combMode")
    {
        if (auto& classic = *state_.getParameter("reso_classicDispersion"); classic.getValue() > 0.5f)
            writeWithGesture(classic, 0.0f);
        if (auto& extra = *state_.getParameter("reso_modelExtension"); extra.getValue() > 0.0f)
            writeWithGesture(extra, 0.0f);
    }
    return true;
}

std::vector<ChoiceItem> ControlModel::choiceItems() const
{
    std::vector<ChoiceItem> items;
    if (kind_ != Kind::Choice) return items;
    if (id_ == "modal_exciter") return { { 1, "Audio" }, { 2, "MIDI" }, { 3, "Audio + MIDI" } };
    if (chordMenu())
    {
        auto* tables = dynamic_cast<juce::AudioParameterChoice*>(state_.getParameter("reso_chordTable"));
        for (int index = 1; index < tables->choices.size(); ++index) items.push_back({ 100 + index, tables->choices[index] });
        return items;
    }
    const auto& choices = dynamic_cast<juce::AudioParameterChoice&>(parameter_).choices;
    for (int index = 0; index < choices.size(); ++index) items.push_back({ 1 + index, choices[index] });
    return items;
}

int ControlModel::selectedChoiceId() const
{
    if (kind_ != Kind::Choice) return 0;
    if (id_ == "modal_exciter")
        return value() < 0.5 ? 1 : state_.getRawParameterValue("exciter_audio_when_midi")->load() > 0.5f ? 3 : 2;
    if (chordMenu())
    {
        const int voicing = juce::roundToInt(state_.getRawParameterValue("reso_chordTable")->load());
        return voicing > 0 ? 100 + voicing : 0;
    }
    return 1 + juce::roundToInt(value());
}

juce::String ControlModel::selectedChoiceText() const
{
    const int selected = selectedChoiceId();
    for (const auto& item : choiceItems()) if (item.id == selected) return item.text;
    return choicePlaceholder();
}

juce::String ControlModel::choicePlaceholder() const
{
    if (id_ != "reso_scType") return {};
    return chordMenu() ? "Custom (saved)" : "Select scale";
}

void ControlModel::selectChoice(int itemId)
{
    if (!enabled_ || kind_ != Kind::Choice || itemId <= 0) return;
    if (id_ == "modal_exciter")
    {
        if (itemId > 3) return;
        auto* audio = state_.getParameter("exciter_audio_when_midi");
        if (itemId != 1 && audio->getValue() != static_cast<float>(itemId == 3))
            writeWithGesture(*audio, itemId == 3 ? 1.0f : 0.0f);
        const float enabled = itemId == 1 ? 0.0f : 1.0f;
        if (parameter_.getValue() != enabled) writeWithGesture(parameter_, enabled);
        return;
    }
    if (id_ == "reso_scType" && itemId >= 100)
        writeWithGesture(*state_.getParameter("reso_chordTable"), static_cast<float>(itemId - 100));
    else if (itemId < 100)
        writeWithGesture(parameter_, static_cast<float>(itemId - 1));
}

bool ControlModel::refreshChoice()
{
    if (id_ != "reso_scType") return false;
    const int mode = chordMenu() ? 1 : 0;
    if (mode == choiceMode_) return false;
    choiceMode_ = mode;
    title_ = mode == 1 ? "Chord" : "Scale";
    ++choiceRevision_;
    return true;
}
}
