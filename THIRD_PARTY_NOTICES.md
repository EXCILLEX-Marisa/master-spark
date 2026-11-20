# Third-Party Notices

## Inter Typeface (SIL Open Font License 1.1)

Copyright (c) 2016 The Inter Project Authors (https://github.com/rsms/inter).
The bundled `Resources/fonts/Inter-Medium.ttf` identifies itself as Inter Medium
4.001 (git-9221beed3). `Resources/fonts/Inter-SemiBold.ttf` (added for the Visage
UI, P2) is the unmodified `extras/ttf/Inter-SemiBold.ttf` from the Inter 4.1
release zip (`Inter-4.1.zip`, SHA-256 9883FDD4A49D4FB66BD8177BA6625EF9A64AA45899767DDE3D36AA425756B11E).
Both fonts are embedded in the native editor;
their license is included at `Resources/fonts/OFL-Inter.txt` and distributed as
`Inter_Font_License.txt`.

## Mutable Instruments Eurorack (MIT License)
https://github.com/pichenettes/eurorack

This project draws algorithmic inspiration from:
- `rings/dsp/resonator.cc`, `rings/dsp/part.cc` — modal synthesis structure
- `clouds/dsp/granular_processor.cc` — granular scheduling and buffering
- `warps/dsp/vocoder.cc` — 20-band analysis/synthesis vocoder topology

All code in this project is an original JUCE/C++ reimplementation.
No Mutable Instruments source code is copied verbatim. However, the
algorithmic intent, parameter semantics, and some coefficient choices
are derived from the above references. The MIT license of the source
repository permits such derivative works with this notice.

## Faust shimmer.dsp, Valhalla DSP Technical Notes
References for dual-grain crossfade pitch shifter design. No code
copied; algorithmic structure only.

## JUCE Framework
https://github.com/juce-framework/JUCE

This project is built on the JUCE framework. The relocated local source tree
is `JUCE/` (9.0.2 for the 2026-10-07 Windows combined build). See `JUCE/LICENSE.md`
for that version's framework terms; the distribution includes `JUCE_LICENSE.md`.
The project's MIT license applies to project code, not the JUCE framework.
