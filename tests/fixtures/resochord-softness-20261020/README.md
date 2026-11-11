# Frozen 0.6.22 Resochord output (Softness-era legacy)

Captured on 2026-10-20 when the Input position control was retired and replaced
by Softness. The excitation deposit is now permanently at the loop write head,
so the previous fixture set (resochord-string-20261007, which pinned the
0.4.0 render with input position 0.27) can no longer be reproduced by design.
The retired set is kept untouched as a historical archive.

Each little-endian f32 file contains 8192 mono output samples; the processor
ran stereo with the same deterministic impulse on both channels, 127-sample
blocks, one 440.3 Hz comb, feedback 0.97, damping 4000 Hz, output position
0.41, Softness 0 (and every other string-detail control off), global Blend 0
and Mix 1.

The contract compares the new neutral-control path byte-for-byte to these
files. SHA-256 hashes and capture provenance are in baseline.json. They must
not be regenerated after changing DSP simply to make the test pass.
