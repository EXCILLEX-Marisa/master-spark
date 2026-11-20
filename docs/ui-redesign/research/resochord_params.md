# Resochord host parameters (MASTER SPARK, current 0.6.2x build)

The plugin registers parameters in this order: globals (blend, mix, outputDb, bypass, routing, bridge, bodyGain), then the Resochord core, then softness and outputPosition, then ModalSynth, then the Resochord "enhancements" (appended later so host indices stay stable). Every parameter is version 1 and all IDs start with `reso_`. "Section" means where the control sits in the current fixed 1080×720 JUCE editor (`DualResonatorEditor.cpp`, Resochord page). The page origin is (12,96) in editor coordinates.

## A. Core parameters (`addResochordParams`)

| id | Host name | Type | Range / step | Default | Format / labels | UI section (current) | Sonic role |
|---|---|---|---|---|---|---|---|
| reso_crossFb | Resochord Cross-feedback | float | 0–0.10, 0.001 | 0 | % with 1 decimal | **Not in UI.** No effect: sync forces `setCrossFeedback(0)` | Legacy string-to-string coupling matrix. Present only for presets. |
| reso_combLink | Resochord Comb Link | bool | – | **true** | On/Off | Top row, toggle "Comb Link" (750,8) | String 1's Feedback and Damping apply to all enabled strings. Levels stay independent. When on, Fb/Damp of strings 2–6 are greyed out. |
| reso_tilt | Resochord Tilt | float | −1…+1, 0.01 | 0 | % | Macro row 1, "Tilt" | Tilt EQ on the wet output: a 500 Hz low shelf and 2 kHz high shelf moving in opposite directions, ±6 dB. +1 is brighter. |
| reso_combSpread | Resochord Comb Spread | float | 0–1, 0.01 | 0 | % | Macro row 1, "Stereo spread" | Equal-power pan of strings 1..6 from left to right: pan = 0.5 + spread·(i/5 − 0.5). |
| reso_combMode | Resochord Comb Mode | float, continuous | 0–2 | 0 | Text such as "Harmonic", "Harmonic / Negative 0.40", "Negative / Dispersion 0.xx", "Dispersion" | Top row, large macro "String model" (892,2,152×88) | **Model morph position** (`modelPositionParameter_`), 20 ms smoothing. 0 Harmonic: positive feedback comb. 1 Negative: inverted loop that would resonate half an octave down... in fact one octave down, so it is pitch-compensated +12 st and sounds darker/hollow with odd harmonics. 2 Dispersion: in-loop allpass, giving stiff, metallic, inharmonic partials. |
| reso_strike | Resochord Strike | float | 0–1, 0.01 | 0 | % | Macro row 1, "Strike" | Each detected input onset fires a short (~8 ms) band-limited noise burst into the strings, with a 25 ms retrigger guard. Gives plucked/struck excitation. |
| reso_c{n}On, n=1..6 | Resochord Comb n On | bool | – | true for n≤3, false for 4–6 | On/Off | Per-string channel strip, toggle (always visible) | Enables string n. The active comb count is set to the highest enabled index. |
| reso_c{n}Freq | Resochord Comb n Freq | float | 20–20000 Hz, step 0.1, skew 0.3 | 261.63 / 329.63 / 392.00 / 493.88 / 587.33 / 698.46 (C4 E4 G4 B4 D5 F5) | "xxx.x Hz" or "x.xx kHz" | Selected-string inspector, "Frequency" | Base pitch. Delay = sr/f. In Chord mode only String 1 is editable; it sets the chord root and register. |
| reso_c{n}Fb | Resochord Comb n Feedback | float | 0–0.99, 0.01 | 0.80 | % | Inspector, "Feedback" macro | Loop gain, converted internally into a pitch-independent T60 decay time. |
| reso_c{n}Damp | Resochord Comb n Damping | float | 200–20000 Hz, step 1, skew 0.3 | 8000 | Hz/kHz | Inspector, "Damping" macro | One-pole lowpass inside the loop. Lower values give a darker tail and faster high-frequency decay. |
| reso_c{n}Lv | Resochord Comb n Level | float | 0–1, 0.01 | 1.0 | % | Per-string channel strip, vertical **Fader** (always visible) | Output level of string n. Always independent of Link. |
| reso_scMode | Resochord Scale Mode | choice | 5 | 0 | Free, Scale, Chord, MIDI, MIDI All | Top row, "Pitch mode" | Tuning mode. See the MIDI section below. |
| reso_scRoot | Resochord Root | choice | 12 | 0 | C C# D D# E F F# G G# A A# B | Top row, "Root" | Root for scale quantisation and chords. |
| reso_scType | Resochord Scale Type | choice | 12 | 0 | Major, Natural Minor, Harmonic Minor, Dorian, Phrygian, Lydian, Mixolydian, Whole Tone, Major Pentatonic, Minor Pentatonic, Hirajoshi, Chromatic | Top row, combined combo "Scale / Chord" (292,8,264×72) | Scale used by the quantiser. **The combo is context-switched**: in Chord mode the same combo lists reso_chordTable entries 1..19. A legacy table (index 0) shows "Custom (saved)". |
| reso_chInt{2..6} | Resochord Chord Interval k | choice | 13 | 2, 4, 5, 6, 0 (i.e. 3rd, 5th, 6th, 7th, Unison) | Unison, 2nd, 3rd, 4th, 5th, 6th, 7th, Oct, 9th, 10th, 11th, 12th, 2 Oct | **Not in UI** (removed in 0.6.21) | Legacy chord: string k sits that many scale steps above String 1. Used only in Chord mode with chordTable = 0. |
| reso_det{1..6} | Resochord Detune n | float | −200…+200 ct, 0.1 | 0 | "+x.x ct" | Inspector, "Detune" (Channel style) | Manual fine detune per string, applied in every mode. |
| reso_oct | Resochord Chord Octave | int | 1–7 | 3 | integer | **Not in UI.** No effect: `chordFollowsStringFrequency = true` skips the octave clamp | Legacy chord register. String 1 Freq now sets the register. |

## B. Parameters added after the core

| id | Host name | Type | Range | Default | UI section | Sonic role |
|---|---|---|---|---|---|---|
| reso_softness | Resochord Softness | float | 0–1, 0.01 | 0 | Macro row 2 ("colors"), "Softness" | Plasmonic-style soft voice. It crossfades four things: softer excitation via a damping-linked 2.4 kHz high shelf, a more linear loop and output saturation, removal of Buzz saturation, and deeper Even-Level 2/(1+L) normalisation. 0 is bit-exact with the legacy voice. |
| reso_outputPosition | Resochord Output Position | float | 0–1, 0.01 | 0 | Macro row 2, "Pickup position" | Virtual pickup position on the string. Changes comb-like harmonic cancellations. |
| reso_exciteAir | Resochord Excite Air | float | 0–1 | 0 | Macro row 1, "Excite Air" | High shelf on the external excitation (~2.4 kHz, up to +15 dB, stronger as damping gets darker) with level compensation. |
| reso_stringLoop | Resochord String Loop | bool | – | **true** | Top row toggle "String Loop" (750,44) | Pitch-exact string loop: allpass fractional delay, TPT lowpass, 2 Hz DC block, and loss compensation so the T60 holds. Off gives the legacy comb, about −16 ct flat at 330 Hz. |
| reso_buzz | Resochord Buzz | float | 0–1 | 0 | Macro row 2, "Buzz" | Pickup moving at 2·f0 plus nonlinear bite on the band above about 350 Hz. Sitar/buzz sidebands. |
| reso_evenLevel | Resochord Even Level | float | 0–1 | 0 | Macro row 2, "Even Level" | Per-string follower (5/150 ms) that raises decaying strings by up to +6 dB. Gives an even, sustained tail. |
| reso_shimmer | Resochord Shimmer | float | 0–1 | 0 | Macro row 2, "Shimmer" | 6.8 kHz sparkle shelf, right-channel Buzz phase offset for stereo decorrelation, and a level-linked feedback swell of up to +25% loop gain. |
| reso_chordTable | Resochord Chord Table | choice | 20 | 0 | Shares the "Scale / Chord" combo when Pitch mode = Chord | Index 0 is "Legacy Intervals" (uses chInt). Indices 1..19 are fixed voicings in semitones above the root, with baked micro-detune: Unison, Fifths, Octaves, Lydian 13th, Major Scale, Pentatonic, Major Triad, Minor Triad, Minor 9 6, Dominant 13, Dominant b9 #11, Fourth Stack, Fifth Stack, Tritones, Diminished 7, Cluster, Harmonic 1, Harmonic 2, Guitar. |
| reso_detuneSens | Resochord String Detune | float | 0–1 | 0 | Top row, "String detune" (580,8) | Structured detune depth. Offsets per string are 0, −0.618, −0.236, +0.855, +0.473, −0.910 semitones × depth, so strings drift in opposite directions and beat against each other ("alive chord"). |
| reso_outGuard | Output Limiter | bool | – | false | **Global footer**, "Limiter" (838,658) | Despite the `reso_` prefix this is the **master** stereo-linked sample-peak limiter: −0.3 dBFS ceiling, 80 ms release, zero latency, after Dry/Wet and Output. The engine's own guard is forced off. |
| reso_bow | Resochord Bow | float | 0–1 | 0 | Macro row 2, "Bow" | Bowed sustain that follows input activity (input follower, 50/180 ms rise/release). Not a free-running noise source. |
| reso_bowPressure | Resochord Bow Pressure | float | 0–1 | 0.5 | Macro row 2, "Pressure" | Friction drive and force ceiling, smoothed over 20 ms. |

## C. Global parameters on the shared footer (not Resochord-specific)

| id | Name | Type | Range | Default | Notes |
|---|---|---|---|---|---|
| blend | Blend | float | 0–1 | 0.5 | Left = Resochord, right = ModalSynth. Displayed as "x% R / y% M". At either endpoint the idle engine sleeps. |
| mix | Dry/Wet | float | 0–1 | 0.5 | Dry signal is mixed in only once. |
| outputDb | Output (dB) | float | −24…+12, 0.1 | 0 | |
| bypass | Bypass | bool | – | false | |
| routing | Routing | choice | Parallel / Series (Strings -> Body) | Parallel | **Not in the current editor.** Series feeds the strings through a bridge filter (direct + 1.2 kHz LP) into the Modal body. |
| bridge | Bridge Coupling | float | 0–1 | 0.5 | Not in UI. Series only. |
| bodyGain | Body Level | float | 0–1 | 0.65 | Not in UI. Series only. |

## D. Current Resochord page layout (1056×530 inside the 1080×720 editor)

The editor header holds the MASTER SPARK title, the version, and Reset / Load / Save / Settings. Below it are two tabs, Resochord and ModalSynth.

- **Top row (Pitch / global):** Pitch mode, Root, Scale/Chord combo, String detune, Comb Link and String Loop as stacked toggles, and the big "String model" macro (combMode).
- **String bank (left, 732 px wide, 6 channels × 122 px):** each channel has a "STRING n" select button (selecting does not solo), a live readout "note / Hz" (e.g. "C4 / 261.6") from `processor.getStringHz(i)`, the On toggle, and a vertical Level fader.
- **Inspector (right, at 756, 288×330):** titled "STRING n". It shows Frequency, Feedback and Damping macros plus Detune for the selected string only.
- **Macro row 1 (y = 352):** Strike, Tilt, Stereo spread, Excite Air.
- **Macro row 2, "colors" (y = 442):** Softness, Pickup position, Buzz, Even Level, Shimmer, Bow, Pressure.
- **Footer (y = 634):** Blend (500 px), Dry/Wet, Output, Limiter, Bypass.

Enable/disable rules:
- Frequency is disabled for strings 2–6 when Pitch mode = Chord.
- Fb/Damp are disabled for strings 2–6 while Link is on.

Skins: "Graphite / Sea Glass" and "Neutral / Warm Porcelain". UI scale options are 75–150%, with a global default stored in `%APPDATA%/Miawy/MASTER SPARK.settings`. The editor polls at 15 Hz.

## E. Engine architecture (for visualisation)

**Topology.** Up to 6 parallel stereo string/comb loops, `y[n] = x[n] + g·LPF(y[n−D])` with D = sr/f. `activeCombCount` is the highest enabled index. Wet output is normalised by 1/√(enabled strings).

**Per-loop chain.** Each loop runs, in order:
1. Excitation: input, then Air shelf, Softness and Shimmer sparkle shelves, plus the Strike burst and Bow friction.
2. Delay line read by a Lagrange-3 fractional delay, or by the allpass tap when String Loop is on.
3. Model morph, which is a blend of positive feedback, inverted feedback, and dispersion allpass.
4. Damping lowpass (TPT) and DC blocker.
5. Feedback gain, calibrated from T60.
6. Soft saturation.
7. Pickup tap at Output Position, with Buzz (moving tap at 2·f0, upper band above 350 Hz).
8. Even-Level gain, per-string pan (Spread), then Tilt EQ on the sum.

**Pitch motion.** Changes under 0.75 semitones glide in log-frequency over 10 ms. Larger jumps crossfade between two taps over 12 ms.

**Model morph (`reso_combMode`, 0..2, 20 ms smoothing).**
- negativeAmount = smoothstep(1 − |p − 1|).
- dispersionAmount = smoothstep(max(0, p − 1)).
- Negative is pitch-compensated (+12 semitones) so it keeps the displayed pitch.
- Dispersion allpass coefficient a = clamp(0.18 + radiance·0.45 + tilt·0.12, 0.05, 0.72).
- Good visual: a 3-stop morph rail with spectral-line previews. Harmonic shows evenly spaced partials, Negative shows only odd partials, Dispersion shows stretched/inharmonic partials.

**Tuning pipeline.** baseFrequency is the GUI or MIDI value. The mode then gives the effective frequency:

| Mode | How the effective frequency is computed |
|---|---|
| Free | base × detune |
| Scale | base is quantised to Root/Scale, then × detune |
| Chord | String 1 is quantised to a note. Strings 2..N = String 1 + chordTable semitones (fractional values are the baked micro-detune). With table 0, they step up the scale by chInt steps instead. |
| MIDI / MIDI All | each string is quantised independently |

The detune multiplier is 2^((det_n + sens_n·depth)/1200). The effective Hz per string is published as `getStringHz(i)` / `uiStringHz_[6]` (atomic), which is enough to drive a pitch/keyboard/string display live.

**MIDI behaviour.**
- **MIDI:** each note-on is assigned round-robin to the next active string. Strings keep their last pitch after note-off, and there are no voices beyond the 6 strings.
- **MIDI All:** all held notes are tracked (up to 128) and the newest N notes are mapped onto strings 1..N. Note-off falls back to an older held note. Unassigned strings keep their last MIDI pitch so the tail continues.
- **Free / Scale / Chord:** a note-on retunes strings temporarily within the block (first note goes to string 1, and so on).
- Leaving the MIDI modes clears the MIDI memory.
- MIDI never triggers Strike or Bow; both are driven by the audio input.

**Visualisation ideas the data supports:**
- 6 vertical "strings" whose length or line density maps to Hz (readout as note + Hz, which exists today).
- Brightness/opacity from Level × On state.
- Ringing persistence from Feedback (T60) and colour/blur from Damping.
- A dot on each string at the pickup position.
- Waviness or jitter on the string line from Buzz.
- Horizontal placement from Spread (pan).
- A detune-offset tick in cents for each string.
- A chord/scale strip (12-note wheel or keyboard) highlighting Root, the scale degrees, and the six string notes.
- A model morph rail as described above.
- A bow or strike activity indicator.

There are currently no per-string level meters or envelope taps exposed; only the Hz values are. A visualisation needing live amplitude would need a new atomic per-string RMS tap, for example a follower state such as `evenState` or the comb output.

**Tail.** The reported tail is the largest calibrated T60 among enabled strings × 1.3, capped at 120 s. The processor reports max(that, 60 s).

## F. User-facing naming and grouping from the docs

**`docs/user_manual_zh.md`** is the historical 0.6.14 manual. Its own note says Series, Cross-feedback, Chord Octave and the old Link/hidden switches no longer match the product. Its groups are:
- **共振器 (resonator):** Comb Mode, Cross-feedback, Strike, Tilt, Comb Spread, Softness, Pickup position, Output Guard.
- **String Detail, "华丽感五件套" (the five "lush/ornate" controls):** Excite Air, String Loop, Buzz, Even Level, Shimmer, plus Bow and Bow Pressure.
- **音高与和声 (pitch and harmony):** Scale Mode, Chord Table, String Detune, Root/Scale Type/Chord Octave, Comb Link, Detune 1–6, Chord Interval 2–6.
- **每弦 COMB 1–6 (per string):** On, Freq, Feedback, Damping, Level.
- It also has a MIDI section and a recipe table: 银色弦乐铺底 (silver string pad), 大教堂合唱 (cathedral choir), 金属打击质感 (metallic percussion), 八度云 (octave cloud).

**`docs/master_spark_beta_quickstart_zh.md`** covers 0.6.21 and is the current reference:
- Six vertical Level faders, with the STRING header only selecting what to edit.
- In Pitch mode, Scale shows scales and Chord shows chords, each selection remembered separately. String 1 Frequency sets the chord register.
- Comb Link is on by default.
- String Loop is on by default and can be turned off in the top row.
- Strike, Buzz, Bow and Shimmer are presented as the tone-colour adders.
- "Custom (saved)" appears for legacy chords.
- The UI is fixed at 1080×720 with two skins.
- The vendor is EXCILLEX.

One inconsistency: the quickstart says Reset restores parameter defaults, but the code (0.6.21) only clears tails and MIDI state.

Naming differences to settle in the redesign:

| Concept | UI label | Host name |
|---|---|---|
| combMode | "String model" | "Comb Mode" |
| combSpread | "Stereo spread" | "Comb Spread" |
| outputPosition | "Pickup position" | "Output Position" |
| scMode | "Pitch mode" | "Scale Mode" |
| reso_outGuard | "Limiter" | "Output Limiter" (its `reso_` ID is misleading; it is the master limiter) |
| Strings | "STRING n" | Comb n |

Four parameters are inert and could stay off the new UI: crossFb, oct, chInt2..6 (legacy only), and the routing/bridge/bodyGain trio (no UI today, though Series could be a whole-plugin design feature).

## Files read
- `E:\master-spark-main\plugins\DualResonator\ResochordParameters.cpp`
- `E:\master-spark-main\plugins\DualResonator\DualResonatorProcessor.cpp` / `.h`
- `E:\master-spark-main\plugins\DualResonator\DualResonatorEditor.cpp`
- `E:\master-spark-main\plugins\DualResonator\ParameterControl.cpp`
- `E:\master-spark-main\src\dsp\Resochord.h` / `.cpp`
- `E:\master-spark-main\src\dsp\ScaleQuantizer.h`
- `E:\master-spark-main\docs\user_manual_zh.md`
- `E:\master-spark-main\docs\master_spark_beta_quickstart_zh.md`
