#include "dsp/ModalSynth.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <cmath>
#include <stdexcept>

namespace
{
constexpr int modeCount = 4;

juce::var object()
{
    return juce::var(new juce::DynamicObject());
}

void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void writeWave(const juce::File& path, const juce::AudioBuffer<float>& buffer, int rate)
{
    std::unique_ptr<juce::OutputStream> stream = path.createOutputStream();
    juce::WavAudioFormat format;
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(1)
        .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer = format.createWriterFor(stream, options);
    require(writer && writer->writeFromAudioSampleBuffer(buffer, 0, buffer.getNumSamples()),
            "could not write modal position WAV");
}

float modeShape(int index, float x)
{
    return std::sin(juce::MathConstants<float>::pi * static_cast<float>(index + 1) * x);
}
}

struct ModalPositionCalibration
{
    using Bank = std::array<ModalSynth::Mode, modeCount>;
    using Gains = std::array<float, modeCount>;

    static void prepare(ModalSynth& body, const juce::var& plan, int rate, int blockSize)
    {
        body.setSubMode(0);
        body.setFrequency(static_cast<float>(plan["base_hz"]));
        body.setShape(static_cast<float>(ModalSynth::Shape::Pipe));
        body.setMaterial(static_cast<float>(ModalSynth::Material::Metal));
        body.setDecay(static_cast<float>(plan["modal_decay"]));
        body.setBrightness(1.0f);
        body.setSpread(1.0f);
        body.setStretch(0.25f);
        body.setInharmonicity(0.0f);
        body.setTension(0.0f);
        body.setDecayEnvelope(0.0f);
        body.setVelocityToBrightness(0.0f);
        body.setNumModes(modeCount);
        body.setDryWet(1.0f);
        body.prepare(rate, blockSize);
    }

    static Bank antinodes(ModalSynth& body)
    {
        Bank bank;
        for (int i = 0; i < modeCount; ++i)
        {
            body.setExcitationPosition(0.5f / static_cast<float>(i + 1));
            body.recalculateCoefficients();
            bank[static_cast<size_t>(i)] = body.modes[static_cast<size_t>(i)];
        }
        return bank;
    }

    static juce::var coefficients(const Bank& bank)
    {
        juce::Array<juce::var> modes;
        for (const auto& mode : bank)
        {
            auto row = object();
            auto* data = row.getDynamicObject();
            data->setProperty("nominal_hz", mode.frequency);
            data->setProperty("q", mode.q);
            data->setProperty("b0", mode.b0);
            data->setProperty("b1", mode.b1);
            data->setProperty("b2", mode.b2);
            data->setProperty("a1", mode.a1);
            data->setProperty("a2", mode.a2);
            modes.add(row);
        }
        return juce::var(modes);
    }

    static juce::var render(const juce::File& out, const juce::var& plan, const juce::var& spec,
                            const Bank& bank, int rate, int blockSize, bool alternate)
    {
        ModalSynth body;
        prepare(body, plan, rate, blockSize);
        const float excitation = static_cast<float>(spec["excitation"]);
        const float pickup = static_cast<float>(spec["pickup"]);
        body.setExcitationPosition(excitation);
        body.setListeningPosition(pickup);

        juce::MidiBuffer midi;
        juce::AudioBuffer<float> block(1, blockSize);
        for (int remaining = juce::roundToInt(rate * static_cast<double>(plan["pre_roll_s"]));
             remaining > 0;)
        {
            const int count = std::min(blockSize, remaining);
            block.setSize(1, count, false, false, true);
            block.clear();
            body.process(block, midi);
            remaining -= count;
        }

        juce::Array<juce::var> startGains;
        const bool pickupMoves = spec.hasProperty("pickup_after");
        const bool excitationMoves = spec.hasProperty("excitation_after");
        Gains signedForce, signedPickup, targetPickup;
        for (int i = 0; i < modeCount; ++i)
        {
            startGains.add(body.modes[static_cast<size_t>(i)].smoothedListenGain);
            const size_t index = static_cast<size_t>(i);
            signedForce[index] = modeShape(i, excitation);
            signedPickup[index] = modeShape(i, pickup);
            targetPickup[index] = pickupMoves ? modeShape(i, static_cast<float>(spec["pickup_after"]))
                                               : signedPickup[index];
        }

        const bool hasEvent = pickupMoves || excitationMoves;
        const int event = juce::roundToInt(rate * static_cast<double>(plan["event_s"]));
        const int length = juce::roundToInt(rate * static_cast<double>(plan["duration_s"]));
        const float impulse = static_cast<float>(plan["impulse"]);
        juce::AudioBuffer<float> product(1, length), signedAudio(1, length);
        Bank signedModes = bank;
        for (int start = 0; start < length;)
        {
            if (hasEvent && start == event)
            {
                if (pickupMoves) body.setListeningPosition(static_cast<float>(spec["pickup_after"]));
                if (excitationMoves) body.setExcitationPosition(static_cast<float>(spec["excitation_after"]));
            }
            const int boundary = hasEvent && start < event ? event : length;
            const int count = std::min(blockSize, boundary - start);
            block.setSize(1, count, false, false, true);
            block.clear();
            if (start == 0) block.setSample(0, 0, impulse);
            body.process(block, midi);
            product.copyFrom(0, start, block, 0, 0, count);

            for (int i = 0; i < modeCount; ++i)
            {
                const auto& actual = body.modes[static_cast<size_t>(i)];
                const auto& reference = bank[static_cast<size_t>(i)];
                require(actual.a1 == reference.a1 && actual.a2 == reference.a2,
                        "changing position moved a resonator pole");
            }
            start += count;
        }

        for (int sample = 0; sample < length; ++sample)
        {
            float sum = 0.0f;
            for (int i = 0; i < modeCount; ++i)
            {
                const size_t index = static_cast<size_t>(i);
                if (pickupMoves && sample >= event)
                    signedPickup[index] += body.listenSmoothCoeff * (targetPickup[index] - signedPickup[index]);
                // With one impulse and static excitation, linearity permits applying
                // the strike gain at readout. Both swapped positions then use the
                // same float trajectory, avoiding input-dependent rounding residuals.
                const float input = sample == 0 ? impulse : 0.0f;
                const float response = body.processSample(signedModes[index], 0, input);
                sum += response * (signedForce[index] * signedPickup[index]);
            }
            signedAudio.setSample(0, sample, sum * body.outputGain);
        }

        const auto id = spec["id"].toString() + (alternate ? "-alt" : "");
        writeWave(out.getChildFile(id + "-legacy.wav"), product, rate);
        writeWave(out.getChildFile(id + "-signed.wav"), signedAudio, rate);
        auto row = object();
        row.getDynamicObject()->setProperty("id", id);
        row.getDynamicObject()->setProperty("start_pickup_gains", startGains);
        return row;
    }

    static juce::var renderRate(const juce::File& root, const juce::var& plan, int rate)
    {
        const int block = static_cast<int>(plan["block_size"]);
        ModalSynth body;
        prepare(body, plan, rate, block);
        const auto bank = antinodes(body);
        auto output = root.getChildFile(juce::String(rate));
        require(output.createDirectory().wasOk(), "could not create sample rate output directory");

        const auto* cases = plan["cases"].getArray();
        require(cases != nullptr && !cases->isEmpty(), "experiment has no cases");
        juce::Array<juce::var> results;
        for (const auto& spec : *cases)
        {
            const auto id = spec["id"].toString();
            require(id.isNotEmpty() && id.containsOnly("abcdefghijklmnopqrstuvwxyz_"), "invalid render ID");
            results.add(render(output, plan, spec, bank, rate, block, false));
            if (id == "move_pickup")
                results.add(render(output, plan, spec, bank, rate, static_cast<int>(plan["alternate_block_size"]), true));
        }

        auto row = object();
        auto* data = row.getDynamicObject();
        data->setProperty("rate", rate);
        data->setProperty("coefficients", coefficients(bank));
        data->setProperty("pickup_smooth_coeff", body.listenSmoothCoeff);
        data->setProperty("output_gain", body.outputGain);
        data->setProperty("renders", results);
        return row;
    }
};

int runModalPositionCalibration(const juce::File& manifest, const juce::File& output)
{
    juce::var plan;
    require(juce::JSON::parse(manifest.loadFileAsString(), plan).wasOk(), "invalid modal position manifest");
    const auto* rates = plan["sample_rates"].getArray();
    require(rates != nullptr && !rates->isEmpty() && static_cast<int>(plan["block_size"]) > 0
            && static_cast<int>(plan["alternate_block_size"]) > 0
            && static_cast<double>(plan["event_s"]) > 0
            && static_cast<double>(plan["event_s"]) < static_cast<double>(plan["duration_s"]),
            "invalid modal position settings");
    require(!output.exists() && output.createDirectory().wasOk(), "new modal position output directory required");

    juce::Array<juce::var> ratesRendered;
    for (const auto& entry : *rates)
    {
        const int rate = static_cast<int>(entry);
        require(rate >= 44100 && rate <= 192000, "sample rate outside experiment");
        ratesRendered.add(ModalPositionCalibration::renderRate(output, plan, rate));
    }
    auto data = object();
    data.getDynamicObject()->setProperty("plan", plan);
    data.getDynamicObject()->setProperty("rates", ratesRendered);
    require(output.getChildFile("renders.json").replaceWithText(
                juce::JSON::toString(data, juce::JSON::FormatOptions{}.withMaxDecimalPlaces(17))),
            "could not write modal position metadata");
    return 0;
}
