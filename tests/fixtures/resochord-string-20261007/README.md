# Frozen 0.4.0 Resochord output

Captured on 2026-10-07 **before** adding string-detail DSP, from the existing
Miawy Resonator shared-code library (Windows x64, MSVC 19.50, JUCE 9.0.2).
Each little-endian f32 file contains 8192 mono output samples; the processor
ran stereo with the same deterministic impulse on both channels, 127-sample
blocks, one 440.3 Hz comb, feedback 0.97, damping 4000 Hz, input position 0.27,
output position 0.41, global Blend 0 and Mix 1.

The contract compares the new neutral-control path byte-for-byte to these
files. SHA-256 hashes and capture provenance are in baseline.json. They must
not be regenerated after changing DSP simply to make the test pass.
