#include "dsp/ModalSynth.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlockSize = 256;
constexpr int kModeCount = 16;

[[noreturn]] void fail(const std::string& message)
{
    std::cerr << "FAIL: " << message << '\n';
    std::exit(EXIT_FAILURE);
}

void require(bool condition, const std::string& message)
{
    if (!condition)
        fail(message);
}

void configureModal(ModalSynth& synth, float shape, float material,
                    int scaleMode = 0)
{
    synth.prepare(kSampleRate, kBlockSize);
    synth.setSubMode(0);
    synth.setFrequency(233.08188f); // Deliberately between C-major notes.
    synth.setDecay(1.25f);
    synth.setShape(shape);
    synth.setMaterial(material);
    synth.setBrightness(1.0f);
    synth.setSpread(1.0f);
    synth.setNumModes(kModeCount);
    synth.setDryWet(1.0f);
    synth.setDecayEnvelope(0.0f);
    synth.setInharmonicity(0.0f);
    synth.setExcitationPosition(0.37f);
    synth.setListeningPosition(0.43f);
    synth.setScaleRoot(0);
    synth.setScaleType(static_cast<int>(ScaleQuantizer::ScaleType::Major));
    synth.setScaleMode(scaleMode);
    synth.setVelocityToBrightness(0.0f);
    synth.setExciterEnabled(false);
    synth.setHarmonicEnhance(0.0f);
    synth.setExcitationFilterMode(0);
    synth.setFreeze(false);
}

void processSilentBlock(ModalSynth& synth)
{
    juce::AudioBuffer<float> buffer(2, kBlockSize);
    buffer.clear();
    juce::MidiBuffer midi;
    synth.process(buffer, midi);
}

std::vector<float> publishedFrequencies(float shape, int scaleMode = 0)
{
    ModalSynth synth;
    configureModal(synth, shape, 0.0f, scaleMode);
    processSilentBlock(synth);

    const int count = synth.getPublishedResonanceCount();
    require(count == kModeCount, "Modal mode did not publish all active resonances");

    std::vector<float> result(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
        result[static_cast<size_t>(i)] = synth.getPublishedResonanceFrequencyHz(i);
    return result;
}

std::vector<float> renderModal(float shape, float material, int totalSamples = 4096)
{
    ModalSynth synth;
    configureModal(synth, shape, material);

    std::vector<float> output(static_cast<size_t>(totalSamples), 0.0f);
    juce::MidiBuffer midi;
    int rendered = 0;
    while (rendered < totalSamples)
    {
        const int blockSamples = std::min(kBlockSize, totalSamples - rendered);
        juce::AudioBuffer<float> block(2, blockSamples);
        block.clear();
        if (rendered == 0)
        {
            block.setSample(0, 0, 1.0f);
            block.setSample(1, 0, 1.0f);
        }

        synth.process(block, midi);
        for (int sample = 0; sample < blockSamples; ++sample)
            output[static_cast<size_t>(rendered + sample)] = block.getSample(0, sample);
        rendered += blockSamples;
    }
    return output;
}

double rmsDifference(const std::vector<float>& a, const std::vector<float>& b)
{
    require(a.size() == b.size(), "RMS vectors have different lengths");
    double sum = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        const double difference = static_cast<double>(a[i]) - static_cast<double>(b[i]);
        sum += difference * difference;
    }
    return std::sqrt(sum / static_cast<double>(std::max<size_t>(1, a.size())));
}

double signalRms(const std::vector<float>& signal)
{
    double sum = 0.0;
    for (float sample : signal)
    {
        require(std::isfinite(sample), "Render produced a non-finite sample");
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    }
    return std::sqrt(sum / static_cast<double>(std::max<size_t>(1, signal.size())));
}

void testShapeMorphIsContinuous()
{
    for (int shape = 0; shape < ModalSynth::NUM_SHAPES - 1; ++shape)
    {
        const auto lower = publishedFrequencies(static_cast<float>(shape));
        const auto midpoint = publishedFrequencies(static_cast<float>(shape) + 0.5f);
        const auto upper = publishedFrequencies(static_cast<float>(shape + 1));

        bool segmentActuallyChanges = false;
        for (int mode = 0; mode < kModeCount; ++mode)
        {
            // 0.6.4 起 Beam/Cantilever 用真实超声延拓替换旧的折叠堆叠：
            // 端点模态越过 0.49·Nyquist 时发布 0（物理静默），插值连续性
            // 只在两端点都存活的模态上有定义。
            const float lo = lower[static_cast<size_t>(mode)];
            const float up = upper[static_cast<size_t>(mode)];
            if (lo <= 0.0f || up <= 0.0f) continue;
            const float expected = 0.5f * (lo + up);
            const float actual = midpoint[static_cast<size_t>(mode)];
            require(std::abs(actual - expected) < 0.02f,
                    "Shape midpoint was quantized instead of interpolated at segment "
                    + std::to_string(shape) + ", mode " + std::to_string(mode));
            segmentActuallyChanges = segmentActuallyChanges
                || std::abs(up - lo) > 0.1f;
        }
        require(segmentActuallyChanges,
                "Adjacent Shape models unexpectedly produced identical resonance maps");
    }
}

void testMaterialMorphIsContinuous()
{
    for (int material = 0; material < ModalSynth::NUM_MATERIALS - 1; ++material)
    {
        const auto lower = renderModal(2.25f, static_cast<float>(material));
        const auto midpoint = renderModal(2.25f, static_cast<float>(material) + 0.5f);
        const auto upper = renderModal(2.25f, static_cast<float>(material + 1));

        std::vector<float> expected(midpoint.size(), 0.0f);
        for (size_t i = 0; i < expected.size(); ++i)
            expected[i] = 0.5f * (lower[i] + upper[i]);

        const double reference = std::max({ signalRms(lower), signalRms(upper), 1.0e-9 });
        require(rmsDifference(midpoint, expected) < reference * 2.0e-5,
                "Material midpoint was quantized instead of continuously interpolated at segment "
                + std::to_string(material));
        require(rmsDifference(lower, upper) > reference * 1.0e-3,
                "Adjacent Material models unexpectedly produced the same response");
    }
}

bool isCMajorFrequency(float frequency)
{
    static constexpr std::array<bool, 12> cMajor = {
        true, false, true, false, true, true,
        false, true, false, true, false, true
    };
    const float midi = ScaleQuantizer::freqToMidi(frequency);
    const int nearest = static_cast<int>(std::lround(midi));
    const int pitchClass = ((nearest % 12) + 12) % 12;
    return std::abs(midi - static_cast<float>(nearest)) < 1.0e-3f
        && cMajor[static_cast<size_t>(pitchClass)];
}

void testScaleAllQuantizesEveryModalFrequency()
{
    const auto rootOnly = publishedFrequencies(0.37f, 1);
    const auto scaleAll = publishedFrequencies(0.37f, 2);

    bool rootOnlyHasUnquantizedUpperMode = false;
    for (size_t i = 0; i < scaleAll.size(); ++i)
    {
        require(isCMajorFrequency(scaleAll[i]),
                "Scale All left modal frequency " + std::to_string(i)
                + " outside C major");
        if (i > 0 && !isCMajorFrequency(rootOnly[i]))
            rootOnlyHasUnquantizedUpperMode = true;
    }
    require(rootOnlyHasUnquantizedUpperMode,
            "Scale and Scale All behaved identically; upper-mode quantization is missing");
}

void testAllLegacySubModesProduceFiniteAudioAndPublishFrequencies()
{
    for (int subMode = 0; subMode < ModalSynth::NUM_SUB_MODES; ++subMode)
    {
        ModalSynth synth;
        configureModal(synth, 1.5f, 2.25f);
        synth.setSubMode(subMode);

        constexpr int totalSamples = 16384;
        double energy = 0.0;
        juce::MidiBuffer midi;
        for (int rendered = 0; rendered < totalSamples; rendered += kBlockSize)
        {
            juce::AudioBuffer<float> block(2, kBlockSize);
            block.clear();
            if (rendered == 0)
            {
                block.setSample(0, 0, 1.0f);
                block.setSample(1, 0, 1.0f);
            }
            synth.process(block, midi);
            for (int channel = 0; channel < block.getNumChannels(); ++channel)
                for (int sample = 0; sample < block.getNumSamples(); ++sample)
                {
                    const float value = block.getSample(channel, sample);
                    require(std::isfinite(value),
                            "Legacy submode produced non-finite output: "
                            + std::to_string(subMode));
                    energy += static_cast<double>(value) * static_cast<double>(value);
                }
        }

        require(energy > 1.0e-12,
                "Legacy submode produced no measurable response: "
                + std::to_string(subMode));
        require(synth.getPublishedResonanceCount() > 0,
                "Legacy submode published no resonance frequencies");
        for (int i = 0; i < synth.getPublishedResonanceCount(); ++i)
        {
            const float frequency = synth.getPublishedResonanceFrequencyHz(i);
            require(std::isfinite(frequency) && frequency >= 20.0f,
                    "Legacy submode published an invalid resonance frequency");
        }
    }
}
}

void testHammerExciterIsPhysicalAndHardnessDependent()
{
    // Hertz hammer: note-on launches a mass; the contact-force pulse differs
    // from the legacy impulse, and hardness reshapes the contact time.
    auto renderExcited = [](float hammer, float hardness) {
        ModalSynth synth;
        configureModal(synth, 0.5f, 1.0f);
        synth.setExciterEnabled(true);
        synth.setHammer(hammer);
        synth.setHammerHardness(hardness);
        constexpr int totalSamples = 8192;
        std::vector<float> out(static_cast<size_t>(totalSamples));
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 0);
        int rendered = 0;
        for (int start = 0; start < totalSamples; start += kBlockSize)
        {
            juce::AudioBuffer<float> block(2, kBlockSize);
            block.clear();
            synth.process(block, midi);
            for (int ch = 0; ch < block.getNumChannels(); ++ch)
                for (int sample = 0; sample < block.getNumSamples(); ++sample)
                {
                    const float value = block.getSample(ch, sample);
                    require(std::isfinite(value), "hammer render non-finite");
                    if (ch == 0 && rendered + sample < totalSamples)
                        out[(size_t) (rendered + sample)] = value;
                }
            rendered += kBlockSize;
        }
        return out;
    };

    const auto pulse = renderExcited(0.0f, 0.5f);
    const auto soft = renderExcited(1.0f, 0.1f);
    const auto hard = renderExcited(1.0f, 0.9f);

    auto windowRms = [](const std::vector<float>& x, size_t a, size_t b) {
        double sum = 0.0;
        for (size_t i = a; i < b; ++i) sum += double(x[i]) * x[i];
        return std::sqrt(sum / double(b - a));
    };
    // Early (first 6 ms): the hammer contact force ramps with compression,
    // so it must NOT be bit-identical to the legacy impulse exciter.
    require(rmsDifference(soft, pulse) > 1.0e-6, "hammer exciter differs from legacy pulse");
    // Hardness changes the contact time: soft hammer pushes longer (more
    // low-order energy), hard hammer strikes shorter — the two differ.
    const double softEarly = windowRms(soft, 0, 288);
    const double hardEarly = windowRms(hard, 0, 288);
    const double softLate = windowRms(soft, 288, 1440);
    const double hardLate = windowRms(hard, 288, 1440);
    std::cout << "Hammer: soft early/late " << softEarly << "/" << softLate
              << ", hard early/late " << hardEarly << "/" << hardLate << "\n";
    require(std::fabs(softEarly - hardEarly) + std::fabs(softLate - hardLate) > 1.0e-6,
            "hammer hardness reshapes the excitation");
}

void testGridMembranePhysicalBehavior()
{
    // 2D FDTD membrane: wave propagation with damping, spatial strike point.
    auto renderGrid = [](float decay, float hitY) {
        ModalSynth synth;
        synth.prepare(kSampleRate, kBlockSize);
        synth.setSubMode(3);
        synth.setFrequency(220.0f);
        synth.setDecay(decay);
        synth.setMembraneHitY(hitY);
        synth.setInharmonicity(0.0f);
        synth.setDryWet(1.0f);
        constexpr int totalSamples = 24000;
        std::vector<float> out(static_cast<size_t>(totalSamples));
        juce::MidiBuffer midi;
        int rendered = 0;
        for (int start = 0; start < totalSamples; start += kBlockSize)
        {
            juce::AudioBuffer<float> block(2, kBlockSize);
            block.clear();
            if (start == 0)
            {
                block.setSample(0, 0, 0.9f);
                block.setSample(1, 0, 0.9f);
            }
            synth.process(block, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int sample = 0; sample < kBlockSize; ++sample)
                {
                    const float value = block.getSample(ch, sample);
                    require(std::isfinite(value), "grid membrane produced non-finite output");
                    if (ch == 0 && rendered + sample < totalSamples)
                        out[(size_t) (rendered + sample)] = value;
                }
            rendered += kBlockSize;
        }
        return out;
    };

    auto windowRms = [](const std::vector<float>& x, size_t a, size_t b) {
        double sum = 0.0;
        for (size_t i = a; i < b; ++i) sum += double(x[i]) * x[i];
        return std::sqrt(sum / double(b - a));
    };

    const auto shortDecay = renderGrid(0.3f, 0.5f);
    const auto longDecay = renderGrid(8.0f, 0.5f);
    // Early energy comparable; late energy differs hugely with the decay param.
    const double shortLate = windowRms(shortDecay, 9600, 24000);
    const double longLate = windowRms(longDecay, 9600, 24000);
    const double ratioDb = 20.0 * std::log10((longLate + 1.0e-9) / (shortLate + 1.0e-9));
    std::cout << "Grid membrane late-tail: decay0.3s=" << shortLate
              << " decay8s=" << longLate << " (" << ratioDb << " dB)\n";
    require(ratioDb > 6.0, "grid membrane decay parameter shapes the tail");

    // Strike position changes the excitation (different output).
    const auto edgeHit = renderGrid(8.0f, 0.15f);
    const double hitDifference = rmsDifference(longDecay, edgeHit);
    const double reference = std::max({ windowRms(longDecay, 0, 24000), 1.0e-9 });
    require(hitDifference > reference * 0.05, "grid strike position changes the response");

    // Published fundamental is sane.
    ModalSynth synth;
    synth.prepare(kSampleRate, kBlockSize);
    synth.setSubMode(3);
    synth.setFrequency(220.0f);
    processSilentBlock(synth);
    require(synth.getPublishedResonanceCount() == 1,
            "grid membrane publishes exactly the fundamental");
    const float published = synth.getPublishedResonanceFrequencyHz(0);
    require(published >= 100.0f && published <= 800.0f,
            "grid membrane published fundamental in a sane range");
}

void testGridNearLosslessSustainedDrive()
{
    for (float inharm : {0.0f, 1.0f})
    {
        ModalSynth synth;
        synth.prepare(kSampleRate, kBlockSize);
        synth.setSubMode(3);
        synth.setFrequency(233.08188f);
        synth.setDecay(10.0f);
        synth.setInharmonicity(inharm);
        synth.setMembraneHitY(0.5f);
        synth.setDryWet(1.0f);

        constexpr int totalSamples = 144000;  // 3 s of sustained resonant drive
        double lateSum = 0.0;
        juce::MidiBuffer midi;
        for (int start = 0; start < totalSamples; start += kBlockSize)
        {
            juce::AudioBuffer<float> block(2, kBlockSize);
            block.clear();
            for (int sample = 0; sample < kBlockSize; ++sample)
            {
                const float x = 0.5f * std::sin(juce::MathConstants<float>::twoPi
                    * 233.08188f * static_cast<float>(start + sample) / kSampleRate);
                block.setSample(0, sample, x);
                block.setSample(1, sample, x);
            }
            synth.process(block, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int sample = 0; sample < kBlockSize; ++sample)
                {
                    const float value = block.getSample(ch, sample);
                    require(std::isfinite(value),
                            "grid near-lossless drive produced non-finite output");
                    if (start >= totalSamples / 2 && ch == 0)
                        lateSum += double(value) * value;
                }
        }
        const double lateRms = std::sqrt(lateSum / (totalSamples / 2));
        std::cout << "Grid near-lossless drive (inharm=" << inharm << "): late RMS="
                  << lateRms << std::endl;
        require(lateRms < 12.0, "grid sustained-drive output regression limit");
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    testShapeMorphIsContinuous();
    testMaterialMorphIsContinuous();
    testScaleAllQuantizesEveryModalFrequency();
    testAllLegacySubModesProduceFiniteAudioAndPublishFrequencies();
    testHammerExciterIsPhysicalAndHardnessDependent();
    testGridMembranePhysicalBehavior();
    testGridNearLosslessSustainedDrive();

    std::cout << "Physical Resonator smoke passed: legacy ModalSynth routing, "
                 "continuous Shape/Material morphing, Scale All, and all submodes.\n";
    return EXIT_SUCCESS;
}
