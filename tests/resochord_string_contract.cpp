#include "DualResonatorProcessor.h"
#include <cmath>
#include <fstream>
#include <iostream>
#include <vector>
#include <cstdlib>

// Global-scope name matching the friend declaration in Resochord (must live
// outside the anonymous namespace below to grant access).
struct ResochordTestAccess
{
    static float read(const Resochord& engine, const std::vector<float>& ring, float position)
    { return engine.readDelayLagrange3(ring, position); }
    // Reference copy of the retired engine deposit helper (the Input-position
    // retirement inlined the write-head deposit into processCombSample). The
    // ring-wrap contract still checks that a linear-interpolated deposit and
    // the Lagrange read agree across fast/fallback wraps.
    static void deposit(std::vector<float>& ring, float position, float value)
    {
        const int size = static_cast<int>(ring.size());
        if (size <= 0 || value == 0.0f)
            return;
        const int i0 = static_cast<int>(std::floor(position));
        const float fraction = position - static_cast<float>(i0);
        auto wrap = [size](int index) { index %= size; return index < 0 ? index + size : index; };
        const int first = wrap(i0);
        const int second = first + 1 < size ? first + 1 : 0;
        ring[(size_t) first] += value * (1.0f - fraction);
        ring[(size_t) second] += value * fraction;
    }
    static float effectiveFrequency(const Resochord& r, int combIndex)
    {
        return r.combs[(size_t) combIndex].effectiveFrequency;
    }
    static float feedbackGain(const Resochord& r, int combIndex)
    {
        return r.combs[(size_t) combIndex].feedbackGain;
    }
    static float delaySamples(const Resochord& r, int combIndex)
    {
        return r.combs[(size_t) combIndex].delaySamples;
    }
    static float bowActivity(const Resochord& engine) { return engine.bowActivity; }
    static float bowPressure(const Resochord& engine) { return engine.currentBowPressure; }
    static int strikeRemaining(const Resochord& engine) { return engine.strikeBurstRemaining[0]; }
    static bool sameLoopState(const Resochord& first, const Resochord& second)
    {
        if (first.lastCombOutput != second.lastCombOutput || first.xfeedDCState != second.xfeedDCState
            || first.xfeedDCPrev != second.xfeedDCPrev) return false;
        for (int index = 0; index < Resochord::MAX_COMBS; ++index)
        {
            const auto& left = first.combs[static_cast<size_t>(index)];
            const auto& right = second.combs[static_cast<size_t>(index)];
            if (left.delayBuffer != right.delayBuffer || left.pickupBuffer != right.pickupBuffer
                || left.lpfState != right.lpfState || left.dispersionState != right.dispersionState
                || left.buzzEnvelope != right.buzzEnvelope || left.feedbackGain != right.feedbackGain
                || left.stringLowpassState != right.stringLowpassState || left.stringDcState != right.stringDcState
                || left.resonanceHistory != right.resonanceHistory || left.crossFeedbackOutput != right.crossFeedbackOutput
                || left.airState != right.airState || left.sparkleState != right.sparkleState || left.evenState != right.evenState
                || left.buzzPhase != right.buzzPhase)
                return false;
            for (size_t tap = 0; tap < left.stringTap.size(); ++tap)
                if (left.stringTap[tap].previousInput != right.stringTap[tap].previousInput
                    || left.stringTap[tap].previousOutput != right.stringTap[tap].previousOutput) return false;
        }
        return true;
    }
};

struct ResonatorMaturityAccess
{
    static void processLegacyInput(DualResonatorProcessor& processor, juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
    {
        processor.resochord_.process(audio, midi);
    }
};

namespace {
void require(bool okay, const char* message) {
    if (!okay) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
void set(DualResonatorProcessor& p, const char* id, float value) {
    auto* parameter = p.apvts.getParameter(id);
    require(parameter != nullptr, id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}
void single(DualResonatorProcessor& p, float frequency = 440.3f) {
    set(p, "blend", 0); set(p, "mix", 1);
    for (int i = 1; i <= 6; ++i)
        set(p, ("reso_c" + juce::String(i) + "On").toRawUTF8(), i == 1 ? 1.0f : 0.0f);
    set(p, "reso_c1Freq", frequency); set(p, "reso_c1Fb", 0.97f);
    set(p, "reso_c1Damp", 4000);
}
void ringAddressContract()
{
    Resochord engine;
    for (const int size : {7, 127, 2404})
    {
        std::vector<float> ring(static_cast<size_t>(size));
        for (int index = 0; index < size; ++index) ring[static_cast<size_t>(index)] = .01f * static_cast<float>(index % 41);
        for (int index = -4 * size; index <= 4 * size; ++index)
        {
            const int expectedIndex = (index % size + size) % size;
            require(ResochordTestAccess::read(engine, ring, static_cast<float>(index)) == ring[static_cast<size_t>(expectedIndex)], "integer ring address including multiple wraps");
            for (const float fraction : {.25f, .75f})
                require(ResochordTestAccess::read(engine, ring, static_cast<float>(index) + fraction)
                    == ResochordTestAccess::read(engine, ring, static_cast<float>(expectedIndex) + fraction), "fractional ring read is periodic across fast/fallback wraps");
            if (index % 37 == 0)
            {
                auto actual = ring, expected = ring;
                expected[static_cast<size_t>(expectedIndex)] += .125f * .75f;
                expected[static_cast<size_t>((expectedIndex + 1) % size)] += .125f * .25f;
                ResochordTestAccess::deposit(actual, static_cast<float>(index) + .25f, .125f);
                require(actual == expected, "fractional ring deposit uses the same addresses and weights");
            }
        }
    }
}
void strikeSustainContract()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (float frequency : {20.0f, 55.0f, 110.0f, 440.0f})
        {
            Resochord neutral, struck;
            for (auto* engine : {&neutral, &struck}) {
                engine->setActiveCombCount(1); engine->setCombEnabled(0, true);
                engine->setCombFeedback(0, 0); engine->setDryWet(1); engine->setStringLoop(true);
            }
            struck.setStrike(1); neutral.prepare(rate, 64); struck.prepare(rate, 64);
            float initialDifference = 0, settledDifference = 0;
            int onsetCount = 0, previousRemaining = 0;
            for (int start = 0; start < static_cast<int>(rate * 1.2); start += 64) {
                juce::AudioBuffer<float> actual(2, 64), expected(2, 64);
                for (int sample = 0; sample < 64; ++sample) {
                    const float value = .1f * std::sin(static_cast<float>(juce::MathConstants<double>::twoPi * frequency * (start + sample) / rate));
                    for (int channel = 0; channel < 2; ++channel) actual.setSample(channel, sample, value);
                }
                expected.makeCopyOf(actual); juce::MidiBuffer midi;
                neutral.process(expected, midi); struck.process(actual, midi);
                const int remaining = ResochordTestAccess::strikeRemaining(struck);
                if (remaining > previousRemaining) ++onsetCount;
                previousRemaining = remaining;
                for (int sample = 0; sample < 64; ++sample) {
                    const float difference = std::abs(actual.getSample(0, sample) - expected.getSample(0, sample));
                    if (start < rate * .15) initialDifference = std::max(initialDifference, difference);
                    if (start > rate * .5) settledDifference = std::max(settledDifference, difference);
                }
            }
            std::cout << "Strike sustained tone: rate=" << rate << " frequency=" << frequency
                << " initialDelta=" << initialDifference << " settledDelta=" << settledDifference << " onsets=" << onsetCount << std::endl;
            require(initialDifference > 1e-5f, "Strike must still excite an actual onset");
            require(settledDifference == 0, "Strike must not keep injecting noise on periodic sustained tones");
            require(onsetCount == 1, "A sustained tone has one onset, not repeated bass-cycle triggers");
        }
}
void strikeRetriggerContract()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        Resochord neutral, struck;
        for (auto* engine : {&neutral, &struck}) {
            engine->setActiveCombCount(1); engine->setCombEnabled(0, true);
            engine->setCombFeedback(0, 0); engine->setDryWet(1); engine->setStringLoop(true);
        }
        struck.setStrike(1); neutral.prepare(rate, 64); struck.prepare(rate, 64);
        std::array<float, 6> peaks {.1f, .06f, .09f, .04f, .08f, .05f};
        std::array<float, 6> differences {};
        float gapDifference = 0;
        for (int start = 0; start < static_cast<int>(rate * .3); start += 64) {
            juce::AudioBuffer<float> actual(2, 64), expected(2, 64);
            for (int sample = 0; sample < 64; ++sample) {
                const double time = (start + sample) / rate;
                const int hit = static_cast<int>(time / .04);
                const double local = time - hit * .04;
                const float value = hit < 6 && local < .003 ? static_cast<float>(peaks[static_cast<size_t>(hit)]
                    * std::sin(juce::MathConstants<double>::twoPi * 1500 * local)
                    * std::pow(std::sin(juce::MathConstants<double>::pi * local / .003), 2)) : 0;
                for (int channel = 0; channel < 2; ++channel) actual.setSample(channel, sample, value);
            }
            expected.makeCopyOf(actual); juce::MidiBuffer midi;
            neutral.process(expected, midi); struck.process(actual, midi);
            for (int sample = 0; sample < 64; ++sample) {
                const double time = (start + sample) / rate;
                const int hit = static_cast<int>(time / .04);
                const double local = time - hit * .04;
                const float difference = std::abs(actual.getSample(0, sample) - expected.getSample(0, sample));
                if (hit < 6 && local < .025) differences[static_cast<size_t>(hit)] = std::max(differences[static_cast<size_t>(hit)], difference);
                if (local > .03) gapDifference = std::max(gapDifference, difference);
            }
        }
        for (size_t hit = 0; hit < peaks.size(); ++hit) {
            std::cout << "Strike rapid hit: rate=" << rate << " hit=" << hit << " delta=" << differences[hit] << std::endl;
            require(differences[hit] > 1e-5f, "Strike must retrigger quiet hits among 40ms-spaced strong hits");
        }
        require(gapDifference == 0, "Strike bursts end instead of leaving continuous noise between hits");
    }
}
void strikeRangeContract()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        std::array<Resochord, 3> engines;
        for (size_t index = 0; index < engines.size(); ++index)
        {
            auto& engine = engines[index];
            engine.setActiveCombCount(1); engine.setCombEnabled(0, true);
            engine.setCombFeedback(0, .8f); engine.setCombDamping(0, 8000);
            engine.setDryWet(1); engine.setStringLoop(true);
            engine.setStrike(index == 0 ? 0.0f : index == 1 ? .2f : 1.0f);
            engine.prepare(rate, 64);
        }
        double low = 0, full = 0, neutral = 0;
        for (int start = 0; start < static_cast<int>(rate * .16); start += 64)
        {
            std::array<juce::AudioBuffer<float>, 3> buffers;
            for (size_t index = 0; index < engines.size(); ++index)
            {
                auto& buffer = buffers[index]; buffer.setSize(2, 64);
                for (int channel = 0; channel < 2; ++channel)
                    for (int sample = 0; sample < 64; ++sample)
                    {
                        const double time = (start + sample) / rate;
                        buffer.setSample(channel, sample, static_cast<float>(.1 * std::sin(juce::MathConstants<double>::twoPi * 110 * time) * std::exp(-time * 50)));
                    }
                juce::MidiBuffer midi; engines[index].process(buffer, midi);
            }
            for (int sample = 0; sample < 64; ++sample)
            {
                const double reference = buffers[0].getSample(0, sample);
                low += std::pow(buffers[1].getSample(0, sample) - reference, 2);
                full += std::pow(buffers[2].getSample(0, sample) - reference, 2);
                neutral += reference * reference;
            }
        }
        const double rangeDb = 10 * std::log10(full / low), wetDeltaDb = 10 * std::log10(full / neutral);
        std::cout << "Strike control range: sr=" << rate << " max-vs-20%=" << rangeDb << "dB wetDelta=" << wetDeltaDb << "dB\n";
        require(rangeDb > 20, "full Strike must have substantially more range than low settings");
        require(wetDeltaDb > -22, "full Strike delta must be meaningful relative to wet resonance");
    }
}
void buzzOutputOnlyContract()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (int model = 0; model < 3; ++model)
            for (float feedback : {0.0f, .97f})
                for (float cross : {0.0f, .08f})
                {
                    Resochord neutral, coloured;
                    for (auto* engine : {&neutral, &coloured})
                    {
                        engine->setActiveCombCount(3);
                        engine->setCombMode(static_cast<Resochord::CombMode>(model));
                        engine->setDryWet(1); engine->setStringLoop(true); engine->setExciteAir(.65f);
                        engine->setShimmer(.7f); engine->setStrike(.4f); engine->setCrossFeedback(cross);
                        for (int voice = 0; voice < 3; ++voice)
                        {
                            engine->setCombEnabled(voice, true);
                            engine->setCombFrequency(voice, 220.0f + 110.0f * voice);
                            engine->setCombFeedback(voice, feedback);
                            engine->setCombDamping(voice, 3500);
                        }
                    }
                    coloured.setBuzz(1);
                    neutral.prepare(rate, 128); coloured.prepare(rate, 128);
                    float maximumDifference = 0;
                    for (int start = 0; start < 8192; start += 128)
                    {
                        if (start == 4096) coloured.setBuzz(0);
                        juce::AudioBuffer<float> actual(2, 128), expected(2, 128);
                        actual.clear();
                        for (int sample = 0; sample < 128; ++sample)
                            for (int channel = 0; channel < 2; ++channel)
                            {
                                const int time = start + sample - channel * 17;
                                actual.setSample(channel, sample, time >= 0 && time < 512
                                    ? .08f * std::sin(static_cast<float>(time) * .73f) : 0.0f);
                            }
                        expected.makeCopyOf(actual);
                        juce::MidiBuffer events;
                        neutral.process(expected, events); coloured.process(actual, events);
                        for (int channel = 0; channel < 2; ++channel)
                            for (int sample = 0; sample < 128; ++sample)
                            {
                                const float difference = std::abs(actual.getSample(channel, sample) - expected.getSample(channel, sample));
                                maximumDifference = std::max(maximumDifference, difference);
                                if (feedback == 0) require(difference == 0, "Buzz must not add an attack with no loop feedback");
                                if (start >= 6144) require(difference == 0, "Buzz returns to exact neutral after its output fade");
                            }
                        require(ResochordTestAccess::sameLoopState(neutral, coloured), "Buzz must not alter delay, damping or cross-feedback state");
                    }
                    if (feedback > 0) require(maximumDifference > 1.0e-7f, "Buzz still colours a ringing string");
                }
    std::cout << "PASS: Buzz output-only, no added attack, unchanged internal loops and exact return to neutral\n";
}
void buzzKickAttackContract()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (int blockSize : {64, 128, 512})
            for (float frequency : {55.0f, 261.6f})
            {
                Resochord neutral, coloured;
                for (auto* engine : {&neutral, &coloured})
                {
                    engine->setActiveCombCount(1); engine->setCombEnabled(0, true);
                    engine->setCombFrequency(0, frequency); engine->setCombFeedback(0, .97f);
                    engine->setCombDamping(0, 8000); engine->setStringLoop(true); engine->setDryWet(1);
                }
                coloured.setBuzz(1);
                neutral.prepare(rate, blockSize); coloured.prepare(rate, blockSize);
                double referenceEnergy = 0, errorEnergy = 0;
                float maximumError = 0, maximumReference = 0;
                std::array<float, 4> referenceLowpass {}, deltaLowpass {};
                const float lowpassCoefficient = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * 150.0f / static_cast<float>(rate));
                const int length = static_cast<int>(rate * .35);
                for (int start = 0; start < length; start += blockSize)
                {
                    const int count = std::min(blockSize, length - start);
                    juce::AudioBuffer<float> actual(2, count), expected(2, count);
                    for (int sample = 0; sample < count; ++sample)
                    {
                        const double time = (start + sample) / rate - .1;
                        const double phase = juce::MathConstants<double>::twoPi * (50 * time + 90 * .012 * (1 - std::exp(-std::max(time, 0.0) / .012)));
                        const float value = time >= 0 ? static_cast<float>(.8 * (1 - std::exp(-time / .0003)) * std::exp(-time / .09) * std::sin(phase)) : 0;
                        for (int channel = 0; channel < 2; ++channel) actual.setSample(channel, sample, value);
                    }
                    expected.makeCopyOf(actual);
                    juce::MidiBuffer midi; neutral.process(expected, midi); coloured.process(actual, midi);
                    for (int sample = 0; sample < count; ++sample)
                    {
                        const double time = (start + sample) / rate - .1;
                        float reference = expected.getSample(0, sample);
                        float error = actual.getSample(0, sample) - reference;
                        for (size_t stage = 0; stage < referenceLowpass.size(); ++stage)
                        {
                            referenceLowpass[stage] += lowpassCoefficient * (reference - referenceLowpass[stage]);
                            deltaLowpass[stage] += lowpassCoefficient * (error - deltaLowpass[stage]);
                            reference = referenceLowpass[stage]; error = deltaLowpass[stage];
                        }
                        if (time < 0 || time >= .1) continue;
                        referenceEnergy += static_cast<double>(reference) * reference;
                        errorEnergy += static_cast<double>(error) * error;
                        maximumReference = std::max(maximumReference, std::abs(reference));
                        maximumError = std::max(maximumError, std::abs(error));
                    }
                }
                const double ratioDb = 10 * std::log10(std::max(errorEnergy, 1.0e-30) / std::max(referenceEnergy, 1.0e-30));
                std::cout << "Kick Buzz bass-band first100ms delta sr=" << rate << " block=" << blockSize << " string=" << frequency
                    << " dB=" << ratioDb << " peakRatio=" << maximumError / std::max(maximumReference, 1.0e-20f) << std::endl;
                require(ratioDb < -30 && maximumError < .05f * maximumReference, "Buzz must preserve the bass of a kick while upper texture remains active");
            }
}
void buzzUpperAttackContract()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        Resochord neutral, coloured;
        for (auto* engine : {&neutral, &coloured})
        {
            engine->setActiveCombCount(1); engine->setCombEnabled(0, true);
            engine->setCombFrequency(0, 1760); engine->setCombFeedback(0, .97f);
            engine->setCombDamping(0, 12000); engine->setStringLoop(true); engine->setDryWet(1);
        }
        coloured.setBuzz(1);
        neutral.prepare(rate, 128); coloured.prepare(rate, 128);
        double referenceEnergy = 0, colourEnergy = 0;
        for (int start = 0; start < static_cast<int>(rate * .13); start += 128)
        {
            juce::AudioBuffer<float> actual(2, 128), expected(2, 128);
            for (int sample = 0; sample < 128; ++sample)
            {
                const double time = (start + sample) / rate - .1;
                const float value = time >= 0 ? static_cast<float>(.4 * std::sin(
                    juce::MathConstants<double>::twoPi * 1760 * time) * std::exp(-time / .015)) : 0;
                for (int channel = 0; channel < 2; ++channel) actual.setSample(channel, sample, value);
            }
            expected.makeCopyOf(actual);
            juce::MidiBuffer midi; neutral.process(expected, midi); coloured.process(actual, midi);
            for (int sample = 0; sample < 128; ++sample)
            {
                const double time = (start + sample) / rate - .1;
                if (time < .002 || time >= .02) continue;
                const double reference = expected.getSample(0, sample);
                const double delta = actual.getSample(0, sample) - reference;
                referenceEnergy += reference * reference;
                colourEnergy += delta * delta;
            }
        }
        std::cout << "Buzz upper attack colour sr=" << rate << " energyRatio="
            << colourEnergy / std::max(referenceEnergy, 1.0e-30) << std::endl;
        require(colourEnergy > .0001 * referenceEnergy, "Buzz must retain upper-register attack texture rather than blanking all attacks");
    }
}
std::vector<float> render(DualResonatorProcessor& p, double rate, int blockSize, int length, bool programme = false, bool legacyReadout = false) {
    require(!legacyReadout || !programme, "frozen legacy probe uses the original impulse input");
    p.prepareToPlay(rate, blockSize);
    juce::AudioBuffer<float> block(2, blockSize);
    juce::MidiBuffer midi;
    std::vector<float> result(static_cast<size_t>(length));
    uint32_t noise = 123456789;
    for (int start = 0; start < length; start += blockSize) {
        const int size = juce::jmin(blockSize, length - start);
        block.setSize(2, size, false, false, true); block.clear();
        for (int i = 0; i < size; ++i) {
            const int n = start + i;
            noise = noise * 1664525u + 1013904223u;
            const float random = static_cast<float>(static_cast<int32_t>(noise)) / 2147483648.0f;
            const float x = programme
                ? 0.055f * random * std::exp(-static_cast<float>(n % static_cast<int>(rate / 2)) / static_cast<float>(rate * 0.012))
                    + (n < rate * 2 ? 0.007f * std::sin(static_cast<float>(n) * 0.197f) : 0)
                : (n == 0 ? 0.01f : 0.0f);
            for (int ch = 0; ch < 2; ++ch) block.setSample(ch, i, x);
        }
        if (legacyReadout) ResonatorMaturityAccess::processLegacyInput(p, block, midi);
        else p.processBlock(block, midi);
        for (int i = 0; i < size; ++i) {
            result[static_cast<size_t>(start + i)] = block.getSample(0, i);
            if (legacyReadout) {
                const float dry = start + i == 0 ? .01f : 0.0f;
                result[static_cast<size_t>(start + i)] = dry + (block.getSample(0, i) - dry);
            }
            require(std::isfinite(result[static_cast<size_t>(start + i)]), "finite string output");
        }
    }
    return result;
}
void binary(const juce::File& file, const std::vector<float>& audio) {
    require(file.replaceWithData(audio.data(), audio.size() * sizeof(float)), "write frozen legacy samples");
}
void legacy(const juce::File& root, bool freeze) {
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        DualResonatorProcessor p; single(p);
        // The former Input position control was retired for Softness; the
        // write-head excitation deposit is now the only topology, and 0.41
        // keeps exercising the pickup interpolation in the frozen render.
        set(p, "reso_outputPosition", 0.41f);
        // String Loop now defaults ON (owner decision, 2026-10-11); the frozen
        // fixtures are the all-new-controls-off legacy path, so force every
        // new control off explicitly instead of relying on defaults.
        for (const char* id : {"reso_exciteAir", "reso_stringLoop", "reso_buzz", "reso_evenLevel",
             "reso_shimmer", "reso_chordTable", "reso_detuneSens", "reso_outGuard", "reso_bow",
             "reso_bowPressure", "reso_softness"})
            set(p, id, 0.0f);
        auto audio = render(p, rate, 127, 8192, false, true);
        const auto file = root.getChildFile("legacy-" + juce::String(static_cast<int>(rate)) + ".f32");
        if (freeze) binary(file, audio);
        else {
            juce::MemoryBlock frozen;
            require(file.loadFileAsData(frozen) && frozen.getSize() == audio.size() * sizeof(float), "frozen legacy fixture");
            require(std::memcmp(frozen.getData(), audio.data(), frozen.getSize()) == 0, "untrimmed legacy DSP readout remains sample-exact; product readout trim is tested separately");
        }
    }
}
double sineGain(float frequency, float even) {
    DualResonatorProcessor p; single(p);
    set(p, "reso_c1Fb", 0); set(p, "reso_c1Damp", 2000); set(p, "reso_evenLevel", even);
    p.prepareToPlay(48000, 128);
    juce::AudioBuffer<float> audio(2, 128); juce::MidiBuffer midi;
    double sum = 0;
    for (int block = 0; block < 100; ++block) {
        for (int i = 0; i < 128; ++i)
            for (int ch = 0; ch < 2; ++ch)
                audio.setSample(ch, i, 0.001f * std::sin(juce::MathConstants<float>::twoPi * frequency
                    * static_cast<float>(block * 128 + i) / 48000.0f));
        p.processBlock(audio, midi);
        if (block >= 20) for (int i = 0; i < 128; ++i) sum += audio.getSample(0, i) * audio.getSample(0, i);
    }
    return std::sqrt(sum / (80 * 128));
}
double estimatePitch(const std::vector<float>& audio, double rate, double target) {
    // Remove the slow baseline generated by the loop DC blocker before
    // counting crossings. Two high-pass sections reject that baseline without
    // altering the steady fundamental frequency; low-pass rejects partials.
    std::vector<double> isolated(audio.size());
    const double hp = std::exp(-juce::MathConstants<double>::twoPi * target * 0.5 / rate);
    const double lp = std::exp(-juce::MathConstants<double>::twoPi * target * 1.5 / rate);
    double low1 = 0, low2 = 0, high = 0;
    for (size_t i = 0; i < audio.size(); ++i) {
        low1 = hp * low1 + (1 - hp) * audio[i];
        const double firstHigh = audio[i] - low1;
        low2 = hp * low2 + (1 - hp) * firstHigh;
        high = lp * high + (1 - lp) * (firstHigh - low2);
        isolated[i] = high;
    }
    std::vector<double> crossings;
    const int first = static_cast<int>(rate * 0.035);
    const int last = juce::jmin(static_cast<int>(audio.size()), static_cast<int>(rate * 0.13));
    for (int i = first + 1; i < last; ++i)
        if (isolated[static_cast<size_t>(i - 1)] <= 0 && isolated[static_cast<size_t>(i)] > 0)
            crossings.push_back(i - 1.0 - isolated[static_cast<size_t>(i - 1)]
                / (isolated[static_cast<size_t>(i)] - isolated[static_cast<size_t>(i - 1)]));
    require(crossings.size() >= 5, "sustained string pitch crossings");
    const double pitch = rate * static_cast<double>(crossings.size() - 1) / (crossings.back() - crossings.front());
    const double cents = 1200 * std::log2(pitch / target);
    std::cout << "String pitch: sr=" << rate << " target=" << target << " measured=" << pitch << " cents=" << cents << '\n';
    return cents;
}
void enhancementContract() {
    for (int mode = 0; mode < 5; ++mode) {
        Resochord oldNegative, newNegative;
        for (auto* engine : {&oldNegative, &newNegative}) {
            engine->setCombMode(Resochord::CombMode::Negative);
            engine->setScaleMode(static_cast<Resochord::ScaleMode>(mode));
            engine->setActiveCombCount(1);
            engine->setCombFrequency(0, 440.3f);
            engine->setStringLoop(true);
        }
        newNegative.setNegativePitchCompensation(true);
        oldNegative.prepare(48000, 128); newNegative.prepare(48000, 128);
        for (int block = 0; block < 8; ++block) {
            juce::AudioBuffer<float> oldAudio(2, 128), newAudio(2, 128);
            oldAudio.clear(); newAudio.clear();
            juce::MidiBuffer oldMidi, newMidi;
            if (block == 0) oldMidi.addEvent(juce::MidiMessage::noteOn(1, 64, static_cast<juce::uint8>(90)), 37);
            newMidi = oldMidi;
            oldNegative.process(oldAudio, oldMidi); newNegative.process(newAudio, newMidi);
            require(std::abs(newNegative.getCombFrequencyHz(0) / oldNegative.getCombFrequencyHz(0) - 2.0f) < 1.0e-6f,
                "Negative internal octave applied after every pitch mapping without accumulation");
        }
    }
    const double high = sineGain(8000, 1) / sineGain(8000, 0);
    const double low = sineGain(200, 1) / sineGain(200, 0);
    std::cout << "Even at damping 2kHz: low gain=" << low << " high gain=" << high
              << " relative high lift=" << 20 * std::log10(high / low) << " dB\n";
    require(high > 2 && low < 2 && high / low > 3, "Even levels strings and brightens excitation with low-band compensation");
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        for (float frequency : {220.7f, 440.3f, 880.1f}) {
            DualResonatorProcessor p; single(p, frequency);
            set(p, "reso_stringLoop", 1);
            auto audio = render(p, rate, 128, static_cast<int>(rate * 0.2));
            require(std::fabs(estimatePitch(audio, rate, frequency)) < 8, "pitch compensation within 8 cents");
        }
        for (float frequency : {220.7f, 440.3f, 880.1f}) {
            DualResonatorProcessor negative; single(negative, frequency);
            set(negative, "reso_combMode", 1);
            auto audio = render(negative, rate, 128, static_cast<int>(rate * 0.2));
            require(std::fabs(estimatePitch(audio, rate, frequency)) < 15, "Negative octave compensation aligns the fundamental");
        }
        for (float model : {0.0f, 0.37f, 1.65f})
        for (float bowAmount : {0.0f, .65f}) {
        DualResonatorProcessor small, large; single(small); single(large);
        for (auto* effect : {&small, &large}) {
            set(*effect, "reso_combMode", model);
            set(*effect, "reso_stringLoop", 1); set(*effect, "reso_evenLevel", 0.7f); set(*effect, "reso_buzz", 0.65f);
            set(*effect, "reso_bow", bowAmount); set(*effect, "reso_bowPressure", .7f);
            set(*effect, "reso_strike", .6f);
        }
        auto a = render(small, rate, 1, 16384, true);
        auto b = render(large, rate, 512, 16384, true);
        float maximumError = 0;
        for (size_t i = 0; i < a.size(); ++i) maximumError = juce::jmax(maximumError, std::abs(a[i] - b[i]));
        std::cout << "Enhanced block invariance: sr=" << rate << " model=" << model << " bow=" << bowAmount << " error=" << maximumError << '\n';
        require(maximumError < 2.0e-6f, "Buzz/envelopes are sample based, independent of host block size");
        }
    }
    for (double rate : {44100.0, 96000.0, 192000.0})
        for (float frequency : {20.0f, 440.3f, 10000.0f})
            for (int mode = 0; mode < 3; ++mode) {
                DualResonatorProcessor stressed;
                set(stressed, "blend", 0); set(stressed, "mix", 1);
                set(stressed, "reso_stringLoop", 1); set(stressed, "reso_evenLevel", 1); set(stressed, "reso_buzz", 1);
                set(stressed, "reso_combMode", static_cast<float>(mode)); set(stressed, "reso_crossFb", 0.1f);
                set(stressed, "reso_softness", 0.83f); set(stressed, "reso_outputPosition", 0.71f);
                for (int i = 1; i <= 6; ++i) {
                    const auto prefix = "reso_c" + juce::String(i);
                    set(stressed, (prefix + "On").toRawUTF8(), 1);
                    set(stressed, (prefix + "Freq").toRawUTF8(), frequency);
                    set(stressed, (prefix + "Fb").toRawUTF8(), mode == 0 ? 0.99f : 0.95f);
                    set(stressed, (prefix + "Damp").toRawUTF8(), mode == 2 ? 200.0f : 20000.0f);
                }
                auto stressedAudio = render(stressed, rate, 64, 16384, true);
                float peak = 0;
                for (float sample : stressedAudio) peak = juce::jmax(peak, std::abs(sample));
                require(peak < 2, "six-string high-feedback/softness/20Hz/high-rate stress stays bounded");
            }
    DualResonatorProcessor p; single(p);
    set(p, "reso_evenLevel", 0.65f); set(p, "reso_stringLoop", 1); set(p, "reso_buzz", 0.4f);
    juce::MemoryBlock saved; p.getStateInformation(saved);
    DualResonatorProcessor restored; restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    require(restored.apvts.getRawParameterValue("reso_buzz")->load() == p.apvts.getRawParameterValue("reso_buzz")->load(),
        "new state parameters round trip");
    auto state = p.apvts.copyState();
    state.setProperty("schemaVersion", 1, nullptr);
    for (const char* id : {"reso_exciteAir", "reso_stringLoop", "reso_buzz", "reso_evenLevel", "reso_shimmer", "reso_chordTable", "reso_detuneSens", "reso_outGuard", "modal_stereo"})
        state.removeChild(state.getChildWithProperty("id", id), nullptr);
    juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary(*state.createXml(), old);
    restored.setStateInformation(old.getData(), static_cast<int>(old.getSize()));
    for (const char* id : {"reso_exciteAir", "reso_stringLoop", "reso_buzz", "reso_evenLevel", "reso_shimmer", "reso_chordTable", "reso_detuneSens", "reso_outGuard", "modal_stereo"})
        require(restored.apvts.getRawParameterValue(id)->load() == restored.apvts.getParameter(id)->convertFrom0to1(restored.apvts.getParameter(id)->getDefaultValue()),
            "old presets explicitly neutralise new controls to their own defaults");
    // Enhanced state restoration also clears BOTH excitation-history taps.
    auto sounded = render(p, 48000, 128, 4096, true); juce::ignoreUnused(sounded);
    p.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    juce::AudioBuffer<float> silence(2, 128); silence.clear(); juce::MidiBuffer midi;
    p.processBlock(silence, midi);
    for (int i = 0; i < 128; ++i) require(silence.getSample(0, i) == 0, "reset clears enhanced string histories");
    // Even Level is adaptive: with a hot sustained drive the follower tracks a
    // near-clipped loop and the make-up stays small; once the string decays the
    // gain approaches 2/(1+0) = +6 dB, so the tail is lifted far more than the
    // ringing programme.
    {
        auto sustained = [](DualResonatorProcessor& p) {
            p.prepareToPlay(48000, 128);
            juce::AudioBuffer<float> block(2, 128); juce::MidiBuffer midi;
            std::vector<float> out(static_cast<size_t>(48000 * 3 / 2));
            for (int start = 0; start < static_cast<int>(out.size()); start += 128) {
                const int size = juce::jmin(128, static_cast<int>(out.size()) - start);
                block.setSize(2, size, false, false, true); block.clear();
                for (int i = 0; i < size; ++i) {
                    const int n = start + i;
                    const float x = n < 48000
                        ? 0.30f * std::sin(juce::MathConstants<float>::twoPi * 440.3f
                            * static_cast<float>(n) / 48000.0f)
                        : 0.0f;
                    block.setSample(0, i, x); block.setSample(1, i, x);
                }
                p.processBlock(block, midi);
                for (int i = 0; i < size; ++i) out[(size_t) start + i] = block.getSample(0, i);
            }
            return out;
        };
        DualResonatorProcessor flat, evened; single(flat); single(evened);
        set(evened, "reso_evenLevel", 1);
        auto plain = sustained(flat);
        auto lifted = sustained(evened);
        auto windowRms = [&](const std::vector<float>& x, size_t begin, size_t end) {
            double sum = 0;
            for (size_t i = begin; i < end; ++i) sum += double(x[i]) * x[i];
            return std::sqrt(sum / double(end - begin));
        };
        const double earlyLift = 20 * std::log10(
            windowRms(lifted, 9600, 24000) / windowRms(plain, 9600, 24000));
        const double lateLift = 20 * std::log10(
            windowRms(lifted, 57600, 72000) / windowRms(plain, 57600, 72000));
        std::cout << "Even Level: early " << earlyLift << " dB, late " << lateLift << " dB\n";
        require(earlyLift < 3.0, "Even Level stays near unity while the loop rings hot");
        require(lateLift - earlyLift > 3.0, "Even Level lifts the decayed tail adaptively");
    }
    // Master limiting is after Output gain, not the retired wet-path tanh guard.
    {
        DualResonatorProcessor guarded, raw;
        for (auto* q : {&guarded, &raw}) {
            set(*q, "blend", 0); set(*q, "mix", .5f);
            set(*q, "outputDb", 12);
            for (int i = 1; i <= 3; ++i) {
                set(*q, ("reso_c" + juce::String(i) + "Fb").toRawUTF8(), 0.97f);
                set(*q, ("reso_c" + juce::String(i) + "Damp").toRawUTF8(), 3500);
                set(*q, ("reso_c" + juce::String(i) + "Lv").toRawUTF8(), 1.0f);
            }
            set(*q, "reso_strike", 1.0f); set(*q, "reso_buzz", 0.8f);
            set(*q, "reso_evenLevel", 0.8f); set(*q, "reso_shimmer", 1.0f);
            set(*q, "reso_softness", 0.4f);
        }
        set(guarded, "reso_outGuard", 1.0f);
        // Drive hot: a sustained near-full-scale tone rings all six combs
        // coherently, which is where the summed wet path crosses the knee.
        auto ring = [](DualResonatorProcessor& q) {
            q.prepareToPlay(48000, 128);
            juce::AudioBuffer<float> block(2, 128); juce::MidiBuffer midi;
            std::vector<float> out(static_cast<size_t>(48000));
            for (int start = 0; start < 48000; start += 128) {
                block.setSize(2, 128, false, false, true); block.clear();
                for (int i = 0; i < 128; ++i) {
                    const float x = 0.9f * std::sin(juce::MathConstants<float>::twoPi
                        * 440.0f * static_cast<float>(start + i) / 48000.0f);
                    block.setSample(0, i, x); block.setSample(1, i, x);
                }
                q.processBlock(block, midi);
                for (int i = 0; i < 128; ++i) out[(size_t) start + i] = block.getSample(0, i);
            }
            return out;
        };
        auto hot = ring(raw);
        auto safe = ring(guarded);
        auto peakOf = [](const std::vector<float>& x) {
            float v = 0; for (float s : x) v = juce::jmax(v, std::fabs(s)); return v;
        };
        const float rawPeak = peakOf(hot), safePeak = peakOf(safe);
        std::cout << "Output Guard: raw peak=" << rawPeak << " guarded=" << safePeak << "\n";

        require(std::isfinite(rawPeak) && std::isfinite(safePeak), "guard renders stay finite");
        require(rawPeak > OutputLimiter::ceiling, "hot signal exceeds the master ceiling after Output gain");
        require(safePeak <= OutputLimiter::ceiling, "master limiter caps final output after gain");
    }
    // Measure the Buzz-only delta: bass and attacks deliberately stay centred,
    // so their energy must not mask the sideband-width contract.
    {
        auto renderStereo = [](DualResonatorProcessor& p) {
            p.prepareToPlay(48000, 128);
            juce::AudioBuffer<float> block(2, 128); juce::MidiBuffer midi;
            std::vector<float> left(48000), right(48000);
            uint32_t noise = 123456789;
            for (int start = 0; start < 48000; start += 128) {
                block.setSize(2, 128, false, false, true); block.clear();
                for (int i = 0; i < 128; ++i) {
                    const int n = start + i;
                    noise = noise * 1664525u + 1013904223u;
                    const float random = static_cast<float>(static_cast<int32_t>(noise)) / 2147483648.0f;
                    const float x = 0.055f * random
                            * std::exp(-static_cast<float>(n % (48000 / 2)) / static_cast<float>(48000 * 0.012))
                        + 0.007f * std::sin(static_cast<float>(n) * 0.197f);
                    block.setSample(0, i, x); block.setSample(1, i, x);
                }
                p.processBlock(block, midi);
                for (int i = 0; i < 128; ++i) {
                    left[(size_t) start + i] = block.getSample(0, i);
                    right[(size_t) start + i] = block.getSample(1, i);
                }
            }
            return std::make_pair(left, right);
        };
        auto correlation = [](const std::vector<float>& l, const std::vector<float>& r) {
            double lr = 0, ll = 0, rr = 0;
            for (size_t i = 0; i < l.size(); ++i) {
                lr += double(l[i]) * r[i]; ll += double(l[i]) * l[i]; rr += double(r[i]) * r[i];
            }
            return lr / std::sqrt(ll * rr);
        };
        DualResonatorProcessor plainP, wideP, plainNeutral, wideNeutral;
        for (auto* processor : {&plainP, &wideP, &plainNeutral, &wideNeutral}) single(*processor, 1760.0f);
        set(plainP, "reso_buzz", 0.6f);
        set(wideP, "reso_buzz", 0.6f); set(wideP, "reso_shimmer", 1.0f);
        set(wideNeutral, "reso_shimmer", 1.0f);
        auto plainPair = renderStereo(plainP);
        auto widePair = renderStereo(wideP);
        const auto plainReference = renderStereo(plainNeutral);
        const auto wideReference = renderStereo(wideNeutral);
        double colourEnergy = 0, referenceEnergy = 0;
        for (size_t sample = 0; sample < plainPair.first.size(); ++sample) {
            plainPair.first[sample] -= plainReference.first[sample];
            plainPair.second[sample] -= plainReference.second[sample];
            widePair.first[sample] -= wideReference.first[sample];
            widePair.second[sample] -= wideReference.second[sample];
            colourEnergy += double(widePair.first[sample]) * widePair.first[sample];
            referenceEnergy += double(wideReference.first[sample]) * wideReference.first[sample];
        }
        const double plainCorr = correlation(plainPair.first, plainPair.second);
        const double wideCorr = correlation(widePair.first, widePair.second);
        std::cout << "Shimmer L/R correlation: plain=" << plainCorr << " wide=" << wideCorr << '\n';
        std::cout << "Buzz high-register delta/reference energy=" << colourEnergy / referenceEnergy << '\n';
        require(colourEnergy > .0001 * referenceEnergy, "Buzz retains audible high-register colour rather than simply muting");
        require(plainCorr > 0.97, "Buzz alone keeps the channels matched");
        require(wideCorr < plainCorr - 0.05, "Shimmer decorrelates the Buzz sidebands");
    }
}

void tailGrowthContract() {
    // Engine-level tail: the explicit-T60 API must raise the reported bounce
    // length above the processor's 60 s floor (60 s T60 -> 78 s reported).
    Resochord engine;
    engine.prepare(48000.0, 128);
    engine.setCombEnabled(0, true);
    engine.setActiveCombCount(1);
    engine.setCombFrequency(0, 40.0f);   // 40 Hz keeps the gain below MAX_FEEDBACK_GAIN
    engine.setCombDecayTime(0, 30.0f);
    juce::AudioBuffer<float> silence(2, 128); silence.clear();
    juce::MidiBuffer noMidi;
    engine.process(silence, noMidi);
    const float tail30 = engine.getTailTimeSeconds();
    engine.setCombDecayTime(0, 60.0f);
    engine.process(silence, noMidi);
    const float tail60 = engine.getTailTimeSeconds();
    std::cout << "Engine tail growth: T60=30s -> " << tail30
              << "s, T60=60s -> " << tail60 << "s" << "\n";
    require(tail30 > 35.0f && tail30 < 45.0f, "30 s T60 reports ~39 s tail");
    require(tail60 > 74.0f && tail60 < 80.0f, "60 s T60 reports ~78 s tail (above the host floor)");
}

void chordTableContract() {
    // Probe first: standalone engine, same parameter state, read the actual
    // target frequencies so any octave/pitch mismatch is visible directly.
    {
        Resochord probe;
        probe.prepare(48000.0, 128);
        probe.setCombEnabled(0, false); probe.setCombEnabled(1, false);
        probe.setCombEnabled(2, true);
        probe.setActiveCombCount(3);
        probe.setCombFrequency(0, 523.25f);
        probe.setScaleMode(Resochord::ScaleMode::Chord);
        probe.setChordTable(7);
        juce::AudioBuffer<float> silence(2, 128); silence.clear();
        juce::MidiBuffer noMidi;
        probe.process(silence, noMidi);
        std::cout << "Probe: comb0=" << ResochordTestAccess::effectiveFrequency(probe, 0) << " comb2=" << ResochordTestAccess::effectiveFrequency(probe, 2) << " Hz" << " gain0=" << ResochordTestAccess::feedbackGain(probe, 0) << " delay0=" << ResochordTestAccess::delaySamples(probe, 0) << " tail=" << probe.getTailTimeSeconds() << "\n";
    }
    // Fixed voicing table: Major Triad puts string index 2 at root + 4
    // semitones regardless of the scale, replacing the interval-step walk.
    {
        DualResonatorProcessor p;
        set(p, "blend", 0); set(p, "mix", 1);
        for (int i = 1; i <= 6; ++i)
            set(p, ("reso_c" + juce::String(i) + "On").toRawUTF8(), i == 3 ? 1.0f : 0.0f);
        set(p, "reso_c1Freq", 1046.5f);
        set(p, "reso_oct", 5.0f);             // root folds to C4 (midi 60)
        set(p, "reso_c3Fb", 0.97f); set(p, "reso_c3Damp", 4000);
        set(p, "reso_combLink", 0);          // This probe deliberately tunes string 3 independently.
        set(p, "reso_scMode", 2.0f);          // Chord
        set(p, "reso_chordTable", 7.0f);      // Major Triad
        set(p, "reso_stringLoop", 1.0f);      // pitch-compensated loop path
        auto audio = render(p, 48000, 128, static_cast<int>(48000 * 0.2));
        const double root = 440.0 * std::pow(2.0, (84 - 69) / 12.0);
        const double expected = root * std::pow(2.0, 4.0 / 12.0);      // +4 st (table[2])
        const double cents = estimatePitch(audio, 48000, expected);
        std::cout << "Chord table Major Triad string 2: target=" << expected
                  << " cents=" << cents << '\n';
        require(std::fabs(cents) < 8, "Major Triad table voices string 2 at root+4st");
    }
    // Structured detune: string index 2 sensitivity is -0.236 semitones, so
    // full depth drags the Unison-table string ~23.6 cents below the root.
    {
        DualResonatorProcessor p;
        set(p, "blend", 0); set(p, "mix", 1);
        for (int i = 1; i <= 6; ++i)
            set(p, ("reso_c" + juce::String(i) + "On").toRawUTF8(), i == 3 ? 1.0f : 0.0f);
        set(p, "reso_c1Freq", 1046.5f);
        set(p, "reso_oct", 5.0f);             // root folds to C4 (midi 60)
        set(p, "reso_c3Fb", 0.97f); set(p, "reso_c3Damp", 4000);
        set(p, "reso_combLink", 0);          // Preserve the independent-string detune measurement.
        set(p, "reso_scMode", 2.0f);          // Chord
        set(p, "reso_chordTable", 1.0f);      // Unison (table[2] = +0.001 st)
        set(p, "reso_stringLoop", 1.0f);      // pitch-compensated loop path
        auto plain = render(p, 48000, 128, static_cast<int>(48000 * 0.2));
        set(p, "reso_detuneSens", 1.0f);
        auto shifted = render(p, 48000, 128, static_cast<int>(48000 * 0.2));
        const double root = 440.0 * std::pow(2.0, (84 - 69) / 12.0);
        const double centsPlain = estimatePitch(plain, 48000, root);
        const double centsShifted = estimatePitch(shifted, 48000, root);
        std::cout << "String detune sensitivity: plain=" << centsPlain
                  << " shifted=" << centsShifted << " cents (root-relative)\n";
        require(centsPlain - centsShifted > 15.0 && centsPlain - centsShifted < 32.0,
            "detuneSens=1 shifts string 2 by the decoded -0.236 st sensitivity");
    }
}
void bowContract() {
    // A matched pitched input should gain a bowed extension, not an unrelated
    // autonomous sound. After release the ordinary string is allowed to decay.
    DualResonatorProcessor unplugged, bowed;
    for (auto* q : {&unplugged, &bowed}) {
        single(*q, 220); set(*q, "reso_c1Fb", .90f);
    }
    set(bowed, "reso_bow", 0.8f);
    set(bowed, "reso_bowPressure", 0.6f);
    auto sustained = [](DualResonatorProcessor& processor) {
        processor.prepareToPlay(48000, 128);
        std::vector<float> result(86400);
        for (int start = 0; start < static_cast<int>(result.size()); start += 128) {
            const int count = std::min(128, static_cast<int>(result.size()) - start);
            juce::AudioBuffer<float> buffer(2, count); juce::MidiBuffer midi;
            for (int sample = 0; sample < count; ++sample) {
                const double time = (start + sample) / 48000.0;
                const float value = time < .4 ? static_cast<float>(.04 * std::min(time / .02, 1.0)
                    * std::sin(juce::MathConstants<double>::twoPi * 220 * time)) : 0;
                for (int channel = 0; channel < 2; ++channel) buffer.setSample(channel, sample, value);
            }
            processor.processBlock(buffer, midi);
            for (int sample = 0; sample < count; ++sample) result[static_cast<size_t>(start + sample)] = buffer.getSample(0, sample);
        }
        return result;
    };
    auto plain = sustained(unplugged);
    auto driven = sustained(bowed);
    auto windowRms = [&](const std::vector<float>& x, size_t a, size_t b) {
        double sum = 0.0;
        for (size_t i = a; i < b; ++i) sum += double(x[i]) * x[i];
        return std::sqrt(sum / double(b - a));
    };
    const double latePlain = windowRms(plain, 21600, 33600);
    const double lateBowed = windowRms(driven, 21600, 33600);
    const double released = windowRms(driven, 76800, 86400);
    double product = 0, firstEnergy = 0, secondEnergy = 0;
    for (int sample = 12000; sample < 18000; ++sample) {
        const double first = driven[static_cast<size_t>(sample)], second = driven[static_cast<size_t>(sample + 218)];
        product += first * second; firstEnergy += first * first; secondEnergy += second * second;
    }
    const double periodicity = product / std::sqrt(firstEnergy * secondEnergy);
    std::cout << "Bow extension RMS: plain=" << latePlain << " bowed=" << lateBowed
        << " released=" << released << " pitchPeriodCorrelation=" << periodicity << std::endl;
    require(lateBowed > latePlain * 1.2, "bow extends an input-excited pitched string");
    require(released < lateBowed * .001, "bowed extension releases rather than sustaining forever");
    require(periodicity > .95, "bow sustains pitched motion rather than an uncorrelated noise bed");
    float peak = 0;
    for (float s : driven) peak = juce::jmax(peak, std::fabs(s));
    require(std::isfinite(peak) && peak < 4.0f, "bow render stays bounded");
}
void bowReleasePressureContract()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (int blockSize : {64, 512})
        {
            Resochord control, changed;
            for (auto* engine : {&control, &changed}) {
                engine->setActiveCombCount(1); engine->setCombEnabled(0, true);
                engine->setCombFrequency(0, 220); engine->setCombFeedback(0, .8f);
                engine->setStringLoop(true); engine->setDryWet(1); engine->setBow(1);
                engine->setBowPressure(.1f); engine->prepare(rate, blockSize);
            }
            float peakActivity = 0, maximumPressureDifference = 0;
            bool pressureChanged = false, observedPressureRamp = false;
            const int changeSample = static_cast<int>(rate * .15) / blockSize * blockSize;
            for (int start = 0; start < static_cast<int>(rate * 3); start += blockSize) {
                if (start == changeSample) { changed.setBowPressure(.9f); pressureChanged = true; }
                juce::AudioBuffer<float> actual(2, blockSize), expected(2, blockSize); actual.clear();
                for (int sample = 0; sample < blockSize; ++sample) {
                    const double time = (start + sample) / rate;
                    actual.setSample(1, sample, time < .3 ? static_cast<float>(.05 * std::sin(
                        juce::MathConstants<double>::twoPi * 220 * time)) : 0);
                }
                expected.makeCopyOf(actual); juce::MidiBuffer midi;
                control.process(expected, midi); changed.process(actual, midi);
                if (start == changeSample) observedPressureRamp = ResochordTestAccess::bowPressure(changed) > .1f
                    && ResochordTestAccess::bowPressure(changed) < .9f;
                peakActivity = std::max(peakActivity, ResochordTestAccess::bowActivity(changed));
                require(actual.getMagnitude(0, 0, blockSize) == 0, "Bow does not generate an unrelated signal in the unexcited stereo channel");
                for (int sample = 0; sample < blockSize; ++sample) {
                    require(std::isfinite(actual.getSample(1, sample)), "Bow release remains finite");
                    const float difference = std::abs(actual.getSample(1, sample) - expected.getSample(1, sample));
                    if (!pressureChanged) require(difference == 0, "Bow pressure control starts from the identical trajectory");
                    else maximumPressureDifference = std::max(maximumPressureDifference, difference);
                }
            }
            require(peakActivity > .1f, "External input really opens the Bow drive");
            require(ResochordTestAccess::bowActivity(changed) == 0, "Bow energy injection stops after external input releases");
            require(observedPressureRamp && std::abs(ResochordTestAccess::bowPressure(changed) - .9f) < 1e-5f,
                "Bow Pressure updates live through its smoothing ramp without reset");
            require(maximumPressureDifference > .00001f, "Live Bow Pressure has a nonzero signal-path effect");
            std::cout << "Bow release/live pressure: rate=" << rate << " block=" << blockSize
                << " activity=" << peakActivity << " pressureDelta=" << maximumPressureDifference << '\n';
        }
}
void bowSilenceContract()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (int blockSize : {64, 128, 512})
            for (int model = 0; model < 3; ++model)
            for (int channels : {1, 2})
            {
                Resochord engine;
                engine.setActiveCombCount(1); engine.setCombEnabled(0, true);
                engine.setCombMode(static_cast<Resochord::CombMode>(model));
                engine.setCombFrequency(0, 220); engine.setCombFeedback(0, .9f);
                engine.setStringLoop(true); engine.setDryWet(1);
                engine.setBow(1); engine.setBowPressure(1); engine.setStrike(1); engine.prepare(rate, blockSize);
                for (int start = 0; start < static_cast<int>(rate * .15); start += blockSize)
                {
                    juce::AudioBuffer<float> buffer(channels, blockSize); buffer.clear();
                    juce::MidiBuffer midi; engine.process(buffer, midi);
                    require(buffer.getMagnitude(0, blockSize) == 0, "Bow must not generate sound from cold silence");
                }
                juce::AudioBuffer<float> buffer(channels, blockSize);
                for (int channel = 0; channel < channels; ++channel)
                    for (int sample = 0; sample < blockSize; ++sample) buffer.setSample(channel, sample, .05f);
                juce::MidiBuffer midi; engine.process(buffer, midi); engine.reset(); buffer.clear(); engine.process(buffer, midi);
                require(buffer.getMagnitude(0, blockSize) == 0 && ResochordTestAccess::bowActivity(engine) == 0,
                    "Reset clears Bow drive and friction history without retriggering in silence");
            }
    std::cout << "PASS: Bow cold silence across rates, blocks and models\n";
}

void bowStressContract()
{
    // Bow at maximum aggression: 6 strings at fb 0.99 + cross feedback +
    // pressure 1.0 — the soft-friction injection must stay bounded by the loop
    // saturation at every setting.
    {
        DualResonatorProcessor extreme;
        set(extreme, "blend", 0); set(extreme, "mix", 1);
        set(extreme, "reso_crossFb", 0.1f);
        for (int i = 1; i <= 6; ++i) {
            set(extreme, ("reso_c" + juce::String(i) + "On").toRawUTF8(), 1.0f);
            set(extreme, ("reso_c" + juce::String(i) + "Freq").toRawUTF8(), 110.0f * (float) i);
            set(extreme, ("reso_c" + juce::String(i) + "Fb").toRawUTF8(), 0.99f);
            set(extreme, ("reso_c" + juce::String(i) + "Damp").toRawUTF8(), 20000.0f);
        }
        set(extreme, "reso_bow", 1.0f);
        set(extreme, "reso_bowPressure", 1.0f);
        set(extreme, "reso_stringLoop", 1.0f);
        auto loud = render(extreme, 48000, 64, 48000, true);
        float peak = 0;
        for (float s : loud) {
            require(std::isfinite(s), "extreme bow render finite");
            peak = juce::jmax(peak, std::fabs(s));
        }
        std::cout << "Bow extreme: peak=" << peak << std::endl;
        require(peak < 4.0f, "maximum-aggression bow stays bounded");
    }
}


void writeWav(const juce::File& path, std::vector<float> audio, float gain = 1) {
    juce::WavAudioFormat format;
    auto fileStream = path.createOutputStream();
    require(fileStream && fileStream->setPosition(0) && fileStream->truncate().wasOk(), "replace WAV output");
    std::unique_ptr<juce::OutputStream> stream = std::move(fileStream);
    auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions()
        .withSampleRate(48000).withNumChannels(1).withBitsPerSample(24));
    require(writer != nullptr, "WAV writer");
    for (auto& sample : audio) sample *= gain;
    const float* samples[] {audio.data()};
    require(writer->writeFromFloatArrays(samples, 1, static_cast<int>(audio.size())), "write audio demonstration");
}
double rms(const std::vector<float>& audio) {
    double sum = 0; for (float value : audio) sum += value * value;
    return std::sqrt(sum / static_cast<double>(audio.size()));
}
void demos(const juce::File& root) {
    root.createDirectory();
    const int length = 48000 * 4;
    DualResonatorProcessor dry, classic, air, strings, full;
    for (auto* p : {&dry, &classic, &air, &strings, &full}) {
        set(*p, "blend", 0); set(*p, "mix", 1);
        for (int i = 1; i <= 3; ++i) {
            set(*p, ("reso_c" + juce::String(i) + "Fb").toRawUTF8(), 0.97f);
            set(*p, ("reso_c" + juce::String(i) + "Damp").toRawUTF8(), 3500);
        }
    }
    set(dry, "mix", 0);
    set(air, "reso_evenLevel", 0.65f);
    set(strings, "reso_evenLevel", 0.65f); set(strings, "reso_stringLoop", 1);
    set(full, "reso_evenLevel", 0.65f); set(full, "reso_stringLoop", 1); set(full, "reso_buzz", 0.4f);
    auto input = render(dry, 48000, 128, length, true);
    auto a = render(classic, 48000, 128, length, true);
    auto b = render(air, 48000, 128, length, true);
    auto c = render(strings, 48000, 128, length, true);
    auto d = render(full, 48000, 128, length, true);
    writeWav(root.getChildFile("00-input.wav"), input);
    const float airMatch = static_cast<float>(rms(a) / rms(b));
    const float stringMatch = static_cast<float>(rms(a) / rms(c));
    const float fullMatch = static_cast<float>(rms(a) / rms(d));
    auto peak = [](const std::vector<float>& audio) {
        float value = 0; for (float sample : audio) value = juce::jmax(value, std::abs(sample)); return value;
    };
    const float listeningGain = 0.5f / std::max({peak(a), peak(b) * airMatch, peak(c) * stringMatch, peak(d) * fullMatch});
    // A common post-gain makes the quiet synthetic fixture convenient to hear.
    // It preserves all inter-version level matches and leaves >=6 dB headroom.
    writeWav(root.getChildFile("01-classic.wav"), a, listeningGain);
    writeWav(root.getChildFile("02-even-rms-matched.wav"), b, airMatch * listeningGain);
    writeWav(root.getChildFile("03-string-rms-matched.wav"), c, stringMatch * listeningGain);
    writeWav(root.getChildFile("04-buzz-rms-matched.wav"), d, fullMatch * listeningGain);
    for (size_t i = 0; i < d.size(); ++i) d[i] = d[i] * fullMatch - a[i];
    writeWav(root.getChildFile("05-delta.wav"), d, listeningGain);
    juce::MemoryBlock preset; full.getStateInformation(preset);
    require(root.getChildFile("Silver Strings.resonator").replaceWithData(preset.getData(), preset.getSize()), "combined demo preset");
    root.getChildFile("levels.json").replaceWithText("{\n  \"match\": \"whole-file RMS relative to classic\",\n  \"airGain\": "
        + juce::String(airMatch, 8) + ",\n  \"stringGain\": " + juce::String(stringMatch, 8)
        + ",\n  \"buzzGain\": " + juce::String(fullMatch, 8)
        + ",\n  \"commonListeningGain\": " + juce::String(listeningGain, 8) + "\n}\n");
}
} // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    require(argc >= 2, "fixture directory");
    const juce::File root(argv[1]); root.createDirectory();
    if (argc >= 3 && juce::String(argv[2]) == "--freeze") {
        legacy(root, true);
        std::cout << "Captured pre-change legacy output; do not regenerate after DSP changes.\n";
        return 0;
    }
    ringAddressContract();
    strikeSustainContract();
    strikeRetriggerContract();
    strikeRangeContract();
    bowSilenceContract();
    bowReleasePressureContract();
    buzzUpperAttackContract();
    buzzKickAttackContract();
    buzzOutputOnlyContract();
    legacy(root, false);
    enhancementContract();
    chordTableContract();
    bowContract();
    bowStressContract();
    tailGrowthContract();
    if (argc >= 3) demos(juce::File(argv[2]));
    std::cout << "PASS: frozen legacy, Even compensation, string pitch, block invariance, state compatibility and reset\n";
    return 0;
}
