#include "PresetLibrary.h"
#include "DualResonatorProcessor.h"

#include <algorithm>

juce::File PresetLibrary::userFolder()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Miawy").getChildFile("MASTER SPARK").getChildFile("Presets");
}

juce::Array<juce::File> PresetLibrary::defaultRoots()
{
    juce::Array<juce::File> roots;
    const auto env = juce::SystemStats::getEnvironmentVariable("MASTER_SPARK_PRESETS", {});
    for (const auto& path : juce::StringArray::fromTokens(env, ";", "\""))
        if (path.isNotEmpty() && juce::File::isAbsolutePath(path)) roots.addIfNotAlreadyThere(juce::File(path));
    // VST3 bundles nest the binary (.../MASTER SPARK.vst3/Contents/x86_64-win/); check upwards.
    auto here = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    for (int level = 0; level < 4 && here.exists(); ++level, here = here.getParentDirectory())
        if (here.getChildFile("Presets").isDirectory()) { roots.addIfNotAlreadyThere(here.getChildFile("Presets")); break; }
    roots.addIfNotAlreadyThere(userFolder());
    return roots;
}

void PresetLibrary::scan(const juce::Array<juce::File>& roots)
{
    entries_.clear();
    for (int i = 0; i < roots.size(); ++i) scanFolder(roots[i], roots[i] != userFolder());
}

void PresetLibrary::scanFolder(const juce::File& folder, bool factory)
{
    if (!folder.isDirectory()) return;
    juce::var manifest;
    const auto manifestFile = folder.getChildFile("manifest.json");
    if (manifestFile.existsAsFile()) manifest = juce::JSON::parse(manifestFile);
    auto files = folder.findChildFiles(juce::File::findFiles, false, "*.resonator");
    std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b)
              { return a.getFileName().compareNatural(b.getFileName()) < 0; });
    for (const auto& file : files)
    {
        Entry entry;
        entry.file = file;
        entry.name = file.getFileNameWithoutExtension();
        entry.factory = factory;
        entry.tag = "USER";
        const auto key = entry.name.replaceCharacter(' ', '_');
        if (auto* info = manifest.getProperty(key, {}).getDynamicObject())
        {
            // The manifest's "category" is a single legacy label for every preset; the engine
            // balance is what a user browses by. Missing blend means the 0.5 default.
            const auto params = info->getProperty("parameters");
            const double blend = params.hasProperty("blend") ? static_cast<double>(params["blend"]) : 0.5;
            entry.tag = blend <= 0.15 ? "STRINGS" : blend >= 0.85 ? "BODY" : "HYBRID";
            entry.purpose = info->getProperty("purpose").toString();
        }
        else if (factory)
            entry.tag = "FACTORY";
        entries_.push_back(std::move(entry));
    }
}

int PresetLibrary::indexOf(const juce::File& file) const
{
    for (size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].file == file) return static_cast<int>(i);
    return -1;
}

int PresetLibrary::step(int current, int delta) const
{
    const int count = static_cast<int>(entries_.size());
    if (count == 0) return -1;
    if (current < 0) return delta >= 0 ? 0 : count - 1;
    return ((current + delta) % count + count) % count;
}

bool PresetLibrary::load(int index, DualResonatorProcessor& processor) const
{
    if (index < 0 || index >= static_cast<int>(entries_.size())) return false;
    juce::MemoryBlock data;
    return entries_[static_cast<size_t>(index)].file.loadFileAsData(data)
        && processor.setPresetInformation(data.getData(), static_cast<int>(data.getSize()));
}
