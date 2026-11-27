# MASTER SPARK

MASTER SPARK by EXCILLEX is a JUCE audio effect with parallel Resochord and ModalSynth engines. It supports mono and stereo audio, MIDI input, and zero reported latency. Blend controls the balance between the two wet engines.

## Resochord single-engine candidate

The current development version retains one shared string history per voice and channel across all Model positions. It keeps the 0.6.24 host parameter IDs and preset format. The tested VST3 passed 9 CTests and pluginval at strictness 10. Both midpoints reached the 0.50× CPU threshold and the three endpoints are still above it. See [paired timing and endpoint measurements](docs/resochord_single_engine_measurements.json). Listening sign-off is pending. The [follow-up endpoint measurements](docs/research/results/resochord-endpoint-report.md) record two separate Buzz optimizations.

The optional Windows comparison script, [single_engine_morph.py](tools/resonator_lab/single_engine_morph.py), requires Python, NumPy and SciPy. Pass the Release SingleEffectHostTest executable, candidate VST3 bundle and an unused output directory. Use --reference to select a preserved 0.6.24 bundle. The script verifies the reference hash.

## Physical modeling research

ModalSynth opens in Modal. The editor exposes the modal controls without a Model selector. Legacy projects and host automation can still recall the standalone Strings and Grid DSP modules. See the [single-mode pitch and decay calibration](docs/research/04-modal-calibration.md).

See the [research roadmap and experiment plans](docs/research/README.md) for the offline coupled-mode study and the longer-term development sequence.

## Windows editor

Windows builds open the Visage Rev 03 editor by default, with Master Play, Resochord and ModalSynth in Carbon or Limestone. Settings can switch the current instance to JUCE. The Windows source build accepts `-JuceOnly` for a JUCE-only build. Master Play includes the [global exciter and project migration notes](docs/ui-redesign/global-exciter/README.md).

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
