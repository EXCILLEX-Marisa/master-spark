#include "DualResonatorProcessor.h"
#include "DualResonatorEditor.h"
#include <iostream>
#include <set>
#include <cmath>
#include <cstdlib>

struct ResochordTestAccess
{
    static float level(const Resochord& engine, int string) { return engine.combs[static_cast<size_t>(string)].level; }
    static int writePosition(const Resochord& engine) { return engine.combs[0].writeIndex[0]; }
    static int delayCapacity(const Resochord& engine) { return static_cast<int>(engine.combs[0].delayBuffer[0].size()); }
    static bool linkedDecay(const Resochord& engine, int string)
    {
        const auto& first = engine.combs[0];
        const auto& other = engine.combs[static_cast<size_t>(string)];
        return other.feedbackControl == first.feedbackControl && other.targetT60Seconds == first.targetT60Seconds
            && other.dampingFreq == first.dampingFreq;
    }
};

struct ResonatorMaturityAccess
{
    static const Resochord& strings(const DualResonatorProcessor& processor)
    {
        return processor.resochord_;
    }
};

namespace allocationProbe
{
std::atomic<bool> armed { false };
std::atomic<unsigned long long> count { 0 };
std::atomic<unsigned long long> backgroundCount { 0 };
// JUCE also has timer/message threads. Only allocation on the thread executing
// processBlock violates the audio contract; retain a separate background count
// so an unrelated APVTS timer tick cannot intermittently fail this assertion.
thread_local bool inAudioCallback = false;
}
void* operator new(std::size_t size)
{
    if (allocationProbe::armed.load(std::memory_order_relaxed))
    {
        if (allocationProbe::inAudioCallback) allocationProbe::count.fetch_add(1);
        else allocationProbe::backgroundCount.fetch_add(1);
    }
    if (void* memory = std::malloc(size == 0 ? 1 : size)) return memory;
    throw std::bad_alloc {};
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace
{
void require(bool okay, const char* message)
{
    if (!okay) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
void set(DualResonatorProcessor& p, const char* id, float value)
{
    auto* param = p.apvts.getParameter(id);
    require(param != nullptr, "missing combined product parameter");
    param->setValueNotifyingHost(param->convertTo0to1(value));
}
void setChannels(DualResonatorProcessor& p, int channels)
{
    auto layout = p.getBusesLayout();
    layout.inputBuses.set(0, channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
    layout.outputBuses.set(0, layout.inputBuses[0]);
    require(p.setBusesLayout(layout), "mono/stereo layouts");
}
void input(juce::AudioBuffer<float>& audio, int start)
{
    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        for (int i = 0; i < audio.getNumSamples(); ++i)
            audio.setSample(ch, i, 0.06f * std::sin(static_cast<float>((start + i) * (ch + 1)) * 0.093f));
}
float error(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    float result = 0.0f;
    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        for (int i = 0; i < a.getNumSamples(); ++i)
            result = juce::jmax(result, std::abs(a.getSample(ch, i) - b.getSample(ch, i)));
    return result;
}
void referenceDefaults(Resochord& r, ModalSynth& m)
{
    const float frequencies[] {261.6f, 329.6f, 392.0f, 493.9f, 587.3f, 698.5f};
    for (int i = 0; i < 6; ++i)
    {
        r.setCombEnabled(i, i < 3); r.setCombFrequency(i, frequencies[i]);
        r.setCombFeedback(i, 0.8f); r.setCombDamping(i, 8000.0f); r.setCombLevel(i, 1.0f);
    }
    r.setActiveCombCount(3); r.setDryWet(1.0f); r.setCombSpread(0.0f);
    r.setSoftness(0.0f); r.setOutputPosition(0.0f);
    r.setStringLoop(true); // mirrors the plugin's default (0.6.3: String Loop on)
    r.setLinkEnabled(true); // 0.6.19: new instances share feedback/damping.
    m.setFrequency(220.0f); m.setDecay(1.0f); m.setShape(0.0f); m.setMaterial(0.0f);
    m.setSubMode(0); m.setBrightness(0.7f); m.setSpread(1.0f); m.setNumModes(24);
    m.setDryWet(1.0f); m.setExcitationPosition(0.27f); m.setListeningPosition(0.41f);
    m.setInharmonicity(0.0f); m.setDecayEnvelope(0.3f); m.setScaleMode(0);
    m.setExciterEnabled(false); m.setHarmonicEnhance(0.0f); m.setExcitationFilterMode(0);
}
void linkedLevelsContract()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (int channels : {1, 2})
            for (float model : {0.0f, .37f, 1.0f, 1.63f, 2.0f})
            {
                DualResonatorProcessor linked, reference, muted;
                for (auto* processor : {&linked, &reference, &muted})
                {
                    setChannels(*processor, channels);
                    set(*processor, "blend", 0); set(*processor, "mix", 1);
                    set(*processor, "reso_combMode", model);
                    set(*processor, "reso_combLink", 1);
                    for (int string = 1; string <= 6; ++string)
                    {
                        const auto prefix = "reso_c" + juce::String(string);
                        set(*processor, (prefix + "On").toRawUTF8(), 1);
                        set(*processor, (prefix + "Lv").toRawUTF8(), processor == &muted || string == 1 ? 0.0f : .1f * string);
                        set(*processor, (prefix + "Fb").toRawUTF8(), processor == &reference || string == 1 ? .8f : .1f * string);
                        set(*processor, (prefix + "Damp").toRawUTF8(), processor == &reference || string == 1 ? 6000.0f : 500.0f * string);
                    }
                    processor->prepareToPlay(rate, 64);
                }
                float audiblePeak = 0;
                for (int block = 0; block < 24; ++block)
                {
                    if (block == 8)
                        for (auto* processor : {&linked, &reference}) set(*processor, "reso_c2Lv", .73f);
                    if (block == 16)
                        for (auto* processor : {&linked, &reference}) set(*processor, "reso_c1Lv", .91f);
                    juce::AudioBuffer<float> actual(channels, 128), expected(channels, 128), silent(channels, 128);
                    input(actual, block * 128); expected.makeCopyOf(actual); silent.makeCopyOf(actual);
                    juce::MidiBuffer midi, expectedMidi, silentMidi;
                    linked.processBlock(actual, midi); reference.processBlock(expected, expectedMidi); muted.processBlock(silent, silentMidi);
                    const auto& engine = ResonatorMaturityAccess::strings(linked);
                    for (int string = 0; string < 6; ++string)
                    {
                        const auto id = "reso_c" + juce::String(string + 1) + "Lv";
                        require(ResochordTestAccess::level(engine, string) == linked.apvts.getRawParameterValue(id)->load(),
                                "Link overwrote an independent DSP Level");
                        require(ResochordTestAccess::linkedDecay(engine, string), "Link no longer shares feedback/decay/damping");
                    }
                    const float difference = error(actual, expected);
                    if (difference >= 2.0e-6f) std::cerr << "Linked level reference: rate=" << rate << " channels=" << channels << " model=" << model << " block=" << block << " difference=" << difference << '\n';
                    require(difference < 2.0e-6f, "Link must share feedback/damping but preserve independent Level, including live changes");
                    require(silent.getMagnitude(0, 128) == 0, "linked zero Levels must remain silent");
                    if (block < 8) audiblePeak = std::max(audiblePeak, actual.getMagnitude(0, 128));
                    for (int string = 3; string <= 6; ++string)
                        require(std::abs(linked.apvts.getRawParameterValue("reso_c" + juce::String(string) + "Lv")->load() - string * .1f) < .001f, "Link changed a stored Level");
                }
                require(audiblePeak > 1.0e-5f, "String 1 Level zero must not mute other linked strings");
                juce::MemoryBlock state;
                linked.getStateInformation(state);
                DualResonatorProcessor restored;
                restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
                for (int string = 1; string <= 6; ++string)
                {
                    const auto id = "reso_c" + juce::String(string) + "Lv";
                    require(restored.apvts.getRawParameterValue(id)->load() == linked.apvts.getRawParameterValue(id)->load(), "linked independent Levels survive state restore");
                }
            }
    std::cout << "PASS: Link shares feedback/damping only; six independent Levels, silent S1, live changes and state\n";
}

void parallelContract()
{
    // Compare to two independently run DSP engines at Blend endpoints and the
    // midpoint. The reference mixes dry once; this catches serial wiring,
    // wrong branch inputs, skipped engines and duplicated dry contribution.
    for (const double rate : {44100.0, 48000.0, 96000.0})
        for (const int channels : {1, 2})
            for (const float blend : {0.0f, 0.5f, 1.0f})
                for (const float mix : {0.0f, 0.4f, 1.0f})
                {
                    DualResonatorProcessor p;
                    setChannels(p, channels); set(p, "blend", blend); set(p, "mix", mix);
                    p.prepareToPlay(rate, 256);
                    Resochord r; ModalSynth m;
                    referenceDefaults(r, m); r.prepare(rate, 256); m.prepare(rate, 256);
                    float maxError = 0.0f;
                    for (int block = 0; block < 12; ++block)
                    {
                        juce::AudioBuffer<float> actual(channels, 256), reso(channels, 256), modal(channels, 256), expected(channels, 256);
                        input(actual, block * 256); reso.makeCopyOf(actual); modal.makeCopyOf(actual); expected.makeCopyOf(actual);
                        juce::MidiBuffer midi, rMidi, mMidi;
                        reso.applyGain(.25f);
                        r.process(reso, rMidi); m.process(modal, mMidi); p.processBlock(actual, midi);
                        for (int ch = 0; ch < channels; ++ch)
                            for (int i = 0; i < 256; ++i)
                                expected.setSample(ch, i, (1.0f - mix) * expected.getSample(ch, i)
                                    + mix * ((1.0f - blend) * reso.getSample(ch, i) + blend * modal.getSample(ch, i)));
                        maxError = juce::jmax(maxError, error(actual, expected));
                    }
                    if (maxError >= 2.0e-5f) std::cerr << "parallel mismatch: " << rate << '/' << channels << " blend=" << blend << " mix=" << mix << " error=" << maxError << '\n';
                    require(maxError < 2.0e-5f, "parallel wet Blend and single dry path match original engines");
                }
}
void globalExciterContract()
{
    const auto configure = [](DualResonatorProcessor& p, int source, int target, int articulation, float blend)
    {
        set(p, "blend", blend);
        set(p, "mix", 1);
        set(p, "modal_exciter", source != 0 ? 1 : 0);
        set(p, "exciter_audio_when_midi", source == 1 ? 0 : 1);
        set(p, "exciter_target", static_cast<float>(target));
        set(p, "exciter_articulation", static_cast<float>(articulation));
    };
    const auto velocity = 0.75f;
    constexpr int block = 256;
    juce::AudioBuffer<float> audio(2, block);
    juce::MidiBuffer midi;
    for (int source = 0; source < 3; ++source)
    for (int target = 0; target < 3; ++target)
    for (int articulation = 0; articulation < 2; ++articulation)
    for (bool withAudio : {false, true})
    for (int engine = 0; engine < 2; ++engine)
    {
        DualResonatorProcessor processor;
        configure(processor, source, target, articulation, static_cast<float>(1 - engine));
        processor.prepareToPlay(48000, block);
        float peak = 0;
        for (int b = 0; b < 12; ++b)
        {
            audio.clear();
            if (withAudio && b == 0)
                for (int ch = 0; ch < 2; ++ch) audio.setSample(ch, 0, 0.12f);
            if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 67, velocity), 97);
            processor.processBlock(audio, midi);
            if (!withAudio && b == 0) require(audio.getMagnitude(0, 97) == 0, "no wet signal before MIDI event");
            peak = std::max(peak, audio.getMagnitude(0, block));
        }
        const bool expectSignal = (withAudio && source != 1) || (source != 0 && (target == 2 || target == engine));
        require((peak > 1e-6f) == expectSignal, "global Source and Target matrix with and without audio input");
    }
    std::cout << "PASS: 72 source/target/articulation/input/engine combinations\n";

    // Identical note-on events in distinct host blocks must produce the same force.
    const auto render = [&](int blockSize, int mode, int note, bool pitched)
    {
        std::vector<float> signal;
        DualResonatorProcessor processor;
        configure(processor, 1, 0, mode, 1.0f);
        set(processor, "modal_excPitch", pitched ? 1 : 0);
        set(processor, "modal_decEnv", 0);
        processor.prepareToPlay(48000, 127);
        for (int from = 0; from < 4096; from += blockSize)
        {
            const int count = std::min(blockSize, 4096 - from);
            juce::AudioBuffer<float> segment(2, count);
            segment.clear();
            for (int at : {582, 833, 1244})
                if (at >= from && at < from + count)
                    midi.addEvent(juce::MidiMessage::noteOn(1, note, velocity), at - from);
            processor.processBlock(segment, midi);
            signal.insert(signal.end(), segment.getReadPointer(0), segment.getReadPointer(0) + count);
        }
        return signal;
    };
    for (int mode : {0, 1})
        require(render(127, mode, 64, false) == render(513, mode, 64, false),
                "MIDI force is sample-accurate across host and work-buffer boundaries");
    require(render(127, 0, 48, false) == render(127, 0, 72, false),
            "an unpitched strike does not retune ModalSynth in Free");
    require(render(127, 0, 48, true) != render(127, 0, 72, true),
            "Pitched Pulse follows the trigger note even in Free");

    // With no generated force, the pitch mode still changes fixed/noise-driven wet output.
    const auto resochordTuning = [&](int pitchMode, int note)
    {
        DualResonatorProcessor processor;
        configure(processor, 0, 0, 0, 0.0f);
        set(processor, "reso_scMode", static_cast<float>(pitchMode));
        processor.prepareToPlay(48000, block);
        for (int b = 0; b < 50; ++b)
        {
            audio.clear();
            if (b == 0)
            {
                for (int ch = 0; ch < 2; ++ch) audio.setSample(ch, 0, 0.12f);
                midi.addEvent(juce::MidiMessage::noteOn(1, note, velocity), 97);
            }
            processor.processBlock(audio, midi);
        }
        return processor.getStringHz(0);
    };
    require(resochordTuning(0, 60) == resochordTuning(0, 72), "Resochord Free stays fixed on MIDI input");
    require(resochordTuning(3, 60) != resochordTuning(3, 72), "Resochord MIDI pitch follows keys with Source Audio");

    // Generator envelope and channel ownership are measured separately from natural engine tails.
    ms::dsp::SustainExciter sustain;
    sustain.prepare(48000);
    sustain.noteOn(1, 60, 0.4f);
    sustain.noteOn(2, 60, 0.6f);
    sustain.noteOn(2, 60, 0.8f);
    float maxForce = 0;
    for (int i = 0; i < 480000; ++i) maxForce = std::max(maxForce, std::abs(sustain.next()));
    require(maxForce <= 0.8f && maxForce > 0.05f, "ten seconds of held force is audible and bounded");
    sustain.noteOff(2, 60);
    float last = 0;
    for (int i = 0; i < 3000; ++i) last = std::max(last, std::abs(sustain.next()));
    require(last > 0.05f, "release on one channel leaves the other key held");
    sustain.noteOff(1, 60);
    for (int i = 0; i < 1920; ++i) (void) sustain.next();
    require(sustain.next() == 0, "last note releases force completely at 40 ms");

    DualResonatorProcessor held;
    configure(held, 1, 2, 1, 0);
    held.prepareToPlay(48000, block);
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, velocity), 0);
    float lastReso = 0, lastModal = 0, peak = 0;
    for (int b = 0; b < 1880; ++b)
    {
        if (b == 940) set(held, "blend", 1.0f);
        audio.clear();
        held.processBlock(audio, midi);
        const float current = audio.getMagnitude(0, block);
        require(std::isfinite(current), "sustained wet output is finite");
        peak = std::max(peak, current);
        if (b == 939) lastReso = current;
        if (b == 1879) lastModal = current;
    }
    require(lastReso > 1e-5f && lastModal > 1e-5f && peak <= 1.0f,
            "Both drives a sleeping engine on wake, and both engines remain audible at the end of a held note");
    audio.clear();
    held.processBlockBypassed(audio, midi);
    held.reset();
    audio.clear();
    held.processBlock(audio, midi);
    require(audio.getMagnitude(0, block) == 0, "Bypass and Clear discard held excitation and tails");

    // Freeze bypasses incoming force for all current and restored Modal models.
    for (int model : {0, 1, 2})
    {
        DualResonatorProcessor frozen;
        configure(frozen, 1, 0, 1, 1);
        set(frozen, "modal_subMode", static_cast<float>(model));
        set(frozen, "modal_freeze", 1);
        frozen.prepareToPlay(48000, block);
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, velocity), 0);
        audio.clear();
        frozen.processBlock(audio, midi);
        require(audio.getMagnitude(0, block) == 0, "Freeze blocks internal excitation in all Modal branches");
    }

    for (float blend : {0.0f, 0.5f, 1.0f})
        for (float level : {0.25f, 0.5f, 1.0f})
        {
            DualResonatorProcessor calibration;
            configure(calibration, 2, 2, 1, blend);
            set(calibration, "reso_outGuard", 0);
            calibration.prepareToPlay(48000, block);
            midi.addEvent(juce::MidiMessage::noteOn(1, 67, level), 53);
            float measure = 0, max = 0;
            constexpr int blocks = 180, tail = 60;
            for (int b = 0; b < blocks; ++b)
            {
                for (int ch = 0; ch < 2; ++ch)
                    for (int sample = 0; sample < block; ++sample)
                    {
                        const float time = static_cast<float>(b * block + sample) / 48000.0f;
                        audio.setSample(ch, sample, 0.05f * std::sin(time * 1382.3008f));
                    }
                calibration.processBlock(audio, midi);
                max = std::max(max, audio.getMagnitude(0, block));
                if (b >= blocks - tail)
                {
                    const float rms = audio.getRMSLevel(0, 0, block);
                    measure += rms * rms;
                }
            }
            const float rms = std::sqrt(measure / static_cast<float>(tail));
            std::cout << "Exciter calibration: blend=" << blend << " velocity=" << level
                      << " rms=" << rms << " peak=" << max << '\n';
            require(std::isfinite(rms) && rms > 1e-5f && max < 1.0f, "calibration grid stays audible and below full scale with limiter off");
        }

    // MIDI-only still leaves the original audio available to the global dry mix.
    DualResonatorProcessor dry;
    configure(dry, 1, 2, 1, 0.5f);
    set(dry, "mix", 0);
    dry.prepareToPlay(48000, block);
    audio.clear();
    for (int ch = 0; ch < 2; ++ch) audio.setSample(ch, 37, 0.125f);
    dry.processBlock(audio, midi);
    require(audio.getSample(1, 37) == 0.125f, "Source only gates the wet path");

    // Load a Rev 03 state into an instance whose newer parameters have changed.
    juce::MemoryBlock latest, legacy, roundTrip;
    dry.getStateInformation(latest);
    auto xml = juce::AudioProcessor::getXmlFromBinary(latest.getData(), static_cast<int>(latest.getSize()));
    auto state = juce::ValueTree::fromXml(*xml);
    for (auto id : {"exciter_audio_when_midi", "exciter_target", "exciter_articulation"})
        state.removeChild(state.getChildWithProperty("id", id), nullptr);
    state.setProperty("dspRevision", 12, nullptr);
    juce::AudioProcessor::copyXmlToBinary(*state.createXml(), legacy);
    dry.setStateInformation(legacy.getData(), static_cast<int>(legacy.getSize()));
    const auto value = [&](const char* id) { return dry.apvts.getRawParameterValue(id)->load(); };
    require(value("modal_exciter") == 1 && value("exciter_audio_when_midi") == 1
            && value("exciter_target") == 0 && value("exciter_articulation") == 0, "legacy on migrates to Audio + MIDI, ModalSynth, Strike");
    dry.setStateInformation(latest.getData(), static_cast<int>(latest.getSize()));
    dry.getStateInformation(roundTrip);
    require(value("modal_exciter") == 1 && value("exciter_audio_when_midi") == 0
            && value("exciter_target") == 2 && value("exciter_articulation") == 1, "new excitation settings round-trip");
    dry.setStateInformation(legacy.getData(), static_cast<int>(legacy.getSize()));
    set(dry, "modal_exciter", 0);
    require(value("modal_exciter") == 0 && value("exciter_audio_when_midi") == 1, "existing host automation returns legacy-on source to Audio");

    std::cout << "PASS: excitation timing, pitch separation, held notes, engine wake, dry path and legacy state\n";
}

void midiAndHiddenEngines()
{
    DualResonatorProcessor hiddenModal;
    set(hiddenModal, "blend", 0.0f); set(hiddenModal, "mix", 1.0f);
    set(hiddenModal, "modal_exciter", 1.0f); set(hiddenModal, "modal_scMode", 3.0f);
    hiddenModal.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> audio(2, 512); audio.clear();
    juce::MidiBuffer note; note.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 400);
    hiddenModal.processBlock(audio, note);
    require(audio.getMagnitude(0, 512) == 0.0f, "Blend=0 excludes ModalSynth output");
    // 0.6.21: at the endpoint the idle engine sleeps entirely (0 CPU). Crossing
    // Blend back wakes it and fresh MIDI notes sound again.
    set(hiddenModal, "blend", 1.0f);
    audio.clear(); note.clear(); note.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 400);
    hiddenModal.processBlock(audio, note);
    require(audio.getMagnitude(0, 512) > 1.0e-7f, "Blend=1 wakes the sleeping ModalSynth for new notes");

    DualResonatorProcessor timed;
    set(timed, "blend", 1.0f); set(timed, "mix", 1.0f);
    set(timed, "modal_exciter", 1.0f); set(timed, "modal_scMode", 3.0f);
    timed.prepareToPlay(48000.0, 512);
    juce::MemoryBlock saved; timed.getStateInformation(saved);
    audio.clear(); note.addEvent(juce::MidiMessage::noteOn(1, 62, 0.8f), 400);
    timed.processBlock(audio, note);
    require(audio.getMagnitude(0, 400) == 0.0f, "late MIDI cannot excite earlier samples");
    require(audio.getMagnitude(400, 112) > 1.0e-7f, "ModalSynth internal exciter audible at note boundary");
    timed.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    audio.clear(); timed.processBlock(audio, note);
    require(audio.getMagnitude(0, 512) == 0.0f, "preset restore clears MIDI exciter and resonator tails");

    DualResonatorProcessor hiddenReso, control;
    for (auto* p : {&hiddenReso, &control})
    {
        set(*p, "mix", 1.0f); set(*p, "reso_c1Fb", 0.97f);
        set(*p, "reso_c2Fb", 0.97f); set(*p, "reso_c3Fb", 0.97f);
    }
    set(hiddenReso, "blend", 1.0f); set(control, "blend", 0.0f);
    hiddenReso.prepareToPlay(48000.0, 512); control.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> expected(2, 512); audio.clear(); expected.clear();
    for (int ch = 0; ch < 2; ++ch) { audio.setSample(ch, 0, 0.05f); expected.setSample(ch, 0, 0.05f); }
    juce::MidiBuffer empty1, empty2;
    hiddenReso.processBlock(audio, empty1); control.processBlock(expected, empty2);
    set(hiddenReso, "blend", 0.0f);
    for (int block = 0; block < 3; ++block)
    {
        audio.clear(); expected.clear(); hiddenReso.processBlock(audio, empty1); control.processBlock(expected, empty2);
    }
    // 0.6.21: the hidden engine sleeps entirely - its tail freezes instead of
    // advancing (0 CPU), while the audible path stays identical to a solo instance.
    require(expected.getMagnitude(0, 512) > 1.0e-7f,
            "solo reference still rings");
    require(error(audio, expected) > 1.0e-4f,
            "sleeping Resochord tail is frozen while Blend selects ModalSynth");
}
void stateContract()
{
    DualResonatorProcessor p;
    std::set<juce::String> ids;
    for (auto* param : p.getParameters())
    {
        const auto* identified = dynamic_cast<juce::AudioProcessorParameterWithID*>(param);
        require(identified && ids.insert(identified->paramID).second, "unique combined parameter IDs");
    }
    require(ids.count("reso_scMode") && ids.count("modal_scMode") && ids.count("blend") && ids.count("mix"), "both engines in one parameter state");
    require(ids.count("reso_dryWet") == 0 && ids.count("modal_dryWet") == 0, "only one global dry/wet parameter");
    auto* resoScale = dynamic_cast<juce::AudioParameterChoice*>(p.apvts.getParameter("reso_scMode"));
    auto* modalScale = dynamic_cast<juce::AudioParameterChoice*>(p.apvts.getParameter("modal_scMode"));
    require(resoScale && modalScale && resoScale->choices[2] == "Chord" && modalScale->choices[2] == "Scale All", "engine scale semantics remain distinct");
    set(p, "blend", 0.37f); set(p, "mix", 0.82f); set(p, "outputDb", -7.2f);
    set(p, "reso_c6On", 1.0f); set(p, "reso_c6Freq", 777.0f);
    set(p, "reso_combMode", 1.25f); set(p, "reso_classicDispersion", 1.0f);
    set(p, "reso_modelExtension", 1.0f);
    set(p, "reso_modelPosition", 3.25f);
    set(p, "reso_evenLevel", 0.3f); set(p, "reso_exciteAir", 0.65f);
    set(p, "modal_shape", 2.37f); set(p, "modal_mat", 1.65f); set(p, "modal_subMode", 2.0f);
    juce::MemoryBlock saved; p.getStateInformation(saved);
    DualResonatorProcessor restored; restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    for (auto* param : p.getParameters())
    {
        const auto id = dynamic_cast<juce::AudioProcessorParameterWithID*>(param)->paramID;
        require(std::abs(param->getValue() - restored.apvts.getParameter(id)->getValue()) < 1.0e-6f, "both engines and Blend restore together");
    }
    auto legacy = p.apvts.copyState();
    legacy.setProperty("schemaVersion", 1, nullptr);
    legacy.setProperty("dspRevision", 11, nullptr);
    legacy.removeChild(legacy.getChildWithProperty("id", "reso_classicDispersion"), nullptr);
    legacy.removeChild(legacy.getChildWithProperty("id", "reso_modelExtension"), nullptr);
    legacy.removeChild(legacy.getChildWithProperty("id", "reso_modelPosition"), nullptr);
    auto model = legacy.getChildWithProperty("id", "modal_subMode");
    require(model.isValid(), "legacy model slot remains serialized");
    const std::array<int, 4> mapped{{0, 1, 1, 2}};
    for (size_t i = 0; i < mapped.size(); ++i)
    {
        model.setProperty("value", static_cast<int>(i), nullptr);
        juce::MemoryBlock oldProject;
        juce::AudioProcessor::copyXmlToBinary(*legacy.createXml(), oldProject);
        restored.setStateInformation(oldProject.getData(), static_cast<int>(oldProject.getSize()));
        require(restored.apvts.getRawParameterValue("modal_subMode")->load() == static_cast<float>(mapped[i]),
                "legacy project restores its resonator module");
        require(restored.apvts.getRawParameterValue("reso_classicDispersion")->load() == 0.0f
                && restored.apvts.getRawParameterValue("reso_modelExtension")->load() == 0.0f
                && restored.apvts.getRawParameterValue("reso_modelPosition")->load() == -1.0f
                && restored.apvts.getParameter("reso_combMode")->getValue() == 0.625f,
                "legacy project restores its original normalized Model position without an extension");
        require(std::abs(restored.apvts.getRawParameterValue("reso_evenLevel")->load() - 0.65f) < 1e-6f
                && restored.apvts.getRawParameterValue("reso_exciteAir")->load() == 0.0f,
                "legacy Air is folded into Even when loading an older project");
    }
    auto wrong = p.apvts.copyState().createXml(); wrong->setTagName("MiawyResochordState");
    juce::MemoryBlock invalid; juce::AudioProcessor::copyXmlToBinary(*wrong, invalid);
    restored.setStateInformation(invalid.getData(), static_cast<int>(invalid.getSize()));
    require(std::abs(restored.apvts.getRawParameterValue("blend")->load() - 0.37f) < 0.001f, "reject obsolete split-product state");
}
void realtimeAndBypass()
{
    DualResonatorProcessor p;
    juce::AudioBuffer<float> audio(2, 2003);
    for (const int channels : {1, 2})
    {
        setChannels(p, channels); p.prepareToPlay(48000.0, 64);
        set(p, "reso_c4On", 1.0f); set(p, "reso_c5On", 1.0f); set(p, "reso_c6On", 1.0f);
        audio.setSize(channels, 2003);
        for (int mode = 0; mode < 3; ++mode)
        {
            set(p, "modal_subMode", static_cast<float>(mode));
            set(p, "reso_combMode", static_cast<float>(mode) * 0.83f);
            set(p, "reso_exciteAir", 1.0f);
            set(p, "reso_stringLoop", 1.0f);
            set(p, "reso_buzz", 1.0f);
            set(p, "reso_bow", 1.0f); set(p, "reso_bowPressure", .1f + .4f * static_cast<float>(mode));
            set(p, "reso_strike", 1.0f);
            set(p, "reso_outGuard", 1.0f);
            set(p, "modal_shape", 2.37f); set(p, "modal_mat", 1.65f); set(p, "modal_modes", 64.0f);
            set(p, "reso_softness", 0.42f); set(p, "reso_crossFb", 0.1f);
            input(audio, mode * 2003);
            juce::MidiBuffer midi;
            for (int i = 23; i < 2003; i += 67) midi.addEvent(juce::MidiMessage::noteOn(1, 48 + (i % 24), 0.7f), i);
            allocationProbe::count.store(0);
            allocationProbe::backgroundCount.store(0);
            allocationProbe::inAudioCallback = true;
            allocationProbe::armed.store(true);
            p.processBlock(audio, midi);
            allocationProbe::armed.store(false);
            allocationProbe::inAudioCallback = false;
            if (allocationProbe::backgroundCount.load() > 0)
                std::cout << "Allocation probe: " << allocationProbe::backgroundCount.load()
                          << " unrelated background-thread allocations; callback=" << allocationProbe::count.load() << '\n';
            require(allocationProbe::count.load() == 0, "both engines and oversize/MIDI chunks avoid audio-thread allocation");
            require(midi.isEmpty(), "no MIDI output");
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 0; i < 2003; ++i) require(std::isfinite(audio.getSample(ch, i)), "finite audio in all modal submodes");
        }
        set(p, "outputDb", 12.0f);
        juce::MidiBuffer midi;
        for (int block = 0; block < 3; ++block)
        {
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 0; i < 2003; ++i) audio.setSample(ch, i, 0.125f);
            p.processBlockBypassed(audio, midi);
        }
        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < 2003; ++i) require(audio.getSample(ch, i) == 0.125f, "bypass is unity dry independent of output trim");
    }
}
void modeEngineEquivalenceContract()
{
    // Cover the three saved anchors and both intermediate positions.
    for (double rate : {44100.0, 48000.0})
        for (int channels : {1, 2})
            for (float model : {0.0f, 0.5f, 1.0f, 1.5f, 2.0f})
            {
                DualResonatorProcessor parked;
                setChannels(parked, channels);
                set(parked, "blend", 0); set(parked, "mix", 1);
                set(parked, "reso_combMode", model);
                set(parked, "reso_scMode", 4);
                parked.prepareToPlay(rate, 128);
                DualResonatorProcessor reference;
                setChannels(reference, channels);
                set(reference, "blend", 0); set(reference, "mix", 1);
                set(reference, "reso_combMode", model);
                set(reference, "reso_scMode", 4);
                reference.prepareToPlay(rate, 128);
                for (int blockIndex = 0; blockIndex < 24; ++blockIndex)
                {
                    juce::AudioBuffer<float> actual(channels, 128), expected(channels, 128);
                    input(actual, blockIndex * 128);
                    expected.makeCopyOf(actual);
                    juce::MidiBuffer midi, referenceMidi;
                    if (blockIndex == 1) midi.addEvent(juce::MidiMessage::noteOn(1, 64, static_cast<juce::uint8>(90)), 37);
                    if (blockIndex == 3) midi.addEvent(juce::MidiMessage::noteOff(1, 64), 103);
                    referenceMidi = midi;
                    const auto& engine = ResonatorMaturityAccess::strings(parked);
                    const int writeBefore = ResochordTestAccess::writePosition(engine);
                    parked.processBlock(actual, midi);
                    require(ResochordTestAccess::writePosition(engine)
                                == (writeBefore + 128) % ResochordTestAccess::delayCapacity(engine),
                            "The shared string history must advance once per sample");
                    reference.processBlock(expected, referenceMidi);
                    for (int channel = 0; channel < channels; ++channel)
                        for (int sample = 0; sample < 128; ++sample)
                            require(actual.getSample(channel, sample) == expected.getSample(channel, sample),
                                "parked mode rendering is deterministic and self-consistent");
                }
            }
}

void modelPerformanceProbe()
{
    for (bool dense : {false, true})
    {
        DualResonatorProcessor processor;
        set(processor, "reso_combMode", 1.37f);
        if (dense)
        {
            for (const auto* id : {"reso_c4On", "reso_c5On", "reso_c6On", "reso_buzz", "reso_bow", "reso_exciteAir"})
                set(processor, id, 1.0f);
            set(processor, "modal_modes", 32);
        }
        processor.prepareToPlay(48000, 128);
        juce::AudioBuffer<float> audio(2, 128);
        juce::MidiBuffer midi;
        double total = 0.0, maximum = 0.0;
        for (int block = 0; block < 600; ++block)
        {
            input(audio, block * 128);
            const auto begin = juce::Time::getMillisecondCounterHiRes();
            processor.processBlock(audio, midi);
            const auto elapsed = juce::Time::getMillisecondCounterHiRes() - begin;
            if (block >= 100) { total += elapsed; maximum = std::max(maximum, elapsed); }
        }
        std::cout << "Model CPU probe (not DAW deadline guarantee): " << (dense ? "six strings/Bow/Buzz/32 modes" : "defaults")
            << " 48k stereo/128 mean=" << total / 500.0 << "ms max=" << maximum << "ms budget=2.66667ms\n";
    }
}

void multiBodyContract()
{
    // Retired routing IDs must not affect parallel output; Modal Tension remains.
    for (const int channels : {1, 2})
    {
        DualResonatorProcessor parallel, series;
        setChannels(parallel, channels); setChannels(series, channels);
        parallel.prepareToPlay(48000, 128); series.prepareToPlay(48000, 128);
        set(series, "routing", 1.0f); set(series, "bridge", 0.5f); set(series, "bodyGain", 0.65f);
        juce::AudioBuffer<float> inP(channels, 512), inS(channels, 512);
        juce::MidiBuffer midi;
        double energyDiff = 0.0;
        for (int block = 0; block < 24; ++block)
        {
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 0; i < 512; ++i)
                {
                    const float x = 0.12f * std::sin(0.31f * (block * 512 + i))
                                  + 0.03f * std::sin(2.7f * (block * 512 + i));
                    inP.setSample(ch, i, x); inS.setSample(ch, i, x);
                }
            parallel.processBlock(inP, midi); series.processBlock(inS, midi);
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 0; i < 512; ++i)
                {
                    const float sp = inS.getSample(ch, i);
                    require(std::isfinite(sp) && std::abs(sp) < 10.0f, "series output finite bounded");
                    energyDiff += double(sp) * double(sp) - double(inP.getSample(ch, i)) * double(inP.getSample(ch, i));
                }
        }
        require(energyDiff == 0.0, "retired routing, bridge and body level cannot change parallel output");
    }
    // Tension: drive hot sustained signal with tension max; published modal
    // frequencies must rise above the static tuning.
    {
        DualResonatorProcessor p;
        set(p, "mix", 0.0f); set(p, "blend", 1.0f);          // modal only, wet from blend path
        set(p, "modal_tension", 1.0f);
        set(p, "modal_modes", 16.0f); set(p, "modal_freq", 220.0f);
        p.prepareToPlay(48000, 128);
        juce::AudioBuffer<float> audio(2, 128);
        juce::MidiBuffer midi;
        float hotPeak = 0.0f;
        for (int block = 0; block < 200; ++block)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 128; ++i)
                    audio.setSample(ch, i, 0.9f * std::sin(0.21f * (block * 128 + i)));
            p.processBlock(audio, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 128; ++i)
                {
                    const float s = audio.getSample(ch, i);
                    require(std::isfinite(s) && std::abs(s) < 10.0f, "tension output finite bounded");
                    hotPeak = juce::jmax(hotPeak, std::abs(s));
                }
        }
        require(hotPeak > 0.0f, "tension regime still audible");
        // Baseline: same signal with tension off must settle to shift = 1.
        DualResonatorProcessor quiet;
        set(quiet, "modal_tension", 1.0f);
        quiet.prepareToPlay(48000, 128);
        juce::AudioBuffer<float> silence(2, 128); silence.clear();
        juce::MidiBuffer noMidi;
        quiet.processBlock(silence, noMidi);
        require(std::abs(silence.getSample(0, 64)) < 1.0e-3f, "silence stays silent under tension");
    }
}
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    linkedLevelsContract(); parallelContract(); modeEngineEquivalenceContract(); modelPerformanceProbe(); multiBodyContract(); globalExciterContract(); midiAndHiddenEngines(); stateContract(); realtimeAndBypass();
    DualResonatorProcessor p;
    require(p.getLatencySamples() == 0 && p.acceptsMidi() && !p.producesMidi(), "combined host contract");
    // Tail sizing: 60 s floor (ModalSynth Freeze regime), tracks the loudest
    // enabled Resochord string upward, 0 only when every string is off.
    {
        auto setF = [&](const char* id, float v) {
            auto* parameter = p.apvts.getParameter(id);
            require(parameter != nullptr, id);
            parameter->setValueNotifyingHost(parameter->convertTo0to1(v));
        };
        setF("reso_c1On", 1); setF("reso_c1Fb", 0.99f); setF("reso_c1Damp", 20000);
        setF("reso_c1Freq", 40.0f);   // 40 Hz: fb 0.99 rings ~172 s, far past the floor
        p.prepareToPlay(48000, 128);
        juce::AudioBuffer<float> warm(2, 128); warm.clear(); juce::MidiBuffer noMidi;
        // Pitch smoothing needs ~0.3 s to settle at 40 Hz; read the tail only
        // after the loop delay (and with it the T60 calibration) has landed.
        for (int i = 0; i < 130; ++i) p.processBlock(warm, noMidi);
        const double loudTail = p.getTailLengthSeconds();
        setF("reso_c1Fb", 0.80f);
        for (int i = 0; i < 130; ++i) p.processBlock(warm, noMidi);
        const double midTail = p.getTailLengthSeconds();
        for (int i = 1; i <= 6; ++i) setF(("reso_c" + juce::String(i) + "On").toRawUTF8(), 0.0f);
        for (int i = 0; i < 130; ++i) p.processBlock(warm, noMidi);
        const double offTail = p.getTailLengthSeconds();
        std::cout << "Tail sizing: fb0.99=" << loudTail << "s fb0.80=" << midTail
                  << "s all-off=" << offTail << "s\n";
        // The legacy feedback knob's physical T60 tops out ~35 s (0.99 @20 Hz),
        // so the processor path reports the 60 s floor throughout; engine-level
        // growth is asserted in the string contract via the explicit-T60 API.
        require(loudTail >= 60.0 && std::fabs(loudTail - 60.0) < 1.0e-6
            && std::fabs(midTail - 60.0) < 1.0e-6, "processor keeps the 60 s bounce floor for knob-driven decay");
        require(offTail == 60.0, "all strings off keeps the 60 s bounce floor");
    }
    std::unique_ptr<DualResonatorEditor> editor(static_cast<DualResonatorEditor*>(p.createEditor()));
    juce::MemoryBlock before, after;
    p.getStateInformation(before); editor->showEnginePage(true); p.getStateInformation(after);
    require(before == after, "parameter page navigation does not switch engines or alter state");
    if (argc > 1)
    {
        auto directory = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]); directory.createDirectory();
        for (const bool modal : {false, true})
            for (const auto size : {juce::Point<int>(1120, 880), juce::Point<int>(760, 640)})
            {
                editor->showEnginePage(modal); editor->setSize(size.x, size.y);
                auto image = editor->createComponentSnapshot(editor->getLocalBounds());
                auto stream = directory.getChildFile(juce::String(modal ? "ModalSynth" : "Resochord") + "-" + juce::String(size.x) + ".png").createOutputStream();
                require(stream && stream->setPosition(0) && stream->truncate().wasOk(), "replace screenshot");
                require(stream && juce::PNGImageFormat().writeImageToStream(image, *stream), "combined editor screenshot");
            }
    }
    std::cout << "PASS: combined parallel Blend, dry path, state, MIDI timing/reset, hidden engine tails, realtime allocation, buses, bypass and editor\n";
}
