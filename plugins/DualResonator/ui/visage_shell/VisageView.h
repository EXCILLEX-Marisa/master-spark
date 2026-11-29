#pragma once
// Framework boundary for the Visage renderer (P3: v3 shell). Includes neither JUCE nor Visage:
// the editor hands in kit::Binding objects (ControlModelBinding over the EditorModel) plus two
// plain snapshots per tick — ShellInfo (what changed rarely) and ShellLive (telemetry).
#include "../EditorPage.h"
#include "kit/Binding.h"
#include "kit/Fonts.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ms::ui
{

inline constexpr int kDesignWidth = 1080;
inline constexpr int kDesignHeight = 720;

enum class Command : int { Load, Save, Clear, Settings, ShowMaster, ShowResochord, ShowModal, PresetPrevious, PresetNext };

struct PresetItem
{
    std::string name, tag, help;
    bool factory = false;
    bool operator==(const PresetItem&) const = default;
};

struct ShellInfo
{
    int skin = 0;                      // 0 Carbon, 1 Limestone
    Page page = Page::Resochord;
    int modalModel = 0;                 // 0 Modal, 1 legacy Strings, 2 legacy Grid
    std::string version;
    std::vector<PresetItem> presets;
    int presetIndex = -1;              // -1 = current sound is not a library preset
    std::string presetName = "Init";   // shown when presetIndex < 0
    int uiScalePercent = 100;
    std::string statusTitle, statusText;   // host override (typing, invalid input); empty = hover help
    // Resochord page context (P4).
    int selectedString = 0;                // 0..5, EditorModel navigation
    int rootPitchClass = 0;                // 0 = C
    std::array<bool, 12> scaleMask {};     // pitch classes of the active scale (Scale mode only)
    bool showScale = false;
    bool showRoot = false;
    bool linked = false;                   // Comb Link: strings 2-6 follow string 1 feedback/damping
    bool operator==(const ShellInfo&) const = default;
};

struct ShellLive
{
    std::array<float, 2> peak {};      // linear, since the previous tick
    float gainReductionDb = 0;
    float sampleRate = 48000.0f;
    bool resochordAwake = true, modalAwake = true, bypassed = false;
    int lastNote = -1, lastVelocity = 0;
    float load = 0;                    // 0..1
    std::vector<float> scope;          // newest last
    std::array<float, 6> stringHz {};
    std::array<bool, 6> stringOn {};
    std::array<float, 6> stringPeak {};    // per-string loop peak since the previous tick
};

struct ShellBindings
{
    kit::Binding* blend = nullptr;
    kit::Binding* mix = nullptr;
    kit::Binding* output = nullptr;
    kit::Binding* limiter = nullptr;
    kit::Binding* bypass = nullptr;
    // Every other control by parameter id (engine pages). Returns nullptr for unknown ids.
    std::function<kit::Binding*(const std::string& parameterId)> find;
};

struct ShellCallbacks
{
    std::function<void(Command)> onCommand;
    std::function<void(int presetIndex)> onPresetSelected;
    std::function<void(int string)> onSelectString;   // navigation only, never a parameter write
};

enum class SnapshotExciter { Audio, Strike, Sustain };

class VisageView
{
public:
    VisageView(ShellCallbacks, const kit::FontSet&, ShellBindings);
    ~VisageView();
    VisageView(const VisageView&) = delete;
    VisageView& operator=(const VisageView&) = delete;

    // Creates the Visage child window inside `parentNativeHandle` (an HWND on Windows), size in
    // physical pixels. Returns false when no GPU window could be created (caller keeps JUCE).
    bool attach(void* parentNativeHandle, int physicalWidth, int physicalHeight);
    void detach();
    bool isAttached() const noexcept;
    void setPhysicalSize(int physicalWidth, int physicalHeight);
    void* nativeHandle() const noexcept;
    bool saveAttachedScreenshot(const std::string& path);

    void setInfo(const ShellInfo&);
    void setLive(const ShellLive&);    // also repaints value widgets (host automation)

    // Offscreen render of the shell with static bindings, kDesign* × scale, PNG.
    static bool saveSnapshotPng(const ShellInfo&, const ShellLive&, const kit::FontSet&, float scale, const std::string& path,
                                int* width = nullptr, int* height = nullptr, SnapshotExciter example = SnapshotExciter::Audio);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
