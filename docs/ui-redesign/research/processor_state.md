# DualResonator processor report

Files: `E:\master-spark-main\plugins\DualResonator\DualResonatorProcessor.h` (H) and `E:\master-spark-main\plugins\DualResonator\DualResonatorProcessor.cpp` (C). Presets are in `E:\master-spark-main\presets\0.6.7\`.

## 1. Global parameters (C:24-32, all ParameterID version 1)

| id | Name | Type | Range / step | Default |
|---|---|---|---|---|
| `blend` | Blend | Float | 0..1, step 0.01 | 0.5 |
| `mix` | Dry/Wet | Float | 0..1, step 0.01 | 0.5 |
| `outputDb` | Output (dB) | Float | -24..+12, step 0.1 | 0.0 |
| `bypass` | Bypass | Bool | – | false |
| `routing` | Routing | Choice | {"Parallel", "Series (Strings -> Body)"} | 0 (Parallel) |
| `bridge` | Bridge Coupling | Float | 0..1, step 0.01 | 0.5 |
| `bodyGain` | Body Level | Float | 0..1, step 0.01 | 0.65 |
| `reso_outGuard` | Output Limiter | Bool | – | false |

- `reso_outGuard` is declared in `ResochordParameters.cpp:176-177`. The processor uses it as the global limiter switch (C:17, C:135), and the editor shows it in the global strip (`DualResonatorEditor.cpp:383`).
- How Blend works: wet = (1-b)·Resochord + b·Modal (C:131-134, C:195). b=0 is pure Resochord and b=1 is pure ModalSynth. An engine sleeps when the blend target is below 0.001 or above 0.999 (C:133-134). Endpoint dormancy affects CPU, so a UI should show a "sleeping" state.
- Mix applies once: out = ((1-m)·dry + m·wet)·gain, then the limiter (C:197-199).
- Blend, mix, output and bypassMix are smoothed over 20 ms (C:72-73, C:94-95).
- `bypass` is also the host bypass parameter (C:211-214). When it is on, or the host bypasses, the plugin passes audio through untouched and runs nothing (C:107-115).
- `routing`, `bridge` and `bodyGain` are only read in the engine sync code, not in this file.
- Parameter order: global, then `addResochordParameters`, then `addModalParameters`, then `addResochordEnhancements` (C:33-36). New parameters must be appended to keep host indices.
- Cached pointers: 80 Resochord slots and 40 Modal slots (H:77-78).
- `modelPositionParameter_` is cached from `reso_combMode` (C:16) but never used in this file. It is dead here.

## 2. APVTS setup

- `apvts(*this, nullptr, stateType(), createParameterLayout())` at C:8. There is no UndoManager.
- The state type is `"MiawyResonatorState"` (H:54).
- `apvts` is a public member (H:64), and `createParameterLayout` is public static (H:63).
- Buses: stereo in and stereo out. Mono/mono and stereo/stereo are supported; input must match output (C:5-7, C:40-45).
- MIDI: accepted, not produced (H:27-29). Latency is 0 (C:18).
- The tail length is `ceil(max(resochord tail, 60 s))` (H:33-36).

## 3. State save/load

- **`getStateInformation`** (C:216-228): writes `apvts.copyState()` with `schemaVersion=1` and `dspRevision=12`, plus a child `EDITOR_UI{skin, width, height}`. It is serialised with `copyXmlToBinary`.
- **`setStateInformation`** calls `restoreState(..., restoreEditor=true)` (C:261-264).
- **`restoreState`** (C:266-315):
  - It requires the type `MiawyResonatorState` and `schemaVersion==1`.
  - If `restoreEditor` is set, it restores editor preferences. The fallback size is 1120x880, but it is overridden anyway.
  - It removes `EDITOR_UI` before applying the state.
  - Missing parameters are reset to their own defaults (list at C:281-297): `reso_exciteAir`, `reso_stringLoop`, `reso_buzz`, `reso_evenLevel`, `reso_shimmer`, `reso_chordTable`, `reso_detuneSens`, `reso_outGuard`, `reso_bow`, `reso_bowPressure`, `modal_hammer`, `modal_hardness`, `modal_hitY`, `modal_stretch`, `modal_stereo`, `modal_tension`, `routing`, `bridge`, `bodyGain`.
  - Legacy `modal_subMode` migration, only when `dspRevision < 12` (C:302-308): old {0 Modal, 1 Sympathetic, 2 Inharmonic, 3 Grid} maps to new {0 Modal, 1 Strings, 2 Grid}.
  - It then calls `apvts.replaceState(state)` and `reset()`, which only sets an atomic flag. The return value is a bool.
- **Editor preferences** (C:230-246) are stored in atomics (H:68). `setEditorPreferences` clamps skin to 0..1 and always forces width and height to 1080x720. When something changes it calls `updateHostDisplay(withNonParameterStateChanged)`.

## 4. Preset format (`.resonator`)

- **Writing**: `getPresetInformation` (C:248-254) produces the same JUCE binary XML as the host state, without `EDITOR_UI`. Each file starts with the JUCE magic `VC2!` and a size, then the XML: `<MiawyResonatorState schemaVersion="1" dspRevision="..."><PARAM id="blend" value="0.79999995"/>...`. All `PARAM` children store real (denormalised) values. `Glass Halo.resonator` is 4179 bytes.
- **Reading**: `setPresetInformation` calls `restoreState(..., false)`, so the skin is kept (C:256-259).
- **File I/O** lives in the editor (`DualResonatorEditor.cpp:519-532`): `juce::FileChooser` with `*.resonator`, `replaceWithData` to save, `loadFileAsData` to load. Callbacks use SafePointer.
- **The 0.6.7 factory presets carry `dspRevision="2"`**, so the subMode migration runs on them.
- **`manifest.json` is metadata only**; the processor never reads it. It has 10 entries keyed `Silver_Strings`, `Warm_Wood_Body`, `Bowed_Resonance`, `Glass_Halo`, `Dark_Metallic_Gong`, `Membrane_Pulse`, `Harmonic_Cloud`, `Resonant_Percussion`, `Sympathetic_Keys` and `Inharmonic_Chime`. Each entry holds:
  - `parameters` (the values that differ from default)
  - `recommendedInput`, `purpose`, `expectedAudibleTarget`
  - `pitchAndScale` (reso_c1..c6Freq, reso_/modal_ scMode/scRoot/scType, modal_freq)
  - `cpuClass`
  - `measuredCpu48k128` {meanMs, medianMs, p95Ms, p99Ms, maximumMs}
  - `enhancedDistortionAllowed`, `strongInharmonicityAllowed`, `category`, `listeningApproval` (all "PENDING")
- **Manifest numbering is legacy**: `Membrane_Pulse` has `modal_subMode: 3`, and `Inharmonic_Chime` has `2` (legacy Inharmonic, which now means Strings).
- **No preset browser API exists** (no programs: H:39-43). A Visage preset browser would need its own folder scan, and could use `manifest.json` for categories and descriptions.

## 5. Data the editor can read for visualisation

What exists:
- **`getStringHz(int 0..5)`** (H:58-62). It reads `uiStringHz_`, an array of six atomic floats (H:91). The audio thread stores to it with relaxed ordering after each Resochord sub-block (C:150-152). It is only updated while Resochord runs (blend < 0.999), so at the Modal endpoint the values are stale. The editor uses it at `DualResonatorEditor.cpp:163-164` and falls back to `reso_cNFreq`.
- **Parameter values** through `apvts.getRawParameterValue(...)->load()`, which the editor already does (`DualResonatorEditor.cpp:140-157`).
- **Editor preferences** through `getEditorPreferences()`, which is atomic.

What is absent, with the engine-side source that could feed it:
- **Input/output levels or meters**: none. Add `std::atomic<float>` peak/RMS per channel for in, out, and each engine's wet signal, plus a gain-reduction value. Compute them in `process` (C:181-206).
- **Scope or spectrum data**: none. Add a lock-free SPSC FIFO, e.g. `juce::AbstractFifo` with a preallocated buffer, for downsampled output or FFT frames.
- **MIDI notes, held voices, velocity**: none. `midi.clear()` runs at C:208, and the engines keep MIDI state privately (`resetMidiState` at C:47-51). Add a 128-bit atomic note mask, or an atomic sequence of note on/off events, written while scanning `midi` at the start of `process`.
- **Per-string enabled / active count**: `Resochord::isCombEnabled(i)` and `getActiveCombCount()` exist (`src\dsp\Resochord.h:152-153`) but are not published. Mirror them into atomics next to `uiStringHz_`.
- **Per-string energy or decay (T60)**: not published. `Resochord::getTailTimeSeconds()` derives T60 per comb internally (`src\dsp\Resochord.cpp:1620-1648`). Publish per-string T60 or envelope into atomics.
- **ModalSynth mode frequencies**: `getPublishedResonanceCount()` and `getPublishedResonanceFrequencyHz(i)` exist (`src\dsp\ModalSynth.h:221-222`, `src\dsp\ModalSynth.cpp:1253-1283`), as does `getSubMode()` (`ModalSynth.h:220`). They read plain non-atomic engine state, so the UI must not call them directly. Copy them into a fixed `std::array<std::atomic<float>, N>` plus an atomic count after `modal_.process`. Mode amplitudes would be useful too. Use a seqlock or double buffer if the set needs to be consistent.
- **Engine sleeping flags**: compute from runResochord/runModal (C:133-134) and publish as atomic bools.
- **CPU load**: none. Use `juce::AudioProcessLoadMeasurer` if wanted.

## 6. Thread-safety patterns

- **Cached raw parameter pointers.** The comment at H:69-74 says the audio callback does no String work and no APVTS lookups. Values are read with `memory_order_relaxed` (H:75-76).
- **Reset as a flag.** `reset()` only does `resetRequested_.store(true, release)` (C:81-85). The audio thread consumes it with `exchange(acq_rel)` (C:103) and resets the engines and limiter on the audio thread (C:111, C:121).
- **Preallocation.** Work buffers and MIDI buffers (65536) are allocated in `prepareToPlay` (C:55-62). Note that `juce::AudioBuffer` views over existing pointers are constructed per block (C:146, C:173); these don't allocate.
- **UI readouts and preferences** are relaxed atomics (H:68, H:91).
- **Restore path.** `restoreState` runs `apvts.replaceState` on the calling thread and relies on APVTS atomics. The engines pick up the new values in the next `sync*Parameters()` (C:117-118).
- **Race 1: tail length.** `getTailLengthSeconds()` (H:33-36) reads Resochord's non-atomic comb state from whatever thread the host calls it on.
- **Race 2: ModalSynth getters.** The getters in section 5 are not thread-safe. Don't call them from the UI.

## 7. Editor creation

- `hasEditor()` returns true (H:37). `createEditor()` returns `new DualResonatorEditor(*this)` (C:317), and the plugin factory is at C:318.
- The editor size is fixed at `editorWidth=1080, editorHeight=720` (H:46). The editor enforces it with `setResizable(false,false)`, matching resize limits, and a snap-back in `resized()` (`DualResonatorEditor.cpp:393-396`, `440-446`).
- A global `uiScale` is stored in the PropertiesFile "MASTER SPARK"/"Miawy" `.settings` (`DualResonatorEditor.cpp:398-408`).
- `DualResonatorEditor` derives from `juce::AudioProcessorEditor` and a private `juce::Timer` (`DualResonatorEditor.h:5`).
- The timer runs at 15 Hz (`DualResonatorEditor.cpp:409`). Each tick syncs the skin and calls `refreshContext()` (`DualResonatorEditor.cpp:433-438`).
- The global controls are `ParameterControl` instances bound by APVTS id: blend, mix, outputDb, reso_outGuard, bypass (`DualResonatorEditor.cpp:380-385`).
- There are two engine pages (Resochord and Modal) behind tabs (`DualResonatorEditor.cpp:386-392`, `421-427`). There are two skins (0/1).

**Implications for the Visage migration:**
- The processor-to-UI contract is APVTS ids plus `getStringHz`, the editor preferences, and `get/setPresetInformation`. A Visage-hosted editor can keep all of that unchanged.
- Visualisation needs the atomic publishers and FIFO listed in section 5.
- The fixed 1080x720 size in H:46 and C:238-240 would need to change if the new UI is resizable.
