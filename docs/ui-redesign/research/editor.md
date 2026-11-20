# MASTER SPARK editor: how the current JUCE UI works, for the Visage rewrite

The editor is fixed at 1080×720. It is a hand-placed JUCE UI with no scrolling, built from 88 instances of one wrapper class, `ParameterControl`, and drawn by one LookAndFeel with two skins. Everything below comes from reading the eight source files plus the two test files that use the editor (`tests/resonator_ui_contract.cpp`, `tests/dual_resonator_contract.cpp`). Nothing was built or run.

## 1. Class hierarchy (files in `E:\master-spark-main\plugins\DualResonator\`)
- **`DualResonatorEditor`** (`DualResonatorEditor.h:5`) is `final`. It derives from `juce::AudioProcessorEditor` and privately from `juce::Timer`.
  - It owns `ResonatorLookAndFeel lookAndFeel_`, a `TooltipWindow` (350 ms delay, `.cpp:397`) and a `PropertiesFile` called `globalProps_`.
  - Buttons: `resetButton_`, `loadButton_`, `saveButton_`, `settingsButton_`, plus the two page tabs `resochordTab_` and `modalTab_`.
  - Global controls: `blendControl_`, `mixControl_`, `outputControl_`, `limiterControl_`, `bypassControl_`.
  - Pages: `resochordPage_` and `modalPage_`, both instances of the nested class `EnginePage`.
  - It also holds a `FileChooser chooser_`, `showingModal_`, `skin_` and `uiScale_`.
- **`DualResonatorEditor::EnginePage`** (`.cpp:38`) is a private nested `juce::Component`. It is constructed with `modal=true/false` and gets the component ID `"modalPage"` or `"resoPage"`.
  - It owns `controls_` (a `vector<unique_ptr<ParameterControl>>`).
  - Index tables:
    - `primary_` and `colors_`: vectors of `ParameterControl*`.
    - `strings_`: an array of 6 vectors, one per string.
    - `modalControls_`: a `std::map<String, ParameterControl*>`.
  - Selector buttons: `sectionButtons_` (2 `TextButton`s) and `stringButtons_` (6 `TextButton`s).
  - State: `frequencies_[6]`, `selected_`, `selectedString_`, `modalModel_`, `modalFilter_`, `midiEnabled_`, `hammerEnabled_`.
- **`ParameterControl`** (`ParameterControl.h:6`) is a `final` `juce::Component`. It wraps one parameter and holds a `Slider`, `ComboBox`, `ToggleButton`, a `TextButton readout_` and a `NativeValueEditor editor_`. Which child is shown depends on the parameter type.
- **`NativeValueEditor`** (`NativeValueEditor.h:4`) is a `Component`. On Windows it is a Win32 `EDIT` HWND (pImpl `Impl`); elsewhere it falls back to `juce::TextEditor fallback_`.
- **`ResonatorLookAndFeel`** (`ResonatorLookAndFeel.h:10`) derives from `LookAndFeel_V4`. The colour set is the struct `ResonatorPalette`.

## 2. Size, resize and scale
- **Size:** `DualResonatorProcessor::editorWidth = 1080, editorHeight = 720` (`DualResonatorProcessor.h:46`).
  - The editor calls `setResizable(false,false)`, sets resize limits with min = max = 1080×720, then `setSize(1080,720)` (`.cpp:393-396`).
  - `resized()` snaps any other size back to 1080×720 and returns early (`.cpp:442-446`). The test requires that `setSize(1500,1000)` still leaves 1080×720 and `!isResizable()` (test `:203-204`).
- **Saved preferences:** `struct EditorPreferences { int skin=0, width=editorWidth, height=editorHeight; }` (`Processor.h:47`), read and written through `getEditorPreferences()` / `setEditorPreferences(prefs, notifyHost=true)`.
  - The processor clamps corrupt values: `{999,-1,99999}` becomes `{1,1080,720}` (test `:231-233`).
  - These preferences live in host state, not in the APVTS: `EDITOR_UI` must not appear in `apvts.copyState()` (test `:230`).
- **UI scale (0.6.21):** six steps, 0.75/0.90/1.00/1.10/1.25/1.50.
  - `setUiScale()` clamps to 0.75–1.5 and calls `applyUiScale()`, which does `setTransform(AffineTransform::scale(uiScale_))` (`.cpp:494-508`).
  - The scale is not stored in the project. A global default is stored in a `PropertiesFile` (`applicationName "MASTER SPARK"`, `folderName "Miawy"`, suffix `.settings`, key `"uiScale"`; `.cpp:400-407`), written by `storeGlobalScale()`.
- **No viewport:** no direct child of the editor may be a `juce::Viewport` (test `:379`).
- **No layout manager:** every bound is an absolute pixel literal.

## 3. Layout (absolute pixel coordinates)
### Editor (`resized` `.cpp:448-454`; `paint` `.cpp:457-466`)
**Painted:**
- Title "MASTER SPARK" at (20,13,200,31), Inter 20.
- `JucePlugin_VersionString` at (225,13), size 11, muted colour.
- Border line at y=54 from x=20 to x=1060.
- Bottom panel: rounded rect (16,634,1048,80), radius 6.

**Placed components:**

| Component | Bounds |
|---|---|
| Reset | (760,14,66,30) |
| Load | (833,14,66,30) |
| Save | (906,14,66,30) |
| Settings | (979,14,81,30) |
| Resochord tab | (20,61,150,28) |
| ModalSynth tab | (178,61,150,28) |
| Both pages | (12,96,1056,530) |
| Blend | (28,640,500,70) |
| Mix | (552,640,118,70) |
| Output | (696,640,118,70) |
| Limiter | (838,658,112,36) |
| Bypass | (964,658,94,36) |

### Resochord page (`.cpp:184-209`; coordinates are page-local)
**Top row, `primary_` indices:**

| Index | Parameter | Label | Bounds | Style |
|---|---|---|---|---|
| 0 | `reso_scMode` | Pitch mode | (12,8,158,72) | default |
| 1 | `reso_scRoot` | Root | (184,8,94,72) | default |
| 2 | `reso_scType` | Scale / Chord | (292,8,264,72) | default |
| 9 | `reso_detuneSens` | String detune | (580,8,156,72) | Field |
| 3 | `reso_combLink` | Comb Link | (750,8,128,32) | toggle |
| 10 | `reso_stringLoop` | String Loop | (750,44,128,32) | toggle |
| 4 | `reso_combMode` | String model | (892,2,152,88) | Macro |

**Mixer strip, 6 strings** (`left = 8 + i*732/6`):
- `stringButtons_[i]` ("STRING n", ID `reso.select.n`) at (left+4,110,114,27).
- `reso_cnOn` at (left+42,173,38,28).
- `reso_cnLv`, Fader style, at (left+10,201,102,147).
- Painted per string: a channel rect at (left+1,108,120,240) — `raised` when selected, otherwise `panel` — and the text "note / Hz" at y=143. Note the painted strip uses `left = 8 + i*122`, slightly different from the layout's 732/6.

**Inspector** (x=756, width 288; painted panel at (756,108,288,330); header "STRING n" in `strings` colour). Only the selected string's controls are visible:

| Parameter | Bounds | Style |
|---|---|---|
| `reso_cnFreq` | (768,132,264,64) | Frequency |
| `reso_cnFb` | (764,203,132,104) | Macro |
| `reso_cnDamp` | (904,203,132,104) | Macro |
| `reso_detn` | (772,318,256,64) | Channel |

**Rows below the mixer:**
- Macro row: `primary_[5..8]` = `reso_strike`, `reso_tilt`, `reso_combSpread`, `reso_exciteAir` at (12+i*183, 352, 171, 88).
- "Colors" row: `colors_` = `reso_softness`, `reso_outputPosition`, `reso_buzz`, `reso_evenLevel`, `reso_shimmer`, `reso_bow`, `reso_bowPressure` at (12+i*149, 442, 137, 86), all Macro.

### ModalSynth page (`.cpp:175-181`, `layoutModal` `.cpp:270-331`, `paint` `.cpp:218-246`)
**Top row:** `modal_scMode` (12,8,158,72), `modal_scRoot` (184,8,94,72), `modal_scType` (292,8,264,72) and `modal_freq` (580,8,264,72, Frequency style). The first three must have exactly the same bounds as their `reso_` counterparts (test `:274-278`).

**Section buttons:** "Sound" and "MIDI Exciter", IDs `modal.section.0` and `modal.section.1`, at (12+i*166,94,158,30).

**Painted panels:** two rects at y=138, h=382.
- Section 0: (8,138,724) and (744,138,304).
- Section 1: (8,138,524) and (544,138,504).
- Header text in `modal` colour: "MODAL BODY" / "LEGACY STRINGS" / "LEGACY GRID MEMBRANE" or "MIDI EXCITER"; the right-panel header is "DRIVE / INPUT FILTER" or "MIDI EXPRESSION".

**Field tables** (data-driven, `.cpp:16-35`):

| Table | Model 0 (Modal) | Model 1 (Strings) | Model 2 (Grid) |
|---|---|---|---|
| `modalMain` | shape, mat, decay, bright | decay, bright, inharm, spread | decay, inharm |
| `modalSecondary` | stretch ("Structure"), spread, inharm, tension | — | excite, hitY, listen |
| `modalDetail` | modes, excite, listen, stereo, decEnv | pipe | — |

Two tables are not per model: `modalInput` = harmonics ("Drive"), excFiltMode, excFiltCut, excShelfGain; `modalMidi` = exciter, excPitch, hammer, hardness, velBright.

**Section 0 placement:**
- `modal_freeze` at (580,144,136,32).
- Main row: cell = 696/n. y=180, h=112; model 1 uses y=230, h=170.
- Secondary row: y=300, h=104; model 2 uses y=344, h=150.
- Detail: model 0 places items as Field at (24+i*138,430,126,76) with a painted line at y=416. Other models place them at (436,144,128,32).
- Right column, fixed for every model and filter mode (test `:299-313`):
  - harmonics (768,180,256,104)
  - excFiltMode (768,300,256,64)
  - excFiltCut (768,374,256,64), enabled only when filter > 0
  - excShelfGain (768,448,256,64), enabled only when filter == 6

**Section 1 placement:**
- exciter (24,216,216,32)
- excPitch (280,216,216,32), enabled only when the exciter is on
- hammer (24,280,232,156), enabled only when the exciter is on
- hardness (280,280,232,156), enabled only when exciter && hammer > 0
- velBright (568,280,452,108), shown only for model 0
- Painted help lines at y=178, 464, 486, 420 and 446.

**How `layoutModal` works:** `show(id,x,y,w,h,style)` calls `setStyle` (styles change at run time) and `setBounds`, then adds the control to a `shown` set. Any control not in the set is hidden, and an open edit is cancelled only when a visible control becomes hidden (`.cpp:325-330`).

**Totals:** 5 global + 54 Resochord (11 primary + 7 colors + 36 per-string) + 29 Modal = **88 controls**. The test checks this, together with 100 parameters (`:378`).

## 4. How controls are built (`ParameterControl.cpp:6-152`)
**Construction:**
- The constructor is `(apvts, id, title, Style)`. It reads `parameter_ = *state.getParameter(id)` and sets `setComponentID(id)`, `setTitle(title or param name)` and `setDescription(name)`.
- Child component IDs: `id.slider`, `id.readout`, `id.edit`, `id.choice`, `id.toggle`.

**Widget chosen by parameter type, all using standard APVTS attachments:**
- **`AudioParameterChoice`:** a `ComboBox` with a `ComboBoxAttachment`. The exception is `reso_scType`: it has no attachment and a custom `onChange` that writes `reso_chordTable` when the item ID is ≥ 100 (ID = 100 + table index), otherwise `reso_scType` (ID − 1), each wrapped in begin/end gesture. Its items are rebuilt by `refreshChoice()` (`:361-385`):
  - Chord mode (`reso_scMode == 2`): chord tables 1..n, title "Chord", empty text "Custom (saved)".
  - Otherwise: the scale list, title "Scale", empty text "Select scale".
- **`AudioParameterBool`:** a `ToggleButton` labelled with the title, with a `ButtonAttachment`.
- **Anything else:** a `Slider` with a `SliderAttachment`.
  - Slider style follows `Style`: Macro gives `RotaryHorizontalVerticalDrag`, Fader gives `LinearVertical`, everything else `LinearHorizontal`.
  - No text box, scroll wheel disabled, popup menu disabled.
  - `setDoubleClickReturnValue(true, physical default)`.
  - The readout is a `TextButton` and the editor starts hidden.
- **`enum class Style { Field, Channel, Frequency, Macro, Blend, Fader }`**. Sub-layout per style is in `resized` (`:229-280`). The title strip is 21 px.
  - **Macro:** value at the bottom (26 px), knob above.
  - **Fader:** value at the bottom (26 px), slider reduced by (10,3).
  - **Blend:** value at the top (27 px), slider 24 px.
  - **Channel:** value at y=17 (h23), aligned right, slider from y=40.
  - **Frequency / Field:** value 33 or 26 px, slider 18 px.
  - **Combo:** combo is 32 px tall.
  - **Toggle:** centred, 32 px tall.
- **Value hit box:** `fitValue` sizes the readout to the text width + 10 px (max height 24). The test requires `valueBounds().width < getWidth() - 20` (`:145`).
- **Tooltips:** hard-coded text per parameter ID (`:79-146`). The tests require tooltips longer than 40 characters with no "Range:" in them (`:391`). The readout tooltip adds "Double-click the value to type; double-click the track or knob to reset; right-click for default."
- **Mouse:** a recursive mouse listener on all children (`:151`).
  - Right-click shows a popup with "Restore default", which runs `restoreDefault()`. For `reso_scType` in Chord mode, that resets `reso_chordTable` instead.
  - Double-clicking the readout calls `beginEdit()`.
- **No custom APVTS listeners.** Dependent state is polled by the editor timer.

## 5. Value text and typed entry
- **`displayText()`** (`:164-192`):

| Parameter | Format |
|---|---|
| `blend` | "NN% R / NN% M" |
| `reso_combMode` | `parameter_.getText` |
| `modal_shape` / `modal_mat` | `ModalSynth::shapeNames` / `materialNames`, plus "A / B 0.37" for fractional values |
| percent (`blend`, `mix`, `*Fb`, `*Lv`) | "x%" |
| `*Freq`, `*Damp`, `modal_freq`, `modal_excFiltCut` | "x.x Hz" / "x.xx kHz" |
| `outputDb`, `modal_excShelfGain` | "±x.x dB" |
| `reso_detN` | "±x.x ct" |
| `modal_decay` | "x.xx s" |
| discrete / int | integer |
| anything else | 2 decimals |

  - For Macro style the font size is 14 when the text is longer than 16 characters, otherwise 18. Frequency style uses 17; everything else 13.
- **`commitText()`** (`:294-327`): parses with `strtod`, then checks the unit suffix: `%` (percent parameters, divided by 100), `khz` (×1000) or `hz` (frequency parameters), `db`, `ct`, `s`. Any other suffix is rejected, and so is NaN, inf or a value out of range.
  - On failure it sets `inputError_`, paints "Invalid / Esc" in the `warning` colour, re-selects the text and sends no gesture.
  - On success it calls `beginChangeGesture` → `setValueNotifyingHost` → `endChangeGesture` exactly once, syncs the slider, then `cancelEdit()`.
- **`beginEdit()`:** only works with a slider attachment and while enabled. It hides the readout and calls `editor_.begin(String(value, 9))`.
- **`cancelEdit()`** is called by `enablementChanged`, by `EnginePage::visibilityChanged`, on section and string switches, and when a control is hidden.
- **`NativeValueEditor`:**
  - It creates `CreateWindowExW("EDIT", WS_CHILD|WS_VISIBLE|WS_BORDER|ES_CENTER|ES_AUTOHSCROLL)` as a child of the peer HWND, with Segoe UI 13 px × DPI scale, subclassed by a custom WndProc.
  - The WndProc answers `WM_GETDLGCODE` with `WANTALLKEYS`; Enter commits, Esc cancels, losing focus cancels.
  - `finish()` runs through `MessageManager::callAsync` with a SafePointer and a `generation` token, so a stale callback cannot cancel an edit that was reopened.
  - `close()` restores the original WndProc, destroys the window and increments `generation`. `resized()` repositions the window in physical pixels.

## 6. Timer and dependent state
- `startTimerHz(15)` (`.cpp:409`). `timerCallback` (`:433-438`) re-reads `getEditorPreferences().skin` (so host state can change the skin) and calls `refreshContext()` on both pages.
- **Resochord `refreshContext`** (`:155-166`):
  - Calls `refreshChoice()` on `reso_scType`.
  - `cnFreq` is enabled unless pitch mode == 2 (Chord) and the string is not string 1.
  - `cnFb` / `cnDamp` are disabled for strings 2–6 when `reso_combLink` is on.
  - Displayed frequencies come from `processor_.getStringHz(i)` (falling back to the `cnFreq` parameter) and trigger a repaint when they change.
- **Modal `refreshContext`:** re-runs the layout only when `modal_subMode`, `modal_excFiltMode`, `modal_exciter` or `modal_hammer` changes. A test requires that an unrelated automation change does not close an active edit (test `:179-184`).
- There are **no meters or visualisers**. The only live data is the per-string note name and Hz text.

## 7. Preset, Reset and Settings flow
- **Reset:** `processor_.reset()` then `refreshContext()`. It clears tails and MIDI state only; no parameter changes (`:372-376`).
- **Load / Save:** `choosePreset(save)` (`:517-535`).
  - Opens an async `FileChooser` filtered to `*.resonator`; save mode warns before overwriting and adds the `.resonator` extension if missing.
  - Uses `processor_.getPresetInformation(MemoryBlock&)` and `setPresetInformation(data,size)`, which returns bool. On failure it shows `AlertWindow` "Could not save or load this product's preset."
  - Loading a preset must not change UI preferences such as the skin (test `:219-222`).
- **Settings:** `showSettings()` builds a `PopupMenu`:
  - Section "Appearance / this instance": item 1 "Graphite / Sea Glass", item 2 "Neutral / Warm Porcelain".
  - Section "UI Scale": items 10–15 for the six percentages.
  - Item 20 "Set current scale as global default".
  - `setSkin(n)` stores the skin in processor preferences, applies it to the LookAndFeel, calls `sendLookAndFeelChange()` and repaints.

## 8. Colours, fonts and drawing (`ResonatorLookAndFeel.cpp`)
- **Palette fields:** `canvas, panel, raised, border, text, muted, strings (Resochord accent), modal (ModalSynth accent), warning`.

| Field | Skin 0 Graphite | Skin 1 Porcelain |
|---|---|---|
| canvas | #171d20 | #e9e7e1 |
| panel | #20282c | #f7f5ef |
| raised | #2a3439 | #e2e4dc |
| border | #414f56 | #b3bcb4 |
| text | #ecf1f2 | #26312e |
| muted | #b0bfc5 | #53635b |
| strings | #8ed8ca | #286e60 |
| modal | #cab9eb | #70558f |
| warning | #f0a39a | #a33c32 |

- **Accent rule:** any widget with the component property `"modal"=true` uses the `modal` accent instead of `strings`. This applies to every `modal_*` parameter, the ModalSynth tab and the section buttons.
- **Font:** a single typeface, `BinaryData::InterMedium_ttf` (`Resources/fonts/Inter-Medium.ttf`), via `ResonatorLookAndFeel::font(h)`, and `getTypefaceForFont` maps every font to it.
  - Sizes used: 10.5, 11, 11.5, 12, 12.5, 13, 14, 17, 18 and 20.
  - Combo boxes use 12 and popup menus 13. Tooltips use 12.5 with 15.5 line height and a rounded panel with a border.
- **Rotary knob:** `strokePath` arc 3 px (`border` track, accent for the active part), a `raised` inner disc at r×0.73, and a pointer line 2.5 px from r×0.32 to r×0.78.
- **Linear sliders:** a 2 px line with a 5×12 thumb. For bipolar ranges the fill starts at the zero point.
- **Vertical fader:** a 4 px track and a 26×16 cap.
- **Toggle:** a 30×16 pill with an 8 px dot, label at x=42 in size 11.5.
- **Buttons:** filled with `raised` when toggled, hovered or pressed; otherwise `panel`, or transparent when the button has the `"readout"` property.
  - Toggled text uses the accent colour, disabled text uses `muted`.
  - Button properties read: `"fontSize"`, `"alignRight"`.

## 9. Focus and accessibility
- Keyboard focus is shown as a 2 px rounded outline in `strings` (buttons) or the accent colour (toggles).
- The only accessibility metadata is `setTitle` / `setDescription` on the control and its children; the readout's title is "Edit <name>". No custom `AccessibilityHandler` and no focus traversal order are defined.

## 10. API the tests rely on (the rewrite must keep these or update the tests)
**`DualResonatorEditor`:**
- `showEnginePage(bool)` and `showSection(bool modal, int section)`. Out-of-range sections are clamped (e.g. 2 or 3). For Resochord, `selectSection` is a no-op.
- `selectString(int)` / `selectedString()` and `setSkin(int)` / `getSkin()`.
- `palette()`, which returns a `ResonatorPalette` with a `.canvas` field.
- It must also work with `setSize`, `createComponentSnapshot` at scales 1, 1.5 and 2, `addToDesktop` and `removeFromDesktop`.
- `DualResonatorProcessor::createEditor()` must return a `DualResonatorEditor*`.

**`ParameterControl`, found by `dynamic_cast` while walking the editor's children recursively:**
- `parameterId()`, `commitText(String)`, `hasInputError()`, `displayText()`, `beginEdit()`, `cancelEdit()`, `refreshChoice()`.
- `nativeEditorHandle()`: it must be a Win32 `"Edit"` class HWND, and `nullptr` when closed.
- `valueBounds()`, `slider()`, `combo()`, `toggle()`. The tests use JUCE-specific calls on these: `getSliderStyle`, `getDoubleClickReturnValue`, `combo().getText()`, `getItemId`, `setSelectedId(107, sendNotificationSync)`, `getTextWhenNothingSelected`, `getTooltip`.
- Plus the ordinary `Component` calls `isVisible`, `isEnabled`, `getBounds` and `getParentComponent()->getComponentID()=="resoPage"`.

**Invariants the tests check:**
- No retired parameters appear as controls: `routing, bridge, bodyGain, reso_crossFb, reso_oct, reso_chordTable, modal_subMode, reso_chInt*`.
- No duplicate parameter IDs.
- Every parameter can be reached by navigating pages, sections and strings.
- No visible sibling controls overlap, and every control fits inside its parent with non-empty bounds.
- UI operations change neither preset bytes nor audio samples.
- Skin is per instance.
- New instances default to `reso_combLink=1`, `reso_stringLoop=1` and `modal_subMode=0`.
- The two compact toggles (`reso_combLink`, `reso_stringLoop`) sit to the right of `reso_detuneSens`.

**Note for the Visage rewrite:** both test files include `DualResonatorEditor.h` and inspect the JUCE component tree directly; the UI test (`tests/resonator_ui_contract.cpp`) does most of it. Moving to Visage means either keeping a thin JUCE-side shim that exposes these methods (or equivalent proxy objects), or rewriting the tests against a new, framework-neutral view-model API.
