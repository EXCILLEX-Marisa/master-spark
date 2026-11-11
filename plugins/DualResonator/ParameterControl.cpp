#include "ParameterControl.h"
#include "dsp/ModalSynth.h"
#include <cmath>
#include <cstdlib>

ParameterControl::ParameterControl(juce::AudioProcessorValueTreeState& state, juce::String id,
                                   juce::String title, Style style)
    : state_(state), parameter_(*state.getParameter(id)), id_(std::move(id)), title_(std::move(title)), style_(style)
{
    setComponentID(id_);
    setTitle(title_.isEmpty() ? parameter_.getName(128) : title_);
    setDescription(parameter_.getName(128));
    const bool modal = id_.startsWith("modal_");
    slider_.getProperties().set("modal", modal);
    readout_.getProperties().set("modal", modal);
    toggle_.getProperties().set("modal", modal);
    readout_.getProperties().set("readout", true);
    readout_.getProperties().set("alignRight", style_ == Style::Channel);
    readout_.getProperties().set("fontSize", style_ == Style::Frequency ? 17.0f : style_ == Style::Macro ? 18.0f : 13.0f);
    slider_.setComponentID(id_ + ".slider");
    readout_.setComponentID(id_ + ".readout");
    editor_.setComponentID(id_ + ".edit");
    combo_.setComponentID(id_ + ".choice");
    toggle_.setComponentID(id_ + ".toggle");
    slider_.setTitle(parameter_.getName(128));
    readout_.setTitle("Edit " + parameter_.getName(128));
    combo_.setTitle(parameter_.getName(128));
    toggle_.setTitle(parameter_.getName(128));
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(&parameter_))
    {
        addAndMakeVisible(combo_);
        if (id_ == "reso_scType")
        {
            combo_.onChange = [this]
            {
                const int selection = combo_.getSelectedId();
                const auto set = [this](const char* name, float value)
                {
                    auto* target = state_.getParameter(name);
                    target->beginChangeGesture();
                    target->setValueNotifyingHost(target->convertTo0to1(value));
                    target->endChangeGesture();
                };
                if (selection >= 100) set("reso_chordTable", static_cast<float>(selection - 100));
                else if (selection > 0) set("reso_scType", static_cast<float>(selection - 1));
            };
            refreshChoice();
        }
        else
        {
            combo_.addItemList(choice->choices, 1);
            comboAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state, id_, combo_);
        }
    }
    else if (dynamic_cast<juce::AudioParameterBool*>(&parameter_) != nullptr)
    {
        toggle_.setButtonText(title_);
        addAndMakeVisible(toggle_);
        buttonAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state, id_, toggle_);
    }
    else
    {
        slider_.setSliderStyle(style_ == Style::Macro ? juce::Slider::RotaryHorizontalVerticalDrag
            : style_ == Style::Fader ? juce::Slider::LinearVertical : juce::Slider::LinearHorizontal);
        slider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider_.setScrollWheelEnabled(false);
        slider_.setPopupMenuEnabled(false);
        slider_.setPopupDisplayEnabled(false, false, nullptr);
        slider_.onValueChange = [this] { updateReadout(); };
        addAndMakeVisible(slider_);
        addAndMakeVisible(readout_);
        sliderAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state, id_, slider_);
        slider_.setDoubleClickReturnValue(true, parameter_.convertFrom0to1(parameter_.getDefaultValue()));
        addChildComponent(editor_);
        editor_.onCommit = [this](const juce::String& value) { return commitText(value); };
        editor_.onCancel = [this] { cancelEdit(); };
        updateReadout();
    }
    const auto& range = parameter_.getNormalisableRange();
    juce::String help = parameter_.getName(128) + "\nRange: " + juce::String(range.start) + " to " + juce::String(range.end);
    if (id_ == "blend") help = "Balances the two parallel wet engines: left Resochord, right ModalSynth. Both engines keep processing; Mix adds dry input only once.";
    if (id_ == "mix") help = "Global dry/wet. The dry input is mixed only once.";
    if (id_ == "reso_stringLoop") help = "Pitch-compensated string loop. Switching this can change the string tone.";
    if (id_ == "reso_outGuard") help = "Stereo-linked master sample-peak limiter after Dry/Wet and Output gain. Ceiling -0.3 dBFS, instant attack, 80 ms release, zero lookahead/latency. Not true-peak protection. Bypass returns the original input.";
    if (id_ == "reso_combLink") help = "Use string 1 feedback and damping for all enabled strings. Each string's Level remains independent and editable, including while Link is on.";
    if (id_ == "reso_bow") help = "Adds smooth bowed sustain while external audio is present. Follows input activity and releases after silence; not a permanent noise generator. Pressure controls friction strength in real time.";
    if (id_ == "reso_combMode") help = "Continuous model mix: 0 Harmonic, 1 Negative (+12 semitones internally), 2 Dispersion. Independent tails; 20 ms smoothing.";
    if (id_ == "modal_modes") help = "Modal mode count. The engine uses an even effective count.";
    const std::pair<const char*, const char*> explanations[] {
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
        {"modal_subMode", "Select the resonating body algorithm: Modal, Sympathetic, Inharmonic or Grid. Model changes can alter the harmonic structure and decay behaviour."},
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
        {"modal_hammer", "Amount and character of hammer excitation for note-triggered strikes. Works with MIDI exciter and Hardness; not the Resochord Strike control."},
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
    slider_.setTooltip(help);
    readout_.setTooltip(help + "\nDouble-click the value to type; double-click the track or knob to reset; right-click for default.");
    combo_.setTooltip(help);
    toggle_.setTooltip(help);
    for (auto* child : getChildren()) child->addMouseListener(this, true);
}

ParameterControl::~ParameterControl()
{
    for (auto* child : getChildren()) child->removeMouseListener(this);
}

bool ParameterControl::percentage() const
{
    return id_ == "blend" || id_ == "mix" || id_.endsWith("Fb") || id_.endsWith("Lv");
}

juce::String ParameterControl::displayText() const
{
    const double value = slider_.getValue();
    if (id_ == "blend")
        return juce::String(juce::roundToInt((1.0 - value) * 100.0)) + "% R / "
             + juce::String(juce::roundToInt(value * 100.0)) + "% M";
    if (id_ == "reso_combMode") return parameter_.getText(parameter_.convertTo0to1(static_cast<float>(value)), 128);
    if (id_ == "modal_shape" || id_ == "modal_mat")
    {
        const bool shape = id_ == "modal_shape";
        const auto* names = shape ? ModalSynth::shapeNames : ModalSynth::materialNames;
        const int last = shape ? ModalSynth::NUM_SHAPES - 1 : ModalSynth::NUM_MATERIALS - 1;
        const int index = juce::jlimit(0, last, static_cast<int>(value));
        const double fraction = value - index;
        return fraction < 0.005 || index == last ? juce::String(names[index])
            : juce::String(names[index]) + " / " + names[index + 1] + " " + juce::String(fraction, 2);
    }
    if (percentage()) return juce::String(value * 100.0, id_ == "reso_crossFb" ? 1 : 0) + "%";
    if (id_.endsWith("Freq") || id_.endsWith("Damp") || id_ == "modal_freq" || id_ == "modal_excFiltCut")
        return value >= 1000.0 ? juce::String(value / 1000.0, 2) + " kHz" : juce::String(value, 1) + " Hz";
    if (id_ == "outputDb" || id_ == "modal_excShelfGain")
        return (value > 0.0 ? "+" : "") + juce::String(value, 1) + " dB";
    if (id_.startsWith("reso_det") && id_ != "reso_detuneSens")
        return (value > 0.0 ? "+" : "") + juce::String(value, 1) + " ct";
    if (id_ == "modal_decay") return juce::String(value, 2) + " s";
    if (parameter_.isDiscrete() || dynamic_cast<const juce::AudioParameterInt*>(&parameter_) != nullptr)
        return juce::String(juce::roundToInt(value));
    return juce::String(value, 2);
}

void ParameterControl::updateReadout()
{
    readout_.setButtonText(displayText());
    if (style_ == Style::Macro)
        readout_.getProperties().set("fontSize", displayText().length() > 16 ? 14.0f : 18.0f);
    resized();
    repaint();
}

void ParameterControl::paint(juce::Graphics& graphics)
{
    auto* look = dynamic_cast<ResonatorLookAndFeel*>(&getLookAndFeel());
    const auto palette = look != nullptr ? look->palette() : ResonatorPalette::forSkin(0);
    if (style_ == Style::Field && sliderAttachment_)
    {
        graphics.setColour(palette.raised);
        graphics.fillRoundedRectangle(readout_.getBounds().toFloat(), 4.0f);
    }
    if (!buttonAttachment_)
    {
        graphics.setColour(palette.muted);
        graphics.setFont(ResonatorLookAndFeel::font(style_ == Style::Channel ? 11.5f : 12.5f));
        // 0.6.21: Level（Fader）字样与全宽滑块居中对齐。
        const auto titleJust = (style_ == Style::Macro || style_ == Style::Fader)
                                   ? juce::Justification::centred : juce::Justification::centredLeft;
        graphics.drawText(title_, 2, 0, getWidth() - 4, 19, titleJust, true);
    }
    if (inputError_)
    {
        graphics.setColour(palette.warning);
        graphics.setFont(ResonatorLookAndFeel::font(10.5f));
        graphics.drawText("Invalid / Esc", 2, getHeight() - 13, getWidth() - 4, 13, juce::Justification::centredLeft);
    }
}

void ParameterControl::resized()
{
    auto bounds = getLocalBounds().reduced(2, 0);
    const auto fitValue = [this](juce::Rectangle<int> slot)
    {
        const auto font = ResonatorLookAndFeel::font(static_cast<float>(readout_.getProperties()["fontSize"]));
        const int width = juce::jmin(slot.getWidth(), juce::GlyphArrangement::getStringWidthInt(font, readout_.getButtonText()) + 10);
        readout_.setBounds(slot.withSizeKeepingCentre(juce::jmax(0, width), juce::jmin(24, slot.getHeight())));
        editor_.setBounds(readout_.getBounds());
    };
    if (buttonAttachment_)
    {
        toggle_.setBounds(bounds.withSizeKeepingCentre(bounds.getWidth(), 32));
        return;
    }
    if (style_ == Style::Channel && sliderAttachment_)
    {
        fitValue({bounds.getX(), 17, bounds.getWidth(), 23});
        slider_.setBounds(bounds.getX(), 40, bounds.getWidth(), juce::jmax(22, getHeight() - 40));
        editor_.setBounds(readout_.getBounds());
        return;
    }
    bounds.removeFromTop(21);
    if (style_ == Style::Fader)
    {
        fitValue(bounds.removeFromBottom(26));
        slider_.setBounds(bounds.reduced(10, 3));
        editor_.setBounds(readout_.getBounds());
        return;
    }
    if (comboAttachment_ || id_ == "reso_scType")
    {
        combo_.setBounds(bounds.removeFromTop(32));
        return;
    }
    if (style_ == Style::Macro)
    {
        fitValue(bounds.removeFromBottom(26));
        slider_.setBounds(bounds);
    }
    else if (style_ == Style::Blend)
    {
        fitValue(bounds.removeFromTop(27));
        slider_.setBounds(bounds.removeFromTop(24));
    }
    else
    {
        fitValue(bounds.removeFromTop(style_ == Style::Frequency ? 33 : 26));
        slider_.setBounds(bounds.removeFromTop(18));
    }
    editor_.setBounds(readout_.getBounds());
}

void ParameterControl::beginEdit()
{
    if (!sliderAttachment_ || !isEnabled()) return;
    editing_ = true;
    inputError_ = false;
    readout_.setVisible(false);
    editor_.setVisible(true);
    editor_.toFront(true);
    editor_.begin(juce::String(slider_.getValue(), 9));
    repaint();
}

bool ParameterControl::commitText(const juce::String& input)
{
    if (!sliderAttachment_ || !isEnabled()) return false;
    const auto trimmed = input.trim();
    const auto utf8 = trimmed.toRawUTF8();
    char* end = nullptr;
    double value = std::strtod(utf8, &end);
    const auto suffix = juce::String::fromUTF8(end).trim().toLowerCase();
    bool valid = end != utf8 && std::isfinite(value);
    const bool frequency = id_.endsWith("Freq") || id_.endsWith("Damp") || id_ == "modal_freq" || id_ == "modal_excFiltCut";
    if (suffix == "%" && percentage()) value /= 100.0;
    else if (suffix == "khz" && frequency) value *= 1000.0;
    else if (suffix == "hz" && frequency) {}
    else if (suffix == "db" && (id_ == "outputDb" || id_ == "modal_excShelfGain")) {}
    else if (suffix == "ct" && id_.startsWith("reso_det") && id_ != "reso_detuneSens") {}
    else if (suffix == "s" && id_ == "modal_decay") {}
    else if (!suffix.isEmpty()) valid = false;
    const auto& range = parameter_.getNormalisableRange();
    valid = valid && std::isfinite(value) && value >= range.start && value <= range.end;
    if (!valid)
    {
        inputError_ = true;
        if (editing_) editor_.focusAndSelectAll();
        repaint();
        return false;
    }
    parameter_.beginChangeGesture();
    parameter_.setValueNotifyingHost(parameter_.convertTo0to1(static_cast<float>(value)));
    parameter_.endChangeGesture();
    slider_.setValue(parameter_.convertFrom0to1(parameter_.getValue()), juce::dontSendNotification);
    updateReadout();
    cancelEdit();
    return true;
}

void ParameterControl::cancelEdit()
{
    if (!editing_ && !inputError_) return;
    editing_ = false;
    inputError_ = false;
    editor_.close();
    readout_.setVisible(true);
    repaint();
}

void ParameterControl::enablementChanged()
{
    if (!isEnabled()) cancelEdit();
}

void ParameterControl::restoreDefault()
{
    if (id_ == "reso_scType" && state_.getRawParameterValue("reso_scMode")->load() == 2.0f)
    {
        auto* voicing = state_.getParameter("reso_chordTable");
        voicing->beginChangeGesture();
        voicing->setValueNotifyingHost(voicing->getDefaultValue());
        voicing->endChangeGesture();
        refreshChoice();
        return;
    }
    parameter_.beginChangeGesture();
    parameter_.setValueNotifyingHost(parameter_.getDefaultValue());
    parameter_.endChangeGesture();
    refreshChoice();
}

void ParameterControl::refreshChoice()
{
    if (id_ != "reso_scType") return;
    const int voicing = juce::roundToInt(state_.getRawParameterValue("reso_chordTable")->load());
    const bool chord = state_.getRawParameterValue("reso_scMode")->load() == 2.0f;
    if (choiceMode_ != static_cast<int>(chord))
    {
        choiceMode_ = static_cast<int>(chord);
        combo_.clear(juce::dontSendNotification);
        title_ = chord ? "Chord" : "Scale";
        setTitle(title_);
        combo_.setTextWhenNothingSelected(chord ? "Custom (saved)" : "Select scale");
        if (chord)
        {
            auto* tables = dynamic_cast<juce::AudioParameterChoice*>(state_.getParameter("reso_chordTable"));
            for (int index = 1; index < tables->choices.size(); ++index)
                combo_.addItem(tables->choices[index], 100 + index);
        }
        else
            combo_.addItemList(dynamic_cast<juce::AudioParameterChoice*>(&parameter_)->choices, 1);
        repaint();
    }
    combo_.setSelectedId(chord ? (voicing > 0 ? 100 + voicing : 0)
        : 1 + juce::roundToInt(state_.getRawParameterValue("reso_scType")->load()), juce::dontSendNotification);
}

void ParameterControl::setStyle(Style style)
{
    if (style_ == style) return;
    style_ = style;
    if (sliderAttachment_)
    {
        slider_.setSliderStyle(style == Style::Macro ? juce::Slider::RotaryHorizontalVerticalDrag
            : style == Style::Fader ? juce::Slider::LinearVertical : juce::Slider::LinearHorizontal);
        readout_.getProperties().set("fontSize", style == Style::Frequency ? 17.0f : style == Style::Macro ? 18.0f : 13.0f);
        readout_.getProperties().set("alignRight", style == Style::Channel);
        updateReadout();
    }
}

void ParameterControl::mouseDoubleClick(const juce::MouseEvent& event)
{
    if (event.originalComponent == &readout_ && !event.mods.isPopupMenu()) beginEdit();
}

void ParameterControl::mouseDown(const juce::MouseEvent& event)
{
    if (!event.mods.isPopupMenu() || !isEnabled()) return;
    juce::PopupMenu menu;
    menu.setLookAndFeel(&getLookAndFeel());
    menu.addItem(1, "Restore default");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
        [safe = juce::Component::SafePointer<ParameterControl>(this)](int result)
        { if (safe != nullptr && result == 1) safe->restoreDefault(); });
}
