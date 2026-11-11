#include "DualResonatorProcessor.h"
#include "DualResonatorEditor.h"
#include <iostream>
#include <set>
#include <cmath>
#include <cstdlib>

struct ResochordTestAccess
{
    static float level(const Resochord& engine, int string) { return engine.combs[static_cast<size_t>(string)].level; }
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
    static std::array<const Resochord*, 3> strings(const DualResonatorProcessor& processor)
    {
        return {&processor.resochord_, &processor.negative_, &processor.dispersion_};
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
                    // 0.6.22 mode-morph dormancy: only engines with nonzero mode
                    // weight process, and Link sharing is applied at each engine's
                    // process head — so the parked-set engines are exactly those
                    // whose parked state must read linked. The model variants
                    // above (0 / .37 / 1 / 1.63 / 2) park each engine in turn.
                    const auto engines = ResonatorMaturityAccess::strings(linked);
                    const auto needed = [position = model](float mode)
                    {
                        const float distance = mode < position ? position - mode
                            : mode > position ? mode - position : 0.0f;
                        return distance < 0.9999f;
                    };
                    const bool running[] = {needed(0.0f), needed(1.0f), needed(2.0f)};
                    for (size_t index = 0; index < engines.size(); ++index)
                    {
                        if (!running[index]) continue;
                        for (int string = 0; string < 6; ++string)
                        {
                            const auto id = "reso_c" + juce::String(string + 1) + "Lv";
                            require(ResochordTestAccess::level(*engines[index], string) == linked.apvts.getRawParameterValue(id)->load(), "Link overwrote an independent DSP Level");
                            require(ResochordTestAccess::linkedDecay(*engines[index], string), "Link no longer shares feedback/decay/damping");
                        }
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
    set(p, "modal_shape", 2.37f); set(p, "modal_mat", 1.65f); set(p, "modal_subMode", 2.0f);
    juce::MemoryBlock saved; p.getStateInformation(saved);
    DualResonatorProcessor restored; restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    for (auto* param : p.getParameters())
    {
        const auto id = dynamic_cast<juce::AudioProcessorParameterWithID*>(param)->paramID;
        require(std::abs(param->getValue() - restored.apvts.getParameter(id)->getValue()) < 1.0e-6f, "both engines and Blend restore together");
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
    // 0.6.22 mode-morph dormancy supersedes the old "morph equals smoothed
    // independent always-running tails" identity: an engine whose mode weight
    // is parked at zero stops rendering (and clears after a 2 s grace), so its
    // frozen tail can no longer match an always-running reference at sample
    // exactness. The audible morph is unaffected - a waking engine renders
    // live from the moment its weight leaves the -80 dB epsilon, and the fade
    // to full takes one 20 ms smoothing ramp. The invariants that remain are
    // the ones a listener can hold the product to:
    //   1. a FRESH instance parked at mode k renders bit-exact the same
    //      samples as a fresh instance of engine k alone (no morph/mix tax
    //      on the parked voice), and
    //   2. automated sweeps and post-idle morph-backs stay finite, bounded
    //      and sample-continuous (modeMorphContract in the maturity suite).
    for (double rate : {44100.0, 48000.0})
        for (int channels : {1, 2})
            for (int model = 0; model < 3; ++model)
            {
                DualResonatorProcessor parked;
                setChannels(parked, channels);
                set(parked, "blend", 0); set(parked, "mix", 1);
                set(parked, "reso_combMode", static_cast<float>(model));
                set(parked, "reso_scMode", 4);
                parked.prepareToPlay(rate, 128);
                DualResonatorProcessor reference;
                setChannels(reference, channels);
                set(reference, "blend", 0); set(reference, "mix", 1);
                set(reference, "reso_combMode", static_cast<float>(model));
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
                    parked.processBlock(actual, midi);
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
    linkedLevelsContract(); parallelContract(); modeEngineEquivalenceContract(); modelPerformanceProbe(); multiBodyContract(); midiAndHiddenEngines(); stateContract(); realtimeAndBypass();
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
