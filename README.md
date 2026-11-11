# MASTER SPARK

MASTER SPARK by EXCILLEX is a JUCE audio effect with parallel Resochord and ModalSynth engines. It supports mono and stereo audio, MIDI input, and zero reported latency. Blend controls the balance between the two wet engines.

The initial source baseline is **0.6.24**, from the verified 2026-10-30 source snapshot.

## Build on Windows

Requires CMake 3.22 or newer and a Visual Studio C++ toolchain with the Windows SDK. The repository includes the JUCE sources used by the project.

```powershell
pwsh -File ./scripts/build_source.ps1 -Generator 'Visual Studio 18 2026'
```

This builds the VST3, Standalone and native tests, and runs CTest. Outputs are in `build/master-spark/MiawyResonator_artefacts/Release/`.

- `plugins/DualResonator/` contains the processor, editor and host parameter mapping.
- `src/dsp/` contains the two engines and supporting DSP.
- `tests/` contains the native regression suite and frozen fixtures.
- `presets/0.6.7/` contains the factory preset set.

Project code is MIT. JUCE and bundled resources have their own terms. See [LICENSE](LICENSE), [JUCE/LICENSE.md](JUCE/LICENSE.md) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
