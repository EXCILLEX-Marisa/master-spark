#include "renderer.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
#include <stdexcept>
#include <cmath>

namespace
{
void require(bool okay, const juce::String& message)
{
    if (!okay) throw std::runtime_error(message.toStdString());
}
juce::var readJson(const juce::File& file)
{
    require(file.existsAsFile(), "Missing manifest: " + file.getFullPathName());
    const auto value = juce::JSON::parse(file.loadFileAsString());
    require(value.isObject(), "Invalid JSON manifest");
    return value;
}
void saveJson(const juce::File& file, const juce::var& data)
{
    require(file.replaceWithText(juce::JSON::toString(data)), "Cannot write JSON");
}
juce::MemoryBlock productPreset(const juce::MemoryBlock& hostState)
{
    auto wrapper=juce::AudioProcessor::getXmlFromBinary(hostState.getData(),static_cast<int>(hostState.getSize()));
    require(wrapper && wrapper->hasTagName("VST3PluginState"),"Expected JUCE VST3 host state");
    const auto* child=wrapper->getChildByName("IComponent");
    juce::MemoryBlock component;
    require(child && component.fromBase64Encoding(child->getAllSubText()),"Cannot decode component state");
    auto sound=juce::AudioProcessor::getXmlFromBinary(component.getData(),static_cast<int>(component.getSize()));
    require(sound && sound->hasTagName("MiawyResonatorState"),"Component is not a product sound preset");
    if(auto* editor=sound->getChildByName("EDITOR_UI")) sound->removeChildElement(editor,true);
    juce::MemoryBlock result;
    juce::AudioProcessor::copyXmlToBinary(*sound,result);
    return result;
}
void apply(juce::AudioPluginInstance& plugin, const juce::var& settings, const juce::var& descriptors)
{
    if (!settings.isObject()) return;
    for (const auto& setting : settings.getDynamicObject()->getProperties())
    {
        bool found = false;
        for (const auto& descriptor : *descriptors.getArray())
        {
            if (descriptor["id"].toString() != setting.name.toString()) continue;
            const juce::NormalisableRange<float> range(static_cast<float>(descriptor["minimum"]),
                static_cast<float>(descriptor["maximum"]), static_cast<float>(descriptor["interval"]), static_cast<float>(descriptor["skew"]));
            for (auto* parameter : plugin.getParameters())
                if (parameter->getName(128) == descriptor["name"].toString())
                {
                    parameter->setValueNotifyingHost(range.convertTo0to1(range.snapToLegalValue(static_cast<float>(setting.value))));
                    found = true;
                    break;
                }
        }
        require(found, "Unknown parameter: " + setting.name.toString());
    }
}
float stimulus(const juce::String& kind, int sample, double rate, double duration, uint32_t& seed)
{
    seed = seed * 1664525u + 1013904223u;
    const float noise = static_cast<float>(static_cast<int32_t>(seed)) / 2147483648.0f;
    const double time = sample / rate;
    constexpr double twoPi = juce::MathConstants<double>::twoPi;
    if (kind == "impulse") return sample == 0 ? 0.05f : 0.0f;
    if (kind == "noise-hit") return 0.1f * noise * std::exp(-static_cast<float>(time) / .008f);
    if (kind == "soft-hit") return static_cast<float>(0.08 * std::sin(twoPi * 180 * time)
        * std::sin(juce::MathConstants<double>::pi * std::min(time / .04, 1.0)) * std::exp(-time / .025));
    if (kind == "white") return time < duration * .5 ? .03f * noise : 0;
    if (kind == "sweep")
    {
        const double length = duration * .6, exponent = std::log(1000.0);
        return time < length ? static_cast<float>(.03 * std::sin(twoPi * 20 * length / exponent * (std::exp(time / length * exponent) - 1))) : 0;
    }
    if (kind == "two-tone") return time < duration * .5 ? static_cast<float>(.025 * (std::sin(twoPi * 713 * time) + std::sin(twoPi * 997 * time))) : 0;
    if (kind == "strike-low-tone") return time < duration * .6 ? static_cast<float>(.1 * std::sin(twoPi * 55 * time)) : 0;
    if (kind == "strike-roll")
    {
        constexpr float levels[] {.1f, .06f, .09f, .04f, .08f, .05f};
        const int hit = static_cast<int>(time / .04);
        const double local = time - hit * .04;
        if (hit >= 6 || local >= .003) return 0;
        const double window = std::sin(juce::MathConstants<double>::pi * local / .003);
        return static_cast<float>(levels[hit] * std::sin(twoPi * 1500 * local) * window * window);
    }
    if (kind == "drums")
    {
        const double hitTime = std::fmod(time, .25);
        return time < duration * .5 ? static_cast<float>(.07 * std::sin(twoPi * 65 * hitTime) * std::exp(-hitTime / .045)
            + .025 * noise * std::exp(-hitTime / .008)) : 0;
    }
    if (kind == "pluck") return time < duration * .5 ? static_cast<float>(.05 * (std::sin(twoPi * 130.8128 * time)
        + .35 * std::sin(twoPi * 261.6256 * time)) * std::exp(-std::fmod(time, .5) / .1)) : 0;
    if (kind == "pad" || kind == "music")
        return time < duration * .6 ? static_cast<float>(.015 * (std::sin(twoPi * 130.8128 * time)
            + std::sin(twoPi * 164.8138 * time) + std::sin(twoPi * 195.9977 * time)) * std::min(time / .1, 1.0)) : 0;
    if (kind == "silence" || kind == "midi") return 0;
    throw std::runtime_error("Unknown stimulus");
}
void wav(const juce::File& path, const juce::AudioBuffer<float>& buffer, double rate)
{
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream = path.createOutputStream();
    require(stream != nullptr, "Cannot create WAV");
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(buffer.getNumChannels())
        .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer = format.createWriterFor(stream, options);
    require(writer != nullptr && writer->writeFromAudioSampleBuffer(buffer, 0, buffer.getNumSamples()), "Cannot write float WAV");
}
}

int runResonatorLab(const char* manifestPath, const char* outputPath)
{
    try
    {
        juce::ScopedJuceInitialiser_GUI gui;
        const auto config = readJson(juce::File(juce::String::fromUTF8(manifestPath)));
        const auto descriptors = config["descriptors"];
        require(descriptors.isArray() && config["jobs"].isArray(), "Missing jobs/descriptors");
        juce::File output(juce::String::fromUTF8(outputPath));
        require(!output.exists(), "Refusing to overwrite evidence directory");
        require(output.createDirectory().wasOk(), "Cannot create output directory");
        juce::VST3PluginFormat format;
        juce::OwnedArray<juce::PluginDescription> descriptions;
        format.findAllTypesForFile(descriptions, config["plugin"].toString());
        require(descriptions.size() == 1, "Expected exactly one plugin");
        juce::Array<juce::var> results;
        for (const auto& job : *config["jobs"].getArray())
        {
            const double rate = static_cast<double>(job["rate"]), duration = static_cast<double>(job["seconds"]);
            const int blockSize = static_cast<int>(job["block"]), capacity = static_cast<int>(job["prepare"]);
            const int length = static_cast<int>(std::round(rate * duration));
            require(rate >= 8000 && blockSize > 0 && capacity > 0 && length > 0, "Invalid render dimensions");
            const auto id = job["id"].toString();
            require(id.isNotEmpty() && id.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-"), "Unsafe job id");
            juce::String error;
            auto plugin = format.createInstanceFromDescription(*descriptions[0], rate, capacity, error);
            require(plugin != nullptr, error);
            apply(*plugin, job["parameters"], descriptors);
            plugin->setRateAndBufferSizeDetails(rate, capacity);
            plugin->prepareToPlay(rate, capacity);
            juce::AudioBuffer<float> audio(2, length), input(2, length), block(2, blockSize);
            uint32_t seed = static_cast<uint32_t>(static_cast<int>(job["seed"]));
            const float level = job.hasProperty("level") ? static_cast<float>(job["level"]) : 1.0f;
            for (int sample = 0; sample < length; ++sample)
            {
                const float value = level * stimulus(job["stimulus"].toString(), sample, rate, duration, seed);
                input.setSample(0, sample, value); input.setSample(1, sample, value);
            }
            if (job.hasProperty("rightDelaySamples") || job.hasProperty("rightGain"))
            {
                const int delay = static_cast<int>(job["rightDelaySamples"]);
                const float gain = job.hasProperty("rightGain") ? static_cast<float>(job["rightGain"]) : 1.0f;
                require(delay >= 0 && delay <= length && std::isfinite(gain), "Invalid stereo stimulus");
                for (int sample = 0; sample < length; ++sample)
                    input.setSample(1, sample, sample >= delay ? gain * input.getSample(0, sample - delay) : 0.0f);
            }
            // Apply after constructing the right channel so a manifest can
            // independently test R-only excitation without altering the DUT.
            if (job.hasProperty("leftGain"))
            {
                const float gain = static_cast<float>(job["leftGain"]);
                require(std::isfinite(gain), "Invalid left input gain");
                input.applyGain(0, 0, length, gain);
            }
            std::vector<double> timings;
            juce::Array<juce::var> actions;
            if (job["actions"].isArray()) actions = *job["actions"].getArray();
            int actionIndex = 0;
            bool bypassed = false;
            for (int start = 0; start < length;)
            {
                while (actionIndex < actions.size() && static_cast<int>(actions[actionIndex]["sample"]) == start)
                {
                    const auto action = actions[actionIndex++];
                    apply(*plugin, action["parameters"], descriptors);
                    if (static_cast<bool>(action["reset"])) plugin->reset();
                    if (static_cast<bool>(action["roundtrip"]))
                    {
                        juce::MemoryBlock state; plugin->getStateInformation(state);
                        plugin->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
                    }
                    if (action.hasProperty("bypass")) bypassed = static_cast<bool>(action["bypass"]);
                }
                int count = std::min(blockSize, length - start);
                if (actionIndex < actions.size()) count = std::min(count, static_cast<int>(actions[actionIndex]["sample"]) - start);
                require(count > 0, "Actions must be sorted by sample");
                block.setSize(2, count, false, false, true);
                for (int channel = 0; channel < 2; ++channel) block.copyFrom(channel, 0, input, channel, start, count);
                juce::MidiBuffer midi;
                if (job["notes"].isArray())
                    for (const auto& note : *job["notes"].getArray())
                    {
                        const int sample = static_cast<int>(note["sample"]);
                        if (sample < start || sample >= start + count) continue;
                        midi.addEvent(static_cast<bool>(note["on"])
                            ? juce::MidiMessage::noteOn(1, static_cast<int>(note["note"]), static_cast<float>(note["velocity"]))
                            : juce::MidiMessage::noteOff(1, static_cast<int>(note["note"])), sample - start);
                    }
                const auto began = juce::Time::getMillisecondCounterHiRes();
                if (bypassed) plugin->processBlockBypassed(block, midi); else plugin->processBlock(block, midi);
                timings.push_back(juce::Time::getMillisecondCounterHiRes() - began);
                for (int channel = 0; channel < 2; ++channel) audio.copyFrom(channel, start, block, channel, 0, count);
                start += count;
            }
            bool finite = true;
            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < length; ++sample) finite &= std::isfinite(audio.getSample(channel, sample));
            require(finite, "Non-finite render: " + id);
            wav(output.getChildFile(id + ".wav"), audio, rate);
            wav(output.getChildFile(id + "-input.wav"), input, rate);
            juce::MemoryBlock state; plugin->getStateInformation(state);
            require(output.getChildFile(id + ".vst3state").replaceWithData(state.getData(), state.getSize()),"Cannot write host state");
            const auto preset=productPreset(state);
            require(output.getChildFile(id + ".resonator").replaceWithData(preset.getData(), preset.getSize()), "Cannot write sound preset");
            auto* result = new juce::DynamicObject();
            result->setProperty("job", job); result->setProperty("product", descriptions[0]->name);
            result->setProperty("manufacturer", descriptions[0]->manufacturerName); result->setProperty("version", descriptions[0]->version);
            result->setProperty("finite", finite); result->setProperty("latency", plugin->getLatencySamples());
            juce::Array<juce::var> cpu; for (double elapsed : timings) cpu.add(elapsed);
            result->setProperty("callbackMs", cpu); results.add(juce::var(result));
            plugin->releaseResources();
            std::cout << "Rendered " << id << std::endl;
        }
        saveJson(output.getChildFile("renders.json"), results);
        return 0;
    }
    catch (const std::exception& error) { std::cerr << "LAB FAIL: " << error.what() << '\n'; return 1; }
}

int convertLabPresets(const char* sourcePath,const char* outputPath)
{
    try
    {
        const juce::File source(juce::String::fromUTF8(sourcePath)),output(juce::String::fromUTF8(outputPath));
        require(!output.exists() && output.createDirectory().wasOk(),"New output directory required");
        for(const auto& file:source.findChildFiles(juce::File::findFiles,false,"*.resonator"))
        {
            juce::MemoryBlock state;
            require(file.loadFileAsData(state),"Cannot read host-state capture");
            const auto preset=productPreset(state);
            require(output.getChildFile(file.getFileName()).replaceWithData(preset.getData(),preset.getSize()),"Cannot save converted sound preset");
            std::cout<<"Converted "<<file.getFileName()<<std::endl;
        }
        return 0;
    }
    catch(const std::exception& error){std::cerr<<error.what()<<std::endl;return 1;}
}
