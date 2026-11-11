#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
#include <cmath>
#include <set>
#include "../tools/resonator_lab/renderer.h"

void require(bool okay, const char* message)
{
    if (!okay) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
int main(int argc, char** argv)
{
    if (argc == 4 && juce::String(argv[1]) == "--lab") return runResonatorLab(argv[2], argv[3]);
    if (argc == 4 && juce::String(argv[1]) == "--convert-lab-presets") return convertLabPresets(argv[2],argv[3]);
    require(argc == 3, "usage: host plugin.vst3 product");
    juce::ScopedJuceInitialiser_GUI gui;
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> descriptions;
    format.findAllTypesForFile(descriptions, argv[1]);
    require(descriptions.size() == 1, "discover exactly one VST3 product");
    const bool masterSpark=juce::String(argv[2])=="MASTER SPARK";
    require(descriptions[0]->name == (masterSpark?juce::String("MASTER SPARK"):juce::String("Miawy ")+juce::String(argv[2])), "product name");
    if(masterSpark) require(descriptions[0]->manufacturerName=="EXCILLEX","manufacturer identity");
    juce::String error;
    auto plugin = format.createInstanceFromDescription(*descriptions[0], 48000.0, 128, error);
    if (!plugin) std::cerr << error << '\n';
    require(plugin != nullptr, "load built VST3");
    require(plugin->getBusCount(true) == 1 && plugin->getBusCount(false) == 1, "no flagship sidechain");
    std::set<juce::String> names;
    for (auto* param : plugin->getParameters()) names.insert(param->getName(128));
    require(names.count("Crossfade") == 0 && names.count("Send") == 0, "no flagship routing controls");
    if (juce::String(argv[2]) == "Resonator" || masterSpark)
        require(names.count("Blend") == 1 && names.count("Dry/Wet") == 1
                && names.count("Resochord Comb 1 Freq") == 1
                && names.count("ModalSynth Frequency") == 1,
                "both engine parameter families and global Blend in one VST3");
    float wetEnergy = 0.0f;
    for (const double rate : {44100.0, 48000.0, 96000.0})
        for (const int blockSize : {1, 64, 512, 2048})
        {
            plugin->setRateAndBufferSizeDetails(rate, blockSize);
            plugin->prepareToPlay(rate, blockSize);
            require(plugin->getLatencySamples() == 0, "zero reported latency");
            for (int block = 0; block < 8; ++block)
            {
                juce::AudioBuffer<float> audio(2, blockSize);
                juce::MidiBuffer midi;
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < blockSize; ++i)
                        audio.setSample(ch, i, 0.025f * std::sin(static_cast<float>(block * blockSize + i) * 0.13f));
                if (block == 1) midi.addEvent(juce::MidiMessage::noteOn(1, 67, 0.8f), blockSize / 2);
                if (block == 4) midi.addEvent(juce::MidiMessage::noteOff(1, 67), blockSize / 2);
                plugin->processBlock(audio, midi);
                require(midi.isEmpty(), "MIDI consumed");
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < blockSize; ++i)
                    {
                        const float sample = audio.getSample(ch, i);
                        require(std::isfinite(sample) && std::abs(sample) < 10.0f, "finite bounded audio");
                        wetEnergy += sample * sample;
                    }
            }
            plugin->releaseResources();
        }
    require(wetEnergy > 1.0e-4f, "audible output");
    juce::MemoryBlock before, after;
    plugin->getStateInformation(before);
    plugin->setStateInformation(before.getData(), static_cast<int>(before.getSize()));
    plugin->getStateInformation(after);
    require(before == after, "VST3 state roundtrip");
#if JUCE_MAJOR_VERSION >= 9
    std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorAndMakeActive());
#else
    std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditorIfNeeded());
#endif
    require(editor && editor->getWidth() >= 760, "VST3 custom editor");
    std::cout << "PASS: " << descriptions[0]->name << " id=" << descriptions[0]->uniqueId << " 12 host configurations, state and editor\n";
}
