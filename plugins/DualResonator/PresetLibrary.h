#pragma once
// Preset browser data (P3): scans .resonator files in the user and factory folders, reads display
// metadata from a folder's manifest.json when present, and loads through the processor's normal
// preset path (sound only; UI preferences untouched).
#include <juce_core/juce_core.h>

#include <vector>

class DualResonatorProcessor;

class PresetLibrary
{
public:
    struct Entry
    {
        juce::File file;
        juce::String name;      // file name without extension, underscores shown as spaces
        juce::String tag;       // STRINGS / HYBRID / BODY from the manifest's blend, USER otherwise
        juce::String purpose;   // manifest "purpose", used as browser help text
        bool factory = false;
    };

    // Roots in display order. Factory folders come from MASTER_SPARK_PRESETS (';'-separated) and a
    // "Presets" folder next to the plugin binary; the user folder is
    // %APPDATA%/Miawy/MASTER SPARK/Presets (created on first save, never required to exist).
    static juce::Array<juce::File> defaultRoots();
    static juce::File userFolder();

    void scan(const juce::Array<juce::File>& roots);
    const std::vector<Entry>& entries() const noexcept { return entries_; }
    int indexOf(const juce::File&) const;
    int step(int current, int delta) const;   // wraps; -1 current starts from the ends
    bool load(int index, DualResonatorProcessor&) const;

private:
    void scanFolder(const juce::File&, bool factory);
    std::vector<Entry> entries_;
};
