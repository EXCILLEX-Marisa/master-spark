#include "dsp/Resochord.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

struct ResochordTestAccess
{
    static void advanceLegacy(Resochord& engine)
    {
        auto& comb = engine.combs[0];
        if (!comb.pitchStateInitialised)
            return;
    
        bool delayChanged = false;
        if (comb.pitchCrossfadeActive)
        {
            comb.pitchCrossfadeMix = std::min(
                1.0f, comb.pitchCrossfadeMix + engine.pitchCrossfadeIncrement);
            comb.delaySamples = engine.clampDelaySamples(comb, engine.getPitchTransitionDelay(comb));
            delayChanged = true;
    
            if (comb.pitchCrossfadeMix >= 1.0f)
            {
                comb.stringTap[0].previousInput = comb.stringTap[1].previousInput;
                comb.stringTap[0].previousOutput = comb.stringTap[1].previousOutput;
                comb.pitchCrossfadeActive = false;
                comb.delaySamples = engine.clampDelaySamples(comb, comb.crossfadeToDelaySamples);
                comb.smoothedLogFrequency = comb.targetLogFrequency;
            }
        }
        else
        {
            const float logError = comb.targetLogFrequency - comb.smoothedLogFrequency;
            if (std::fabs(logError) < 1.0e-7f)
                comb.smoothedLogFrequency = comb.targetLogFrequency;
            else
            {
                comb.smoothedLogFrequency += engine.pitchSmoothingCoeff * logError;
                const float smoothedFrequency = std::exp(comb.smoothedLogFrequency);
                comb.delaySamples = engine.clampDelaySamples(comb,
                    static_cast<float>(engine.currentSampleRate) / smoothedFrequency);
                delayChanged = true;
            }
        }
    
        if (delayChanged)
        {
            engine.updateFeedbackGain(comb);
            engine.updateStringDelay(comb);
        }
    }

    static bool advanceCurrent(Resochord& engine) { return engine.advancePitchState(engine.combs[0]); }
    static void target(Resochord& engine, float frequency)
    {
        engine.setCombFrequency(0, frequency);
        engine.applyScaleQuantization();
    }
    static bool samePitch(const Resochord& first, const Resochord& second)
    {
        const auto& left = first.combs[0];
        const auto& right = second.combs[0];
        if (left.smoothedLogFrequency != right.smoothedLogFrequency || left.targetLogFrequency != right.targetLogFrequency
            || left.delaySamples != right.delaySamples || left.feedbackGain != right.feedbackGain
            || left.pitchCrossfadeActive != right.pitchCrossfadeActive || left.pitchCrossfadeMix != right.pitchCrossfadeMix) return false;
        for (size_t tap = 0; tap < left.stringTap.size(); ++tap)
            if (left.stringTap[tap].integerDelay != right.stringTap[tap].integerDelay
                || left.stringTap[tap].coefficient != right.stringTap[tap].coefficient) return false;
        return true;
    }
    static bool residualIsStalled(const Resochord& engine)
    {
        return std::abs(engine.combs[0].targetLogFrequency - engine.combs[0].smoothedLogFrequency) >= 1e-7f;
    }
    static int allocatedDelaySamples(const Resochord& resochord)
    {
        return resochord.allocatedDelaySamples;
    }

    static size_t delayBufferSize(const Resochord& resochord, int combIndex)
    {
        return resochord.combs[(size_t) combIndex].delayBuffer[0].size();
    }

    static float baseFrequency(const Resochord& resochord, int combIndex)
    {
        return resochord.combs[(size_t) combIndex].baseFrequency;
    }

    static float effectiveFrequency(const Resochord& resochord, int combIndex)
    {
        return resochord.combs[(size_t) combIndex].effectiveFrequency;
    }

    static float delaySamples(const Resochord& resochord, int combIndex)
    {
        return resochord.combs[(size_t) combIndex].delaySamples;
    }

    static float targetT60(const Resochord& resochord, int combIndex)
    {
        return resochord.combs[(size_t) combIndex].targetT60Seconds;
    }

    static float feedbackGain(const Resochord& resochord, int combIndex)
    {
        return resochord.combs[(size_t) combIndex].feedbackGain;
    }

    static bool pitchCrossfadeActive(const Resochord& resochord, int combIndex)
    {
        return resochord.combs[(size_t) combIndex].pitchCrossfadeActive;
    }

    static float softnessTarget(const Resochord& resochord)
    {
        return resochord.softness;
    }

    static float softnessMix(const Resochord& resochord)
    {
        return resochord.currentSoftMix;
    }

    static float outputPosition(const Resochord& resochord, int combIndex)
    {
        return resochord.combs[(size_t) combIndex].outputPosition;
    }

    static float crossFeedback(const Resochord& resochord)
    {
        return resochord.crossFeedback;
    }

    static int midiNote(const Resochord& resochord, int combIndex)
    {
        return static_cast<int>(std::lround(ScaleQuantizer::freqToMidi(
            resochord.midiFreqs[(size_t) combIndex])));
    }

    static int heldMidiNoteCount(const Resochord& resochord)
    {
        return resochord.heldMidiNoteCount;
    }
    static float interpolate(const Resochord& engine, const std::vector<float>& buffer, float position)
    {
        return engine.readDelayLagrange3(buffer, position);
    }
    static void invalidateCoefficients(Resochord& engine)
    {
        for (auto& comb : engine.combs) comb.stringCoefficientsValid = false;
    }
};

namespace
{
    bool testPitchSmootherStalledWork()
    {
        int stalledCases = 0;
        for (double rate : {44100.0, 48000.0, 96000.0})
            for (int model = 0; model < 3; ++model)
            {
                Resochord current, legacy;
                for (auto* engine : {&current, &legacy})
                {
                    engine->setCombFrequency(0, 440);
                    engine->setCombMode(static_cast<Resochord::CombMode>(model));
                    engine->setNegativePitchCompensation(model == 1);
                    engine->setStringLoop(true);
                    engine->prepare(rate, 128);
                }
                for (float frequency : {440.1f, 441.5f, 880.0f, 880.2f, 110.0f, 110.1f})
                {
                    ResochordTestAccess::target(current, frequency); ResochordTestAccess::target(legacy, frequency);
                    int lateRebuilds = 0;
                    const int samples = static_cast<int>(rate * .5);
                    for (int sample = 0; sample < samples; ++sample)
                    {
                        const bool rebuilt = ResochordTestAccess::advanceCurrent(current);
                        ResochordTestAccess::advanceLegacy(legacy);
                        if (!ResochordTestAccess::samePitch(current, legacy))
                        {
                            std::cerr << "Pitch control trajectory changed rate=" << rate << " model=" << model << " frequency=" << frequency << " sample=" << sample << '\n';
                            return false;
                        }
                        if (sample > samples - 1024 && rebuilt) ++lateRebuilds;
                    }
                    if (lateRebuilds != 0) { std::cerr << "Settled pitch still rebuilds coefficients\n"; return false; }
                    if (ResochordTestAccess::residualIsStalled(current)) ++stalledCases;
                }
            }
        std::cout << "Pitch smoothing: exact legacy control trajectory; zero late coefficient rebuilds; stalled cases=" << stalledCases << '\n';
        return stalledCases > 0;
    }
    bool testCachedCoefficientsAndInterpolation()
    {
        Resochord engine;
        for (int size : {1, 2, 3, 4, 7, 31, 2404})
        {
            std::vector<float> buffer(static_cast<size_t>(size));
            for (int index = 0; index < size; ++index) buffer[static_cast<size_t>(index)] = std::sin(static_cast<float>(index) * .73f);
            for (int positionIndex = -24 * size; positionIndex <= 24 * size; ++positionIndex)
            {
                const float position = static_cast<float>(positionIndex) * .125f;
                const int center = static_cast<int>(std::floor(position));
                const float fraction = position - static_cast<float>(center);
                const auto read = [&](int index)
                {
                    index %= size;
                    if (index < 0) index += size;
                    return buffer[static_cast<size_t>(index)];
                };
                const float previous = read(center - 1), current = read(center), next = read(center + 1), second = read(center + 2);
                const float linear = .5f * (next - previous);
                const float quadratic = previous - 2.5f * current + 2.0f * next - .5f * second;
                const float cubic = .5f * (second - previous) + 1.5f * (current - next);
                const float expected = ((cubic * fraction + quadratic) * fraction + linear) * fraction + current;
                if (ResochordTestAccess::interpolate(engine, buffer, position) != expected) return false;
            }
        }
        Resochord cached, uncached;
        for (double rate : {44100.0, 48000.0, 96000.0})
        {
            cached.prepare(rate, 128); uncached.prepare(rate, 128);
            for (int block = 0; block < 128; ++block)
            {
                for (auto* subject : {&cached, &uncached})
                {
                    subject->setCombDamping(0, 200.0f + static_cast<float>((block / 8) % 4) * 5500);
                    subject->setExciteAir(static_cast<float>((block / 12) % 3) * .5f);
                    subject->setShimmer(static_cast<float>((block / 16) % 3) * .5f);
                    subject->setStringLoop(block >= 20 && block < 100);
                    subject->setCombFrequency(0, block < 64 ? 220.0f : 440.3f);
                    if (block == 96) subject->reset();
                }
                ResochordTestAccess::invalidateCoefficients(uncached);
                juce::AudioBuffer<float> actual(2, 128), expected(2, 128);
                for (int channel = 0; channel < 2; ++channel)
                    for (int sample = 0; sample < 128; ++sample)
                        actual.setSample(channel, sample, .03f * std::sin(static_cast<float>(block * 128 + sample) * .39f));
                expected.makeCopyOf(actual);
                juce::MidiBuffer midi;
                cached.process(actual, midi); uncached.process(expected, midi);
                for (int channel = 0; channel < 2; ++channel)
                    for (int sample = 0; sample < 128; ++sample)
                        if (actual.getSample(channel, sample) != expected.getSample(channel, sample)) return false;
            }
        }
        std::cout << "PASS: exact interpolation wrap and coefficient-cache invalidation / reprepare / reset\n";
        return true;
    }
    bool approximatelyEqual(float actual, float expected, float relativeTolerance)
    {
        const float scale = std::max({1.0f, std::fabs(actual), std::fabs(expected)});
        return std::fabs(actual - expected) <= relativeTolerance * scale;
    }

    void configureSingleComb(Resochord& resochord, float frequencyHz)
    {
        resochord.setActiveCombCount(1);
        for (int i = 0; i < Resochord::MAX_COMBS; ++i)
            resochord.setCombEnabled(i, i == 0);
        resochord.setCombFrequency(0, frequencyHz);
        resochord.setCombFeedback(0, 0.8f);
        resochord.setCombDamping(0, 20000.0f);
        resochord.setCombLevel(0, 1.0f);
        resochord.setDryWet(1.0f);
    }

    std::vector<float> renderImpulse(Resochord& resochord, int totalSamples, int blockSize)
    {
        std::vector<float> rendered((size_t) totalSamples, 0.0f);
        juce::AudioBuffer<float> block(1, blockSize);
        juce::MidiBuffer midi;

        for (int position = 0; position < totalSamples; position += blockSize)
        {
            const int samplesThisBlock = std::min(blockSize, totalSamples - position);
            block.setSize(1, samplesThisBlock, false, false, true);
            block.clear();
            if (position == 0)
                block.setSample(0, 0, 1.0f);

            midi.clear();
            resochord.process(block, midi);
            for (int sample = 0; sample < samplesThisBlock; ++sample)
                rendered[(size_t) (position + sample)] = block.getSample(0, sample);
        }

        return rendered;
    }

    double differenceRms(const std::vector<float>& a, const std::vector<float>& b)
    {
        if (a.size() != b.size() || a.empty())
            return 0.0;

        double energy = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
        {
            const double difference = static_cast<double>(a[i])
                - static_cast<double>(b[i]);
            energy += difference * difference;
        }
        return std::sqrt(energy / static_cast<double>(a.size()));
    }

    bool testContinuousOutputPositions()
    {
        auto renderAt = [](float outputPosition)
        {
            Resochord resochord;
            configureSingleComb(resochord, 400.0f);
            resochord.setOutputPosition(outputPosition);
            resochord.prepare(48000.0, 61);
            return renderImpulse(resochord, 4096, 61);
        };

        const auto outputAtStart = renderAt(0.0f);
        const auto outputAtMiddle = renderAt(0.5f);
        const auto outputAtEnd = renderAt(1.0f);

        const std::array<double, 3> differences {
            differenceRms(outputAtStart, outputAtMiddle),
            differenceRms(outputAtMiddle, outputAtEnd),
            differenceRms(outputAtStart, outputAtEnd)
        };
        for (double difference : differences)
        {
            if (!std::isfinite(difference) || difference <= 1.0e-4)
            {
                std::cerr << "Pickup position did not change the delay-line response. rms="
                          << difference << "\n";
                return false;
            }
        }

        // A live parameter move must be a finite ramp, not a block-edge jump.
        Resochord smoothed;
        configureSingleComb(smoothed, 400.0f);
        smoothed.prepare(48000.0, 64);
        smoothed.setOutputPosition(1.0f);
        juce::AudioBuffer<float> oneSample(1, 1);
        juce::MidiBuffer midi;
        oneSample.clear();
        smoothed.process(oneSample, midi);
        const float outputAfterOne = ResochordTestAccess::outputPosition(smoothed, 0);
        if (!(outputAfterOne > 0.0f && outputAfterOne < 1.0f))
        {
            std::cerr << "Pickup position automation was not smoothed. output="
                      << outputAfterOne << "\n";
            return false;
        }

        return true;
    }

    bool testSoftnessBlend()
    {
        auto renderAt = [](float softness)
        {
            Resochord resochord;
            configureSingleComb(resochord, 400.0f);
            resochord.setSoftness(softness);
            resochord.prepare(48000.0, 61);
            return renderImpulse(resochord, 8192, 61);
        };

        // Softness 0 is the bit-exact legacy voice: an untouched engine with
        // the same configuration must render identically.
        Resochord untouched;
        configureSingleComb(untouched, 400.0f);
        untouched.prepare(48000.0, 61);
        const auto legacy = renderImpulse(untouched, 8192, 61);
        const auto rest = renderAt(0.0f);
        if (differenceRms(legacy, rest) != 0.0)
        {
            std::cerr << "Softness 0 is not bit-exact legacy. rms="
                      << differenceRms(legacy, rest) << "\n";
            return false;
        }

        const auto soft = renderAt(1.0f);
        const auto middle = renderAt(0.5f);
        const double legacyToSoft = differenceRms(legacy, soft);
        const double legacyToMiddle = differenceRms(legacy, middle);
        if (!std::isfinite(legacyToSoft) || legacyToSoft <= 1.0e-4
            || !std::isfinite(legacyToMiddle) || legacyToMiddle <= 1.0e-4)
        {
            std::cerr << "Softness did not change the render. full=" << legacyToSoft
                      << " half=" << legacyToMiddle << "\n";
            return false;
        }

        // Every stage of the blend stays finite and bounded.
        for (float sample : soft)
        {
            if (!std::isfinite(sample) || std::fabs(sample) > 4.0f)
            {
                std::cerr << "Softness 1 render left the bounded range.\n";
                return false;
            }
        }

        // A live move must be a finite ramp, not a block-edge jump.
        Resochord smoothed;
        configureSingleComb(smoothed, 400.0f);
        smoothed.prepare(48000.0, 64);
        smoothed.setSoftness(1.0f);
        juce::AudioBuffer<float> oneSample(1, 1);
        juce::MidiBuffer midi;
        oneSample.clear();
        smoothed.process(oneSample, midi);
        const float mixAfterOne = ResochordTestAccess::softnessMix(smoothed);
        if (!(mixAfterOne > 0.0f && mixAfterOne < 1.0f)
            || ResochordTestAccess::softnessTarget(smoothed) != 1.0f)
        {
            std::cerr << "Softness automation was not smoothed. mix="
                      << mixAfterOne << "\n";
            return false;
        }

        // Extreme blend: a linear loop at near-full feedback stays bounded.
        Resochord hot;
        configureSingleComb(hot, 220.0f);
        hot.setCombFeedback(0, 0.99f);
        hot.setSoftness(1.0f);
        hot.prepare(48000.0, 64);
        for (float sample : renderImpulse(hot, 16384, 64))
        {
            if (!std::isfinite(sample) || std::fabs(sample) > 8.0f)
            {
                std::cerr << "Softness 1 with 0.99 feedback left the bounded range.\n";
                return false;
            }
        }

        return true;
    }

    bool testSampleRateAwareTwentyHzCapacity()
    {
        for (double sampleRate : {44100.0, 48000.0, 96000.0, 192000.0})
        {
            Resochord resochord;
            configureSingleComb(resochord, 20.0f);
            resochord.prepare(sampleRate, 127);

            const int expectedDelay = static_cast<int>(std::ceil(sampleRate / 20.0));
            const int expectedCapacity = expectedDelay + 4;
            if (ResochordTestAccess::allocatedDelaySamples(resochord) != expectedCapacity
                || ResochordTestAccess::delayBufferSize(resochord, 0) != (size_t) expectedCapacity
                || !approximatelyEqual(ResochordTestAccess::delaySamples(resochord, 0),
                                       (float) expectedDelay, 1.0e-6f))
            {
                std::cerr << "20 Hz delay capacity failed at " << sampleRate
                          << " Hz. capacity="
                          << ResochordTestAccess::allocatedDelaySamples(resochord)
                          << " delay=" << ResochordTestAccess::delaySamples(resochord, 0)
                          << "\n";
                return false;
            }

            const auto impulse = renderImpulse(resochord, expectedDelay + 32, 127);
            float echoPeak = 0.0f;
            for (int sample = std::max(1, expectedDelay - 2);
                 sample <= std::min((int) impulse.size() - 1, expectedDelay + 2);
                 ++sample)
            {
                echoPeak = std::max(echoPeak, std::fabs(impulse[(size_t) sample]));
            }
            if (!std::isfinite(echoPeak) || echoPeak < 0.05f)
            {
                std::cerr << "20 Hz impulse did not return at the requested delay at "
                          << sampleRate << " Hz. peak=" << echoPeak << "\n";
                return false;
            }
        }

        return true;
    }

    bool testDetuneDoesNotAccumulate()
    {
        constexpr float baseHz = 440.0f;
        constexpr float detuneCents = 23.0f;
        const float expectedEffective = baseHz * std::pow(2.0f, detuneCents / 1200.0f);

        Resochord resochord;
        configureSingleComb(resochord, baseHz);
        resochord.setDetune(0, detuneCents);
        resochord.prepare(48000.0, 64);

        juce::AudioBuffer<float> block(1, 64);
        juce::MidiBuffer midi;
        for (int iteration = 0; iteration < 1000; ++iteration)
        {
            resochord.setDetune(0, detuneCents);
            block.clear();
            resochord.process(block, midi);
        }

        const float actualBase = ResochordTestAccess::baseFrequency(resochord, 0);
        const float actualEffective = ResochordTestAccess::effectiveFrequency(resochord, 0);
        if (!approximatelyEqual(actualBase, baseHz, 1.0e-7f)
            || !approximatelyEqual(actualEffective, expectedEffective, 1.0e-6f))
        {
            std::cerr << "Detune accumulated. base=" << actualBase
                      << " effective=" << actualEffective
                      << " expected=" << expectedEffective << "\n";
            return false;
        }

        return true;
    }

    bool testT60Calibration()
    {
        Resochord resochord;
        configureSingleComb(resochord, 100.0f);
        resochord.setCombDecayTime(0, 2.0f);
        resochord.prepare(48000.0, 64);

        const float expectedAt100Hz = std::pow(10.0f, -3.0f / (2.0f * 100.0f));
        if (!approximatelyEqual(ResochordTestAccess::targetT60(resochord, 0), 2.0f, 1.0e-6f)
            || !approximatelyEqual(ResochordTestAccess::feedbackGain(resochord, 0),
                                   expectedAt100Hz, 2.0e-5f))
        {
            std::cerr << "Explicit T60 calibration failed. t60="
                      << ResochordTestAccess::targetT60(resochord, 0)
                      << " gain=" << ResochordTestAccess::feedbackGain(resochord, 0)
                      << "\n";
            return false;
        }

        resochord.setCombFrequency(0, 200.0f);
        juce::AudioBuffer<float> block(1, 64);
        juce::MidiBuffer midi;
        for (int blockIndex = 0; blockIndex < 16; ++blockIndex)
        {
            block.clear();
            resochord.process(block, midi);
        }

        const float expectedAt200Hz = std::pow(10.0f, -3.0f / (2.0f * 200.0f));
        if (!approximatelyEqual(ResochordTestAccess::targetT60(resochord, 0), 2.0f, 1.0e-6f)
            || !approximatelyEqual(ResochordTestAccess::feedbackGain(resochord, 0),
                                   expectedAt200Hz, 2.0e-4f))
        {
            std::cerr << "T60 changed after pitch jump. t60="
                      << ResochordTestAccess::targetT60(resochord, 0)
                      << " gain=" << ResochordTestAccess::feedbackGain(resochord, 0)
                      << " expectedGain=" << expectedAt200Hz << "\n";
            return false;
        }

        // The old coefficient setter is called every block by APVTS sync.  An
        // unchanged value must not silently recalibrate T60 at the new pitch.
        Resochord legacy;
        configureSingleComb(legacy, 100.0f);
        legacy.prepare(48000.0, 64);
        const float legacyT60 = ResochordTestAccess::targetT60(legacy, 0);
        legacy.setCombFrequency(0, 200.0f);
        for (int blockIndex = 0; blockIndex < 16; ++blockIndex)
        {
            legacy.setCombFeedback(0, 0.8f);
            block.clear();
            legacy.process(block, midi);
        }
        const float expectedLegacyGain = std::pow(10.0f, -3.0f / (legacyT60 * 200.0f));
        if (!approximatelyEqual(ResochordTestAccess::targetT60(legacy, 0), legacyT60, 1.0e-6f)
            || !approximatelyEqual(ResochordTestAccess::feedbackGain(legacy, 0),
                                   expectedLegacyGain, 2.0e-4f))
        {
            std::cerr << "Legacy feedback setter recalibrated during repeated sync. t60="
                      << ResochordTestAccess::targetT60(legacy, 0)
                      << " expectedT60=" << legacyT60 << "\n";
            return false;
        }

        return true;
    }

    bool testSmallPitchMoveUsesLogSmoothing()
    {
        Resochord resochord;
        configureSingleComb(resochord, 440.0f);
        resochord.prepare(48000.0, 64);

        const float oldDelay = ResochordTestAccess::delaySamples(resochord, 0);
        const float targetDelay = 48000.0f / 441.0f;
        resochord.setCombFrequency(0, 441.0f); // far below the 0.75 st jump threshold

        juce::AudioBuffer<float> oneSample(1, 1);
        juce::MidiBuffer midi;
        oneSample.clear();
        resochord.process(oneSample, midi);

        const float smoothedDelay = ResochordTestAccess::delaySamples(resochord, 0);
        if (ResochordTestAccess::pitchCrossfadeActive(resochord, 0)
            || !(smoothedDelay < oldDelay && smoothedDelay > targetDelay))
        {
            std::cerr << "Small pitch move did not use log smoothing. old=" << oldDelay
                      << " smoothed=" << smoothedDelay << " target=" << targetDelay << "\n";
            return false;
        }

        return true;
    }

    bool testRapidPitchChangesStayFinite()
    {
        Resochord resochord;
        resochord.setActiveCombCount(Resochord::MAX_COMBS);
        resochord.setDryWet(1.0f);
        resochord.setCrossFeedback(0.05f);
        resochord.setStrike(1.0f);
        for (int comb = 0; comb < Resochord::MAX_COMBS; ++comb)
        {
            resochord.setCombEnabled(comb, true);
            resochord.setCombFrequency(comb, 110.0f * (float) (comb + 1));
            resochord.setCombFeedback(comb, 0.99f);
            resochord.setCombDamping(comb, 18000.0f);
            resochord.setCombLevel(comb, 1.0f);
        }
        resochord.prepare(48000.0, 64);

        juce::AudioBuffer<float> block(2, 64);
        juce::MidiBuffer midi;
        uint32_t noiseState = 0x12345678u;
        bool observedDualHeadTransition = false;
        float maximumMagnitude = 0.0f;

        for (int blockIndex = 0; blockIndex < 500; ++blockIndex)
        {
            for (int comb = 0; comb < Resochord::MAX_COMBS; ++comb)
            {
                const float low = 20.0f + 7.0f * (float) comb;
                const float high = 10000.0f / (1.0f + 0.12f * (float) comb);
                resochord.setCombFrequency(comb, (blockIndex & 1) == 0 ? low : high);
                resochord.setDetune(comb, (blockIndex % 3 == 0) ? 50.0f : -50.0f);
            }

            for (int sample = 0; sample < block.getNumSamples(); ++sample)
            {
                noiseState = noiseState * 1664525u + 1013904223u;
                const float noise = ((float) ((noiseState >> 8) & 0xffffu) / 32768.0f - 1.0f)
                    * 0.15f;
                const float impulse = (blockIndex % 17 == 0 && sample == 0) ? 0.8f : 0.0f;
                block.setSample(0, sample, noise + impulse);
                block.setSample(1, sample, noise * -0.91f + impulse);
            }

            midi.clear();
            resochord.process(block, midi);
            observedDualHeadTransition = observedDualHeadTransition
                || ResochordTestAccess::pitchCrossfadeActive(resochord, 0);

            for (int channel = 0; channel < block.getNumChannels(); ++channel)
            {
                for (int sample = 0; sample < block.getNumSamples(); ++sample)
                {
                    const float value = block.getSample(channel, sample);
                    if (!std::isfinite(value))
                    {
                        std::cerr << "Rapid pitch change produced a non-finite sample.\n";
                        return false;
                    }
                    maximumMagnitude = std::max(maximumMagnitude, std::fabs(value));
                }
            }
        }

        if (!observedDualHeadTransition || !std::isfinite(maximumMagnitude)
            || maximumMagnitude > 2.0f)
        {
            std::cerr << "Rapid pitch transition safety failed. dualHead="
                      << observedDualHeadTransition << " peak=" << maximumMagnitude << "\n";
            return false;
        }

        return true;
    }

    bool testMaximumFeedbackMatrixStaysBounded()
    {
        Resochord resochord;
        resochord.setActiveCombCount(Resochord::MAX_COMBS);
        resochord.setDryWet(1.0f);
        // Deliberately request more cross feedback than the stable matrix can
        // accept. The DSP must cap the feedback row sum, not grow until Inf.
        resochord.setCrossFeedback(1.0f);
        if (!approximatelyEqual(
                ResochordTestAccess::crossFeedback(resochord), 0.10f, 1.0e-7f))
        {
            std::cerr << "Resochord did not accept the documented 10% cross-feedback. value="
                      << ResochordTestAccess::crossFeedback(resochord) << "\n";
            return false;
        }
        for (int comb = 0; comb < Resochord::MAX_COMBS; ++comb)
        {
            resochord.setCombEnabled(comb, true);
            resochord.setCombFrequency(comb, 55.0f * std::pow(2.0f, (float) comb / 3.0f));
            resochord.setCombFeedback(comb, 0.94f);
            resochord.setCombDamping(comb, 20000.0f);
            resochord.setCombLevel(comb, 1.0f);
        }
        resochord.prepare(192000.0, 73);

        juce::AudioBuffer<float> block(2, 73);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        double lateEnergy = 0.0;
        for (int blockIndex = 0; blockIndex < 60000; ++blockIndex)
        {
            block.clear();
            if (blockIndex == 0)
            {
                block.setSample(0, 0, 1.0f);
                block.setSample(1, 0, -1.0f);
            }

            resochord.process(block, midi);
            for (int channel = 0; channel < block.getNumChannels(); ++channel)
            {
                for (int sample = 0; sample < block.getNumSamples(); ++sample)
                {
                    const float value = block.getSample(channel, sample);
                    if (!std::isfinite(value))
                    {
                        std::cerr << "Feedback matrix produced non-finite output at block "
                                  << blockIndex << "\n";
                        return false;
                    }
                    peak = std::max(peak, std::abs(value));
                    if (blockIndex >= 55000)
                        lateEnergy += (double) value * (double) value;
                }
            }
        }

        if (peak > 2.0f || !std::isfinite(lateEnergy) || lateEnergy > 1.0e-3)
        {
            std::cerr << "Feedback matrix failed bounded-decay test. peak=" << peak
                      << " lateEnergy=" << lateEnergy << "\n";
            return false;
        }
        return true;
    }

    bool testMidiAllUsesLatestNotePriority()
    {
        Resochord resochord;
        resochord.setActiveCombCount(3);
        for (int comb = 0; comb < Resochord::MAX_COMBS; ++comb)
            resochord.setCombEnabled(comb, comb < 3);
        resochord.setScaleMode(Resochord::ScaleMode::MIDIAll);
        resochord.setScaleType(ScaleQuantizer::ScaleType::Chromatic);
        resochord.prepare(48000.0, 16);

        auto processMessages = [&resochord](std::initializer_list<juce::MidiMessage> messages)
        {
            juce::AudioBuffer<float> block(1, 16);
            juce::MidiBuffer midi;
            block.clear();
            int offset = 0;
            for (const auto& message : messages)
                midi.addEvent(message, offset++);
            resochord.process(block, midi);
        };

        auto expectNotes = [&resochord](std::initializer_list<int> expected,
                                        const char* stage)
        {
            int comb = 0;
            for (int note : expected)
            {
                const int actual = ResochordTestAccess::midiNote(resochord, comb);
                if (actual != note)
                {
                    std::cerr << "MIDI latest-note priority failed at " << stage
                              << " comb=" << comb << " expected=" << note
                              << " actual=" << actual << "\n";
                    return false;
                }
                ++comb;
            }
            return true;
        };

        processMessages({
            juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100),
            juce::MidiMessage::noteOn(1, 64, (juce::uint8) 100),
            juce::MidiMessage::noteOn(1, 67, (juce::uint8) 100)
        });
        if (!expectNotes({60, 64, 67}, "initial triad"))
            return false;

        // The fourth key displaces the oldest voice, not the lowest/highest
        // key by pitch.  The retained voices stay in note-on order.
        processMessages({juce::MidiMessage::noteOn(1, 71, (juce::uint8) 100)});
        if (!expectNotes({64, 67, 71}, "fourth note"))
            return false;

        // Releasing the newest key must restore the older still-held C.
        processMessages({juce::MidiMessage::noteOff(1, 71)});
        if (!expectNotes({60, 64, 67}, "note-off fallback"))
            return false;

        // Retriggering an already-held key moves it to latest priority.
        processMessages({juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100)});
        if (!expectNotes({64, 67, 60}, "held-note retrigger")
            || ResochordTestAccess::heldMidiNoteCount(resochord) != 3)
        {
            std::cerr << "MIDI held-note order/count was not stable after retrigger. count="
                      << ResochordTestAccess::heldMidiNoteCount(resochord) << "\n";
            return false;
        }

        // With one voice released, the first two combs follow the remaining
        // chronological order while the third is allowed to keep its tail.
        processMessages({juce::MidiMessage::noteOff(1, 67)});
        return expectNotes({64, 60}, "release ordering")
            && ResochordTestAccess::heldMidiNoteCount(resochord) == 2;
    }

    bool testMidiEventsRespectSampleOffset()
    {
        constexpr int samples = 1024;
        constexpr int eventOffset = 117;

        auto configure = [=](Resochord& resochord)
        {
            configureSingleComb(resochord, 110.0f);
            resochord.setScaleMode(Resochord::ScaleMode::MIDI);
            resochord.setScaleType(ScaleQuantizer::ScaleType::Chromatic);
            resochord.setStrike(0.0f);
            resochord.prepare(48000.0, samples);
        };

        Resochord reference;
        Resochord delayedEvent;
        configure(reference);
        configure(delayedEvent);

        juce::AudioBuffer<float> referenceBlock(1, samples);
        juce::AudioBuffer<float> delayedBlock(1, samples);
        for (int sample = 0; sample < samples; ++sample)
        {
            const float value = 0.2f * std::sin(
                juce::MathConstants<float>::twoPi * 173.0f
                * (float) sample / 48000.0f);
            referenceBlock.setSample(0, sample, value);
            delayedBlock.setSample(0, sample, value);
        }

        juce::MidiBuffer noMidi;
        juce::MidiBuffer delayedMidi;
        delayedMidi.addEvent(
            juce::MidiMessage::noteOn(1, 84, (juce::uint8) 127), eventOffset);
        reference.process(referenceBlock, noMidi);
        delayedEvent.process(delayedBlock, delayedMidi);

        float maxPrefixDifference = 0.0f;
        double suffixDifferenceEnergy = 0.0;
        for (int sample = 0; sample < samples; ++sample)
        {
            const float difference = std::fabs(
                referenceBlock.getSample(0, sample)
                - delayedBlock.getSample(0, sample));
            if (sample < eventOffset)
                maxPrefixDifference = std::max(maxPrefixDifference, difference);
            else
                suffixDifferenceEnergy += (double) difference * difference;
        }

        const double suffixDifferenceRms = std::sqrt(
            suffixDifferenceEnergy / (double) (samples - eventOffset));
        if (maxPrefixDifference > 1.0e-8f
            || !std::isfinite(suffixDifferenceRms)
            || suffixDifferenceRms <= 1.0e-5)
        {
            std::cerr << "MIDI sample-offset test failed. prefix="
                      << maxPrefixDifference << " suffixRms="
                      << suffixDifferenceRms << "\n";
            return false;
        }
        return true;
    }

    bool testProductCombModeSurface()
    {
        // The product contract exposes only modes which sustain a clear
        // pitched resonance.
        const int currentModeCount =
            static_cast<int>(Resochord::CombMode::NumModes);
        if (currentModeCount != 3)
        {
            std::cerr << "Resochord product comb-mode count failed. expected=3 actual="
                      << currentModeCount << "\n";
            return false;
        }

        constexpr std::array<Resochord::CombMode, 6> migrated {
            Resochord::CombMode::Harmonic,
            Resochord::CombMode::Negative,
            Resochord::CombMode::Harmonic,
            Resochord::CombMode::Dispersion,
            Resochord::CombMode::Dispersion,
            Resochord::CombMode::Dispersion
        };
        for (int legacy = 0; legacy < (int) migrated.size(); ++legacy)
        {
            if (Resochord::migrateLegacyCombModeIndex(legacy)
                != migrated[(size_t) legacy])
            {
                std::cerr << "Resochord legacy mode migration failed at index "
                          << legacy << "\n";
                return false;
            }
        }

        // Until the APVTS list is migrated, stale values 3..5 can still reach
        // the setter. They must resolve to a supported tonal mode.
        Resochord defensive;
        for (int stale : { 3, 4, 5, 99 })
        {
            defensive.setCombMode(static_cast<Resochord::CombMode>(stale));
            if (defensive.getCombMode() != Resochord::CombMode::Dispersion)
            {
                std::cerr << "Resochord stale mode sanitisation failed at index "
                          << stale << "\n";
                return false;
            }
        }

        for (int mode = 0; mode < currentModeCount; ++mode)
        {
            Resochord tonal;
            configureSingleComb(tonal, 240.0f);
            tonal.setCombMode(static_cast<Resochord::CombMode>(mode));
            tonal.prepare(48000.0, 73);
            tonal.setCombDecayTime(0, 0.8f);
            tonal.reset();
            const auto rendered = renderImpulse(tonal, 24000, 73);
            constexpr int delay = 200;
            double tailEnergy = 0.0;
            double delayedEnergy = 0.0;
            double correlation = 0.0;
            for (int sample = 2400; sample < (int) rendered.size(); ++sample)
            {
                const double current = rendered[(size_t) sample];
                const double delayed = rendered[(size_t) (sample - delay)];
                tailEnergy += current * current;
                delayedEnergy += delayed * delayed;
                correlation += current * delayed;
            }
            const double normalisedCorrelation = std::fabs(correlation)
                / std::sqrt(std::max(1.0e-30, tailEnergy * delayedEnergy));
            if (!std::isfinite(normalisedCorrelation)
                || tailEnergy <= 1.0e-10 || normalisedCorrelation < 0.15)
            {
                std::cerr << "Resochord retained mode is not a sustained pitched comb. mode="
                          << mode << " energy=" << tailEnergy
                          << " periodCorrelation=" << normalisedCorrelation << "\n";
                return false;
            }
        }
        return true;
    }
}

int main()
{
    if (!testPitchSmootherStalledWork()) return 12;
    if (!testCachedCoefficientsAndInterpolation())
        return 11;
    if (!testContinuousOutputPositions())
        return 1;
    if (!testSoftnessBlend())
        return 13;
    if (!testSampleRateAwareTwentyHzCapacity())
        return 2;
    if (!testDetuneDoesNotAccumulate())
        return 3;
    if (!testT60Calibration())
        return 4;
    if (!testSmallPitchMoveUsesLogSmoothing())
        return 5;
    if (!testRapidPitchChangesStayFinite())
        return 6;
    if (!testMaximumFeedbackMatrixStaysBounded())
        return 7;
    if (!testMidiAllUsesLatestNotePriority())
        return 8;
    if (!testMidiEventsRespectSampleOffset())
        return 9;
    if (!testProductCombModeSurface())
        return 10;

    std::cout << "Resochord smoke passed: continuous smoothed output positions, "
                 "bit-exact Softness-0 legacy with bounded finite blends, "
                 "20 Hz at 44.1/48/96/192 kHz, "
                 "stable detune, calibrated T60, finite rapid pitch changes, and "
                 "bounded 10% cross-feedback with sample-accurate latest-note MIDI; "
                 "three tonal product modes with legacy-state migration.\n";
    return 0;
}
