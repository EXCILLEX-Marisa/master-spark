#include "DualResonatorProcessor.h"
#include <algorithm>
#include <iostream>
#include <vector>
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#endif

static void set(DualResonatorProcessor& processor, const char* id, float value)
{
    auto* parameter = processor.apvts.getParameter(id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

static juce::var run(const juce::String& name, double seconds)
{
    constexpr double rate = 48000;
    constexpr int blockSize = 128;
    DualResonatorProcessor processor;
    Resochord strings;
    ModalSynth body;
    const bool onlyStrings = name.startsWith("strings");
    const bool onlyBody = name.startsWith("body");
    const bool continuous = name.contains("continuous");
    const bool cold = name.contains("cold");
    const bool midiCase = name.contains("midi");
    const bool dense = name.contains("dense");
    const bool detuneSteps = name.contains("detune");
    int model = name.contains("sympathetic") ? 1 : name.contains("inharmonic") ? 2 : name.contains("grid") ? 3 : 0;
    if (dense)
    {
        for (int string = 4; string <= 6; ++string) set(processor, ("reso_c" + juce::String(string) + "On").toRawUTF8(), 1);
        set(processor, "reso_buzz", .6f); set(processor, "reso_bow", .3f); set(processor, "reso_shimmer", .5f);
        set(processor, "reso_strike", .5f); set(processor, "reso_combMode", 1.37f); set(processor, "modal_modes", 32);
    }
    if (detuneSteps)
        for (int string = 1; string <= 6; ++string) set(processor, ("reso_c" + juce::String(string) + "On").toRawUTF8(), 1);
    set(processor, "modal_subMode", static_cast<float>(model));
    if (midiCase) { set(processor, "modal_scMode", 3); set(processor, "modal_exciter", 1); }
    processor.prepareToPlay(rate, blockSize);
    strings.setActiveCombCount(6); strings.setStringLoop(true); strings.setDryWet(1);
    for (int string = 0; string < 6; ++string) strings.setCombEnabled(string, true);
    strings.prepare(rate, blockSize);
    body.setSubMode(model); body.setDryWet(1); body.setDecay(1); body.prepare(rate, blockSize);
    juce::AudioBuffer<float> audio(2, blockSize);
    juce::MidiBuffer midi;
    std::vector<double> timings;
    timings.reserve(2000);
    juce::Array<juce::var> windows;
    double windowStart = 0;
    float peak = 0;
    int changedStrings = 0;
    juce::ScopedNoDenormals noDenormals;
    const int total = static_cast<int>(seconds * rate);
    for (int start = 0; start < total; start += blockSize)
    {
        if (detuneSteps && changedStrings < 6 && start / rate >= 10.0 * (changedStrings + 1))
        {
            set(processor, ("reso_det" + juce::String(changedStrings + 1)).toRawUTF8(), 10);
            if (onlyStrings) strings.setDetune(changedStrings, 10);
            ++changedStrings;
        }
        audio.clear(); midi.clear();
        for (int sample = 0; sample < blockSize; ++sample)
        {
            const double time = (start + sample) / rate;
            const bool sounding = !cold && time >= 1 && (continuous || time < 2);
            const float value = sounding ? static_cast<float>(.05 * (std::sin(time * 1382.3) + .3 * std::sin(time * 3135.7))) : 0;
            audio.setSample(0, sample, value); audio.setSample(1, sample, value * .7f);
        }
        if (midiCase && start <= 48000 && start + blockSize > 48000)
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, .7f), 48000 - start);
        if (midiCase && start <= 96000 && start + blockSize > 96000)
            midi.addEvent(juce::MidiMessage::noteOff(1, 60), 96000 - start);
        const double began = juce::Time::getMillisecondCounterHiRes();
        if (onlyStrings) strings.process(audio, midi);
        else if (onlyBody) body.process(audio, midi);
        else processor.processBlock(audio, midi);
        timings.push_back(juce::Time::getMillisecondCounterHiRes() - began);
        peak = std::max(peak, audio.getMagnitude(0, blockSize));
        const double time = (start + blockSize) / rate;
        if (time - windowStart >= 5 || start + blockSize >= total)
        {
            std::sort(timings.begin(), timings.end());
            double sum = 0;
            for (double value : timings) sum += value;
            auto* row = new juce::DynamicObject();
            row->setProperty("startSeconds", windowStart); row->setProperty("endSeconds", time);
            row->setProperty("meanMs", sum / static_cast<double>(timings.size()));
            row->setProperty("medianMs", timings[timings.size() / 2]);
            row->setProperty("p99Ms", timings[static_cast<size_t>(.99 * static_cast<double>(timings.size() - 1))]);
            row->setProperty("maximumMs", timings.back()); row->setProperty("outputPeak", peak);
#if JUCE_WINDOWS
            PROCESS_MEMORY_COUNTERS_EX memory {};
            memory.cb = sizeof(memory);
            if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)))
                row->setProperty("privateBytes", static_cast<juce::int64>(memory.PrivateUsage));
#endif
            windows.add(juce::var(row));
            std::cout << name << " t=" << time << " median=" << timings[timings.size() / 2] << "ms peak=" << peak << std::endl;
            timings.clear(); peak = 0; windowStart = time;
        }
    }
    auto* result = new juce::DynamicObject();
    result->setProperty("case", name); result->setProperty("sampleRate", rate); result->setProperty("blockSize", blockSize);
    result->setProperty("seconds", seconds); result->setProperty("windows", windows);
    return juce::var(result);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) return 2;
    const juce::File output(juce::String::fromUTF8(argv[1]));
    if (output.existsAsFile()) return 3;
    const double seconds = juce::jlimit(5.0, 1200.0, juce::String(argv[2]).getDoubleValue());
    juce::Array<juce::var> rows;
    const juce::StringArray cases = argc > 3 ? juce::StringArray {argv[3]}
        : juce::StringArray {"core-cold", "core-tail", "core-continuous", "core-dense-tail", "core-midi-tail", "strings-tail", "body-tail", "body-sympathetic-tail", "body-inharmonic-tail", "body-grid-tail"};
    for (const auto& name : cases)
    {
        rows.add(run(name, seconds));
        if (!output.replaceWithText(juce::JSON::toString(rows))) return 4;
    }
    return 0;
}
