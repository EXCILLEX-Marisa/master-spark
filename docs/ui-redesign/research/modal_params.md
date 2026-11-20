# ModalSynth host parameters and modal engine reference (for the UI redesign)

ModalSynth has 30 host parameters. There is no dry/wet of its own: the processor forces `setDryWet(1.0)`, and the plugin mixes dry exactly once.

**Sources:** `E:\master-spark-main\plugins\DualResonator\ModalParameters.cpp`, `E:\master-spark-main\src\dsp\ModalSynth.h/.cpp`, `E:\master-spark-main\plugins\DualResonator\DualResonatorEditor.cpp` (layout), `E:\master-spark-main\plugins\DualResonator\ParameterControl.cpp` (value formatting and tooltips), `E:\master-spark-main\plugins\DualResonator\DualResonatorProcessor.cpp` (state migration), `E:\master-spark-main\src\dsp\StringResonator.h`, `E:\master-spark-main\src\dsp\GridMembrane.h`, `E:\master-spark-main\src\dsp\ScaleQuantizer.h`, `E:\master-spark-main\docs\user_manual_zh.md`, `E:\master-spark-main\docs\master_spark_beta_quickstart_zh.md`.

## 1. Parameter table

**How the "UI section" column reads:**
- The ModalSynth page has a top bar that is always visible, plus two section tabs: **Sound** and **MIDI Exciter**.
- Sound has a left panel whose title follows the sub-mode: "MODAL BODY", "LEGACY STRINGS" or "LEGACY GRID MEMBRANE". It holds rows Main / Secondary / Detail. The right panel is "DRIVE / INPUT FILTER".
- MIDI Exciter has a left panel "MIDI EXCITER" and a right panel "MIDI EXPRESSION".
- Sub-modes: M = Modal, S = Strings, G = Grid.

**Formats.** The `P` column below lists the value formats ParameterControl shows:
- Hz/kHz for `freq` and `excFiltCut`.
- `x.xx s` for `decay`.
- `+x.x dB` for `excShelfGain`.
- Shape and Material show as a name, or as "A / B 0.xx" when between two presets.
- Ints show as integers. Everything else shows as a 2-decimal float.

| # | id | Display name (host / UI label) | Type | Range (step, skew) | Default | P (format) | Choices | UI section | Status | Sonic role |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | modal_freq | ModalSynth Frequency / "Frequency" | Float | 20–5000 (0.1, skew 0.3) | 220 | Hz/kHz | – | Top bar (Style::Frequency) | Active in all sub-modes | Fundamental that all mode ratios scale from; MIDI note-on overwrites it |
| 2 | modal_decay | Decay / "Decay" | Float | 0.01–10 (0.01, skew 0.5) | 1.0 | s | – | Sound › Main (M, S, G) | Active | Base Q = 100·25^norm (Q≈100 to 2500): length of the ring |
| 3 | modal_shape | Shape | Float, continuous | 0–7 (0.01) | 0 | Name or morph | Plate, Beam, Membrane, Bell, Glass, Pipe, Tube, Cantilever | Sound › Main (M only) | Active (M) | Geometry: the frequency-ratio table, linearly morphed between neighbouring presets |
| 4 | modal_mat | Material | Float, continuous | 0–4 (0.01) | 0 | Name or morph | Metal, Wood, Glass, Damped, Sustained | Sound › Main (M only) | Active (M) | Per-mode amplitude roll-off table (morphed) |
| 5 | modal_subMode | Sub Mode | Choice | 0–2 | 0 Modal | – | Modal, Strings, Grid | **Not exposed** (no control; the layout reads it) | Hidden/legacy: Strings and Grid are recalled from old projects only. Pre-revision-12 states are migrated (old 0 Modal / 1 Sympathetic / 2 Inharmonic / 3 Grid → new 0 / 1 / 1 / 2) | Picks the engine: biquad modal bank, dispersive string plus sympathetic strings, or 20×20 FDTD membrane |
| 6 | modal_pipe | Pipe Mode / "Pipe mode" | Bool | – | false | – | – | Sound › Detail (S only) | Legacy (S only) | Flips the string loop polarity for a closed-pipe sound (odd harmonics) |
| 7 | modal_bright | Brightness | Float | 0–2 (0.01) | 0.7 | 2-decimal float | – | Sound › Main (M, S) | Active | Sets q_loss, how fast Q drops from mode to mode. Up to 1: 0.15 → 1.0; 1 to 2: 1.0 → 1.5, so higher modes ring longer than the fundamental |
| 8 | modal_spread | Spread | Float | 0–2 (0.01) | 1.0 | 2-decimal float | – | Sound › Secondary (M); Main (S) | Active | Ratio scaling 1+(r−1)·spread: 0 collapses every mode onto f0, 2 stretches them. Also sets how far q_loss recovers toward 1. In S it spaces the sympathetic strings in semitones |
| 9 | modal_modes | Modes | Int | 4–32 | 24 | Integer | – | Sound › Detail (M) | Active (M). The engine uses (n/2)·2, an even count | Number of active partials (density and CPU) |
| 10 | modal_excite | Excitation Pos / "Excitation position" | Float | 0–1 (0.01) | 0.27 | 2-decimal float | – | Sound › Detail (M); Secondary (G, as strike X) | Active | Input gain per mode: sin²(π·pos·(i+1)), the comb-like "strike point" |
| 11 | modal_listen | Listening Pos / "Listening position" | Float | 0–1 (0.01) | 0.41 | 2-decimal float | – | Sound › Detail (M); Secondary (G) | Active | Output gain per mode: sin²(π·pos′·(i+1)), smoothed over 50 ms. In G it sets the L pickup, with R mirrored |
| 12 | modal_inharm | Inharmonicity | Float | 0–1 (0.01) | 0 | 2-decimal float | – | Sound › Secondary (M); Main (S, G) | Active | M: random fixed-seed detune of up to 1200·x³ cents, plus 0.1·x² stiffness. S: dispersion. G: nonlinear tension, so pitch rises with amplitude |
| 13 | modal_tension | Tension | Float | 0–1 (0.01) | 0 | 2-decimal float | – | Sound › Secondary (M) | Active (M) | Input-envelope pitch rise (30 ms attack / 300 ms release): all modes × 2^(t·env²/12), at most +1 semitone. Gong-like swell |
| 14 | modal_decEnv | Decay Envelope / "Decay envelope" | Float | 0–1 (0.01) | 0.3 | 2-decimal float | – | Sound › Detail (M) | Active (M) | On a transient, boosts higher-mode amplitude ×(1+env·amt·(i/(N−1))·10), decaying over about 150 ms: a bright attack flash |
| 15 | modal_velBright | Velocity Brightness / "Velocity brightness" | Float | 0–1 (0.01) | 0 | 2-decimal float | – | MIDI Exciter › right panel (M only) | Active (M) | Brightness offset = amt·(vel−0.5)·0.4 |
| 16 | modal_exciter | Exciter / "MIDI exciter" | Bool | – | false | – | – | MIDI Exciter › left panel | Active | Note-on fires an internal 10 ms pulse and/or a Hertz hammer, added on top of the audio input |
| 17 | modal_excPitch | Exciter Pitch | Bool | – | false | – | – | MIDI Exciter (enabled only when exciter is on) | Active | The pulse becomes a sine at the MIDI note frequency (only in a MIDI pitch mode with an active note) |
| 18 | modal_harmonics | Drive / "Drive" | Float | 0–1 (0.01) | 0 | 2-decimal float | – | Sound › right panel (Style::Macro) | Active in all | tanh saturation of the excitation, drive = 1+7x, blended by x. Runs after the filter and exciter, before the resonator |
| 19 | modal_excFiltMode | Exc Filter / "Input filter" | Choice | 0–6 | 0 Off | – | Off, LP, HP, BP, Comb, Formant, Hi Shelf | Sound › right panel | Active in all | Tone-shapes the excitation going into the body. Comb uses a delay of SR/cut with feedback 0.8; Formant is two BPs at cut and 1.5·cut |
| 20 | modal_excFiltCut | Exc Cutoff / "Cutoff" | Float | 100–15000 (1, skew 0.3) | 5000 | Hz/kHz | – | Sound › right panel (disabled when Off) | Active | Filter frequency; comb pitch in Comb mode |
| 21 | modal_excShelfGain | Shelf Gain | Float | 0–36 (0.1) | 0 | dB | – | Sound › right panel (enabled only for Hi Shelf) | Active | High-shelf boost of the excitation |
| 22 | modal_freeze | Freeze | Bool | – | false | – | – | Sound panel header, top-right toggle (x580, y144) | Active | Mutes the input and sets decay to 100 s internally, giving near-infinite sustain of the current state. In G it freezes the waveform |
| 23 | modal_stretch | Structure | Float | 0–1 (0.01) | 0.25 | 2-decimal float | – | Sound › Secondary (M) | Active (M) | Rings `lut_stiffness`: below 0.25 partials cluster toward f0 (negative stiffness); 0.25 gives an exact ratio table; above 0.25 the high partials spread progressively wider |
| 24 | modal_stereo | Odd/Even Stereo / "Odd / even stereo" | Float | 0–1 (0.01) | 0 | 2-decimal float | – | Sound › Detail (M) | Active (M) | Sends odd-index modes left and even-index modes right, with √2 compensation |
| 25 | modal_hammer | Hammer | Float | 0–1 (0.01) | 0 | 2-decimal float | – | MIDI Exciter › left panel, Macro knob (enabled only when exciter is on) | Active | Blends the pulse (0) with the physical Hertz hammer contact force (1), F = K·x^1.3 |
| 26 | modal_hardness | Hammer Hardness / "Hardness" | Float | 0–1 (0.01) | 0.5 | 2-decimal float | – | MIDI Exciter, Macro (enabled when exciter is on and hammer > 0) | Active | K = 4+60h²: hard gives a short, bright contact; soft gives a long, dark push |
| 27 | modal_hitY | Membrane Hit Y / "Strike position Y" | Float | 0–1 (0.01) | 0.5 | 2-decimal float | – | Sound › Secondary (G only) | Legacy (G only) | Y of the strike on the membrane; X reuses `excite`. Centre favours the fundamental, edge is brighter |
| 28 | modal_scMode | ModalSynth Scale Mode / "Pitch mode" | Choice | 0–4 | 0 Free | – | Free, Scale, Scale All, MIDI, MIDI All | Top bar | Active | Scale: quantize f0 only. Scale All: every mode snaps to the scale. MIDI: note sets f0 and root = note%12. MIDI All: MIDI plus every mode quantized |
| 29 | modal_scRoot | ModalSynth Root / "Root" | Choice | 0–11 | 0 C | – | C, C#, D, D#, E, F, F#, G, G#, A, A#, B | Top bar | Active (overridden by the note in MIDI modes) | Root for quantization |
| 30 | modal_scType | ModalSynth Scale Type / "Scale" | Choice | 0–11 | 0 Major | – | Major, Natural Minor, Harmonic Minor, Dorian, Phrygian, Lydian, Mixolydian, Whole Tone, Major Pentatonic, Minor Pentatonic, Hirajoshi, Chromatic | Top bar | Active | Scale used for quantization |

**Global parameters that also shape ModalSynth** (in `DualResonatorProcessor.cpp`, not ModalSynth-owned):
- `blend` (0–1, default 0.5, shown as "x% R / y% M")
- `mix` Dry/Wet (default 0.5)
- `outputDb` (−24 to +12 dB, default 0)
- `bypass`
- `routing` (Parallel / "Series (Strings -> Body)"), `bridge` Bridge Coupling (0.5) and `bodyGain` Body Level (0.65), which drive ModalSynth as the Series "body"

**Not host parameters:** `setExperimentalMaterialLoss` and `setExperimentalQuantizedModes` are offline-only and intentionally not in the parameter tree (APVTS).

**What each sub-mode actually shows** (the UI hides fields per model but never writes their values):
- **Modal.** Main: Shape, Material, Decay, Brightness. Secondary: Structure, Spread, Inharmonicity, Tension. Detail: Modes, Excitation pos, Listening pos, Odd/even stereo, Decay envelope. Plus the right column (Drive, Input filter, Cutoff, Shelf gain) and Freeze.
- **Strings (legacy).** Main: Decay, Brightness, Inharmonicity, Spread. Detail: Pipe mode. Right column and Freeze. 7 voices (`MAX_STRINGS`), all active: one dispersive primary string (delay line, allpass stretch, damping filter) plus sympathetic strings offset by semitoneOffsets·spread.
- **Grid (legacy).** Main: Decay, Inharmonicity (acts as nonlinear tension). Secondary: Excitation pos (X), Strike Y, Listening pos. Right column and Freeze. 20×20 masked circular membrane (about 300 active nodes), Dirichlet boundary, mirrored L/R pickups, publishes one fundamental (`gridF1`).
- **MIDI Exciter tab.** Exciter, Exciter pitch, Hammer, Hardness; Velocity brightness only in Modal.

## 2. Modal engine, for visualizing the mode spectrum

**Topology:**
- Up to 32 parallel 2nd-order biquad bandpass filters (RBJ cookbook, DF-II transposed, stereo state).
- No coupling between modes.
- Output = Σ mode_i · smoothedListenGain_i, times outputGain 12.

**Signal chain:**
1. Input copied to the dry buffer
2. Excitation filter
3. Freeze branch, if on
4. MIDI pulse / hammer added
5. Drive (tanh)
6. Modal bank, with input × velocityScale (0.2+0.8·vel)

**Per-mode frequency, mode i = 0…N−1** (`recalculateCoefficients`):
- Base: `f0' = baseFreq`, or the quantized value when scaleMode ≥ 1.
- `ratio = lerp(shapeA[i], shapeB[i], frac(shape))`
- `adj = 1 + (ratio−1)·spread`
- `f_i = f0' · adj · stretchFactor_i · tensionShift · 2^(detune_i·1200·inh³ / 1200)`
- stretchFactor starts at 1 and adds `stiffness` after each mode. Stiffness comes from `lut_stiffness`[structure·256] + 0.1·inh². It decays ×0.93 per mode if negative, ×0.98 if positive.
- `detune_i` is fixed-seed random (seed 42) in [−1, 1].
- In Scale All / MIDI All, each f_i snaps to the scale.
- Modes with f ≥ 0.49·SR are silenced (amplitude 0).

**Shape ratio tables** (first 8 of 32; full tables are in `ModalSynth.cpp` lines 10–68):

| Shape | First 8 ratios | Character |
|---|---|---|
| Plate | 1, 2.5, 2.51, 4, 5, 5.02, 6.5, 6.526 | Square-plate (m²+n²)/2 series with near-degenerate split pairs (beating doublets) |
| Beam | 1, 2.7565, 5.404, 8.933, 13.34, 18.64, 24.81, 31.87 | Free beam, up to 465.96 at mode 32 |
| Membrane | 1, 1.593, 2.136, 2.295, 2.653, 2.917, 3.156, 3.500 | Bessel-like; densely packed, up to 7.47 |
| Bell | 1, 2, 2.42, 3, 4.16, 5.43, 6.58, 7.7 | Then about +1.8 per step, up to 48.8 |
| Glass | 1, 2.32, 3.58, 4.25, 5.43, 6.78, 7.91, 9.15 | Up to 44.86 |
| Pipe | 1, 2, 3, … 32 | Harmonic |
| Tube | 1, 3, 5, … 63 | Odd harmonics |
| Cantilever | 1, 6.267, 17.55, 34.39, 56.84, … | Up to 2785.6; most modes exceed Nyquist and go silent |

**Per-mode Q (decay):**
- `baseQ = 100·25^((decay−0.01)/9.99)`
- Running `currentQ` starts at baseQ and is multiplied by q_loss after each mode. Before each multiply, q_loss is pulled toward 1 by `rate = s(2−s)·0.1`, where s = spread/2.
- q_loss comes from effective brightness (brightness, minus a small 8th-power attenuation at very low spread, plus the velocity term):
  - at or below 1: `b(2−b)·0.85 + 0.15`
  - above 1: `1 + (b−1)·0.5`
- `Q_i = currentQ·(1 + 4·f_i/SR)`
- Floored at `π·f·τ0·(f0/f)^0.75·(0.3+0.7·min(b, 1))`, so high modes keep a τ of tens of ms.
- Capped at 5000.
- Modes with Q < 10 are muted.
- T60 per mode is about Q·ln(1000)/(π·f). Use this for decay-length bars.

**Per-mode amplitude** (the input side; good for bar height):
- `amp_i = sin²(π·excite·(i+1)) · lerp(matA.amp[i], matB.amp[i]) · transientBoost_i · min(√(Q_i/100), 8)`
- Output side: `listenGain_i = sin²(π·(listen·0.998+0.001)·(i+1))`, smoothed over 50 ms.
- The audible weight is about amp_i · listenGain_i · bandpass peak gain.
- Pairing excite and listen gives two sin² "comb" masks over the mode index. At 0.5, every even-index mode (the 2nd, 4th, … partial) is nulled. This is why the defaults are 0.27 / 0.41.

**Material amplitude tables** (first 8 of 32):

| Material | First 8 amplitudes | Decay to 0.01 |
|---|---|---|
| Metal | 1, 0.85, 0.70, 0.60, 0.50, 0.40, 0.30, 0.20 | By about mode 16 |
| Wood | 1, 0.7, 0.45, 0.3, 0.18, 0.1, 0.06, 0.03 | Steep |
| Glass | 1, 0.8, 0.65, 0.55, 0.45, 0.35, 0.25, 0.18 | Moderate |
| Damped | 1, 0.6, 0.35, 0.2, 0.1, 0.05, 0.03, 0.02 | Steepest |
| Sustained | 1, 0.95, 0.9, … 0.25 at mode 16, 0.11 at mode 32 | Flattest |

Each material also has a `decayRatios` table, but `getDecayRatio()` is defined and never called. In the current code, material only affects amplitude, not decay.

**Dynamics a visualization can animate:**
- **Tension:** whole spectrum glides up by at most a semitone, on a 32-sample control clock.
- **Decay envelope:** upper-mode amplitude flash on transients, about 150 ms.
- **Freeze:** Q becomes very large and input is muted.
- **Odd/even stereo:** colour odd-index modes L, even-index modes R.
- **Velocity:** shifts brightness, i.e. the Q slope.

**Live data available to the UI:**
- `ModalSynth::getPublishedResonanceCount()` and `getPublishedResonanceFrequencyHz(i)` return the actual mode frequencies (0 for silent modes). Strings returns its voices' frequencies; Grid returns one fundamental.
- They are only read by the "informed suppressor" today. The processor publishes only Resochord string Hz to the UI (`uiStringHz_`, 6 atomics).
- A mode-spectrum view would need a new atomic snapshot of (frequency, Q, amplitude, listenGain) × 32 from the audio thread.
- Alternatively, compute it on the message thread from the parameters with the formulas above. This is deterministic, except for transient and tension state.

**Pitch and MIDI:**
- Last-note priority, monophonic. Every note-on calls `setFrequency(noteHz)` in every scale mode.
- In MIDI / MIDI All the note is remembered and overrides the Frequency knob each block; the quantizer root becomes note%12.
- Velocity is captured as 0–1 and scales the input (0.2+0.8·vel) and brightness (via velBright).
- With the exciter on:
  - The pulse amplitude is 0.2+0.8·vel and decays to −60 dB over 10 ms.
  - The hammer launches at v = (0.004+0.02·vel)·(1+0.5·hammer). Force is applied until the hammer separates.
- The processor splits only ModalSynth's block at MIDI event boundaries, so events are sample-accurate per segment.
- Frequency is clamped to 20–5000 Hz.

## 3. Naming notes and mismatches for the redesign

**Names in the Chinese manual** (`user_manual_zh.md`, a historical 0.6.14 document):
- ModalSynth is called "模态共振器".
- These names appear: Sub Mode (Modal/Strings/Grid), Grid 膜, Excitation Pos, Listening Pos, Membrane Hit Y, Structure, Odd/Even Stereo, Modal Tension, Freeze, Modes (default 24, max 32).

**Stale or inconsistent text worth fixing:**
- **Model selector.** The quickstart (`master_spark_beta_quickstart_zh.md`) says "Model 选择 Modal / Sympathetic / Inharmonic / Grid". The current editor has no control for `modal_subMode`, and the parameter itself only has 3 values. The UI calls Strings and Grid "LEGACY".
- **Pipe tooltip.** It still refers to the "Sympathetic and Inharmonic" models.
- **Inharmonicity tooltip.** It says "Most useful in the Inharmonic model".
- **Header comments vs. code.**
  - `setNumModes` says "4 ~ 512", but `MAX_MODES` is 32.
  - The excitation-filter comment says "0=Off, 1=LP, 2=BP, 3=HP". The real order is LP, HP, BP, Comb, Formant, Hi Shelf.
  - The decay-envelope comment says it raises Q, but the code boosts amplitude.
- **Tension history.** The manual describes Modal Tension as an "环内电平" (in-loop level) effect located in the "Acoustic Space 区". The current code is input-envelope driven and the control sits in Sound › Secondary.
