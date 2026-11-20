# MASTER SPARK UI test contracts and what a Visage migration would break

## 0. Background that affects every item

- **Where the UI is tested.** Only two tests touch the UI.
  - `tests/resonator_ui_contract.cpp` is CTest `resonator_ui_contract`, called with the argument `${CMAKE_BINARY_DIR}/Testing/resonator-ui` (CMakeLists.txt:107-115, timeout 180 s).
  - `tests/dual_resonator_contract.cpp` is called with `Testing/combined-screenshots` (CMakeLists.txt:116-123).
  - `tests/resonator_maturity_contract.cpp` includes only `DualResonatorProcessor.h` (line 1). It has no editor or UI references. Its only non-DSP check is the factory presets: at least 8 `*.resonator` files (lines 473-476, CMakeLists.txt:106).
- **Every UI assertion walks the JUCE Component tree.**
  - `collect()` uses `dynamic_cast<ParameterControl*>` over `getChildren()` (resonator_ui_contract.cpp:24-36).
  - The tests read `getBounds`, `isVisible`, `isEnabled`, `getParentComponent`, `getComponentID`, `createComponentSnapshot`, and the `juce::Slider`, `ComboBox` and `ToggleButton` returned by `ParameterControl::slider()`, `combo()` and `toggle()` (plugins/DualResonator/ParameterControl.h:27-29).
  - A single Visage native view with no child `juce::Component`s breaks every one of these.
- **Recommendation for the whole migration.** Put a framework-neutral control model between the parameters and the drawing code:
  - one `ControlModel` per parameter, holding id, title, style, bounds relative to its page, parent page id, visible, enabled, tooltip, display/commit text, choice items, edit state and gesture handling;
  - a `PageModel` tree that owns layout and visibility (today's `EnginePage::refreshContext`).
  - Visage widgets only draw and route input to these models.
  - Add a test-facing accessor such as `editor.controls()` or `editor.findControl(id)`, and rewrite `collect`/`control` to use it. Most assertions below then carry over unchanged, with `Rectangle<int>` swapped for a neutral rect type.
- **The editor must work without a window or GPU.** The tests build `DualResonatorEditor` under `ScopedJuceInitialiser_GUI` without putting it on the desktop. The exception is resonator_ui_contract.cpp:147, which calls `addToDesktop(0)`. The audio test builds 2×192 blocks' worth of editors.
  - Layout and model state must compute with no bgfx device.
  - Visage window and bgfx creation should be lazy, triggered on `parentHierarchyChanged`/`visibilityChanged`, and must never be required by the model.

## 1. Editor size and resizing

| Contract | Ref | How to keep it |
|---|---|---|
| Fixed 1080×720. `setSize(1500,1000)` is rejected; `!isResizable()` | ui_contract:203-204 | Keep `DualResonatorEditor` as a thin `juce::AudioProcessorEditor` host that holds one native child view for Visage. Keep `setResizable(false,false)`, the resize limits, and the snap-back in `resized()` (DualResonatorEditor.cpp:393-396, 440-446). Constants are in DualResonatorProcessor.h:46-47. |
| Reopened editor is 1080×720 and restores the skin | ui_contract:214-217 | Same. The host editor reads `getEditorPreferences()`. |
| `setSize(760,640)` and `setSize(1120,880)` during the audio test must not change audio | ui_contract:351, dual:540-542 | The calls are coerced to 1080×720, so a resize must never touch the processor. The Visage view's `setBounds` must ignore the size it is given or clamp it the same way. |
| UI scale of 75–150% via `setTransform`, with the default stored in `%APPDATA%/Miawy/MASTER SPARK.settings` | DualResonatorEditor.cpp:399-407, 493-506 | Not tested, but the tests depend on it indirectly: a stored scale on the CI machine is applied during the tests. In Visage, scale with the DPI/scale factor and resize the native view to 1080×720×scale. Keep the logical size at 1080×720 so `getWidth()` still passes. Consider letting tests bypass the global props file. |

## 2. Screenshots

**`resonator_ui_contract` screenshots (ui_contract:371-505):**
- What it captures:
  - 2 skins (`graphite`/`porcelain`) × (Reso ×1 + Modal ×6 = 3 models × 2 sections) × scales {1.0, 1.5, 2.0}.
  - Plus Scale-mode and filter-Off captures (lines 457-478).
  - Total 54 PNGs, named `<skin>_<reso|modal>_<model>_<section>_1080x720_<scale×100>.png`. The extra captures are named `<skin>_reso_scale_1080x720_<n>.png` and `<skin>_modal_filter_off_1080x720_<n>.png`.
- What it asserts:
  - image size equals `round(1080·scale)` × `round(720·scale)` (lines 442-443);
  - PNG is written with truncate (lines 444-446);
  - `captures.json` with file, renderMs, width, height (lines 447-452, 504);
  - `parameters.json`, the full inventory of 100 parameters: id, name, unit, range, skew, default, defaultText, automatable, choices (lines 480-503).
- It uses `createComponentSnapshot(..., SoftwareImageType{})`, i.e. a CPU render.
- **Recommendation:**
  - Add `editor.renderSnapshot(scale) -> juce::Image` (or RGBA buffer). It would render the Visage frame to an offscreen bgfx framebuffer and read it back (Visage has an offscreen/screenshot path; check it in the Visage version you pin).
  - On CI with no GPU, start bgfx with the D3D11 WARP software adapter or another headless backend.
  - Keep the file names, sizes and both JSON manifests exactly as they are.
  - renderMs will now measure GPU time, so note the change in meaning.
  - `parameters.json` is processor-only and needs no change.

**`dual_resonator_contract` screenshots (dual:536-547):**
- It writes `Resochord-1120.png`, `Resochord-760.png`, `ModalSynth-1120.png` and `ModalSynth-760.png` to `Testing/combined-screenshots`. The sizes come from `setSize(1120,880)` and `setSize(760,640)`.
- **Finding:** because the editor is now fixed, these files are actually 1080×720 despite their names. The checked-in `tests/fixtures/*-1120.png` (1120×880) and `*-760.png` (760×640), dated 2026-11-14, are stale captures from the old resizable editor.
- No test reads or compares the fixtures. No pixel-diff exists anywhere, so they are reference art only.
- **Recommendation:**
  - Rename the outputs to `-1080.png`, or drop the size loop.
  - Regenerate or retire the fixtures.
  - If visual regression testing is wanted for Visage, add a tolerance-based diff against new 1080×720 fixtures, since GPU anti-aliasing is not bit-exact.

## 3. Control inventory and identity

| Contract | Ref | How to keep it |
|---|---|---|
| Exactly 88 `ParameterControl`s; `processor.getParameters().size()==100` | ui_contract:378 | Count from the model registry. |
| No duplicate parameter id across controls | :387 | Registry uniqueness. |
| Retired ids are absent from the UI: `routing`, `bridge`, `bodyGain`, `reso_crossFb`, `reso_oct`, `reso_chordTable`, `modal_subMode`, and every `reso_chInt*` | :380-382, 254-257 | Same list, checked against the registry. |
| Every control can be reached by navigating Reso strings 0-5 and the Modal model×section combinations (`reached == ids`) | :384, 408-415, 420-428, 479 | Needs a parent chain with visibility: the model must expose page and section ownership, and "effectively visible" (self and all ancestors). |
| Parent page component ID `"resoPage"` (and `"modalPage"`) | :413; DualResonatorEditor.cpp:43 | Give each control a `pageId` field. Other existing IDs, which tests don't use: `modal.section.N`, `reso.select.N`, `resonatorEditor`, `reset/load/save/settings`, `<id>.slider/.readout/.edit/.choice/.toggle` (DualResonatorEditor.cpp:51, 94, 360-363; ParameterControl.cpp:10-24). Keep them as Visage node names for debugging and automation. |
| No `juce::Viewport` among the editor's children | :379, 418-419 | Trivially true under Visage. Replace with "no scrolling container in the layout model". |

## 4. Layout invariants (all bounds are relative to the parent page)

| Contract | Ref |
|---|---|
| Every control has non-empty bounds, including hidden ones | ui_contract:422 |
| Every control fits inside its parent page's local bounds | :423 |
| Visible controls on the same parent never overlap | :429-433 |
| The pitch row lines up: `modal_scMode/scRoot/scType` bounds equal `reso_scMode/scRoot/scType` bounds | :274-278 |
| `modal_harmonics`, `modal_excFiltMode`, `modal_excFiltCut` and `modal_excShelfGain` stay visible with the same bounds across all 3 models × 7 filter modes | :299-313 |
| `reso_combLink` and `reso_stringLoop` are visible with `x > reso_detuneSens.right` | :242-244 |
| Value hitbox: `valueBounds().width < control.width - 20` | :145; ParameterControl.h:19 |
| Editor-level fixed rects: tabs, pages at (12,96,1056,530), footer macros | DualResonatorEditor.cpp:448-454 (not asserted directly, but they feed the containment checks) |

**Recommendation:** keep layout as integer rects in the model, computed by pure code that runs before any Visage frame exists. The Visage widgets then copy those bounds. All of these assertions survive unchanged if the model keeps the page-local coordinate system. The model also needs `valueBounds` as a sub-rect, the readout hit region.

## 5. Visibility and enable rules (refresh happens in `refreshContext()`, which the timer also calls)

- **String selection:** with string N selected, only `reso_cN*Freq` is visible. All six `reso_c*Lv` faders stay visible. Selection must not change the preset (ui_contract:77-91).
- **Link** (`reso_combLink=1`): `c1Fb` enabled; `c6Fb` and `c6Damp` disabled. All six Lv stay enabled and editable on their own. Unlinking re-enables (lines 92-106).
- **Blend** is always enabled, whatever `routing` is set to (lines 117-122).
- **Modal model visibility:**
  - exclusive sets per model (lines 260-284);
  - `modal_bright` hidden in Grid (285);
  - `modal_spread` only in models below 2 (286);
  - `excite`/`listen` only in models 0 and 2 (287-288);
  - `modal_hammer` hidden on section 0 (289).
- **Section 1** (MIDI page): exciter, excPitch, hammer and hardness are visible and enabled; velBright only in model 0; decay and excFiltMode hidden (lines 290-294).
- **Enable rules:**
  - cutoff enabled when filter is not 0; shelf enabled only when filter is 6 (311-312);
  - exciter off disables excPitch, hammer and hardness, but velBright stays enabled (315-319);
  - hammer at 0 disables hardness (320-322).
- **Layout changes never change preset bytes** (lines 271-296), and UI navigation never changes state (dual:532-535).
- **Default state:** new instances have Link and StringLoop on and `modal_subMode=0`. An explicit Off survives a state round-trip (ui_contract:240-251, 258-259). This is processor-side, but it lives in the UI test.
- **Recommendation:** move these rules into the model's refresh as pure functions of the APVTS values. Visage reads visible/enabled per frame or on change. Keep the 15 Hz `juce::Timer` (DualResonatorEditor.cpp:409, 433-438) or an equivalent on the message thread. The test's `dispatch()` pumps Win32 messages and expects the timer to fire (ui_contract:154-162, 179-186).

## 6. Value editing, text and gestures

- **Text entry:**
  - `commitText` rejects `""`, `nan`, `inf`, `1e999`, `22junk`, `13 dB`, `-25 dB` and `2 kHz` for outputDb;
  - a rejection leaves the parameter unchanged, sets `hasInputError()` (which must be visible), and sends no gestures (ui_contract:54-60);
  - a valid commit sends exactly one begin/end gesture pair plus a value change (61-64).
- **Unit parsing:** `kHz` → Hz (65-66); `%` → 0-1 (67-68); continuous entry for `reso_bow`, `modal_shape`, `modal_mat` and `reso_combMode` (69-74).
- **Display text:** `modal_shape` contains `"Membrane / Bell"` and `reso_combMode` contains `"Harmonic / Negative"` (71, 74).
- **Widget style:** `reso_c1Lv` is a `juce::Slider::LinearVertical` fader; `reso_c1Fb` is `RotaryHorizontalVerticalDrag` (75-76).
  - These calls depend directly on `juce::Slider`. Replace with a `Style` enum on the model (ParameterControl.h:9 already has Fader/Field/…) and assert `style()==Fader/Knob`.
- **Double-click:** resets to the physical default value for `modal_decay`, `modal_freq`, `reso_c1Freq` and `outputDb` (107-112). This uses `slider().getDoubleClickReturnValue()`; expose `model.doubleClickDefault()` instead.
- **Combo box contracts** (all use `combo()`):
  - `modal_scMode` text is `"Scale All"` and `reso_scMode` is `"Chord"` (113-116);
  - Chord mode lists only item IDs above 100; picking 107 sets `reso_chordTable=7`, `reso_scMode=2` (123-127);
  - Scale mode lists only IDs below 100; picking a scale keeps the remembered chord (128-133);
  - host automation refreshes the menu via `refreshChoice()` → 107 (134-137);
  - legacy chord 0 shows no selection with `getTextWhenNothingSelected()=="Custom (saved)"`, and the refresh doesn't change preset bytes (138-144).
  - **Recommendation:** give the model a choice list of `{id, text}`, a selected id, and placeholder text. The Visage popup menu renders from it, and the item-ID scheme (above/below 100) stays.
- **Gestures:** use `ParameterAttachment`-style begin/end calls from Visage drag events: one pair per drag or text commit, none on rejected input.

## 7. Native Windows text field (hardest to migrate)

- What the test checks (ui_contract:146-191, `#if JUCE_WINDOWS`):
  - `beginEdit()` creates an HWND whose window class is `"Edit"` (the Win32 system EDIT control) (147-151);
  - Enter (`WM_KEYDOWN VK_RETURN`) commits and destroys the handle (152-164);
  - Escape cancels (165-169);
  - an Escape left over from a closed edit must not cancel a reopened one (170-173);
  - an open edit survives unrelated automation (`modal_excFiltMode`) (176-181);
  - when the model changes to `modal_subMode=3` the control is hidden and the native edit closed, via the timer (182-184);
  - switching section closes the edit of a control that became hidden (187-189).
- The code involved is `NativeValueEditor` (plugins/DualResonator/NativeValueEditor.*, `ParameterControl::nativeEditorHandle()`).
- **Recommendation:**
  - **(a)** Keep `NativeValueEditor` and parent its EDIT HWND to the Visage native view's HWND (or the host editor's peer), placed at the model's `valueBounds` × scale. This keeps the IME, accessibility and clipboard behaviour the owner explicitly asked for, and the test passes unchanged.
  - **(b)** If you switch to Visage's own `TextEditor`, these tests must be rewritten and the native-EDIT requirement must be explicitly retired by the owner. Option (a) is safer.
  - Either way, the timer-driven "hidden → close edit" logic must stay in the model refresh.

## 8. Tooltips and accessibility

- **Tooltip check:** every control's tooltip is longer than 40 characters and doesn't contain `"Range:"` (ui_contract:385-392). The tooltip is read from `toggle()`, `combo()` or `slider()` depending on whether the parameter is Bool, Choice or other. Today a `juce::TooltipWindow` (350 ms) shows them (DualResonatorEditor.cpp:397; colours at ResonatorLookAndFeel.cpp:43-45).
  - **Recommendation:** store the tooltip on the model, assert `model.tooltip()`, and draw tooltip overlays in Visage with the same 350 ms delay.
- **Accessibility:** no test checks it. JUCE Components currently give some screen-reader support for free, and a single Visage GPU view gives none.
  - **Recommendation:** add a JUCE `AccessibilityHandler` on the host editor that exposes each model control as a virtual child (name = title, value = `displayText`, role from style), or document this as a known regression.
  - Keeping the native EDIT (option (a) in section 7) keeps text-entry accessibility.

## 9. Skin and editor state

- Skin and palette are per instance: `setSkin(1)` changes `palette().canvas`, the other instance is unaffected (ui_contract:200-208).
- Skin is saved in host state under `EDITOR_UI`, never in APVTS (230) and never in presets:
  - a preset load must not change skin or width (218-222);
  - a corrupt preference value is clamped to skin 1 and 1080×720 (231-233).
- Code: DualResonatorProcessor.cpp:221-230, 273. The timer syncs the skin from the processor (DualResonatorEditor.cpp:435-436).
- **Recommendation:**
  - The processor side needs no change.
  - Keep `getSkin()`, `setSkin()` and `palette()` on the editor. `ResonatorPalette` becomes the source of the Visage theme and colour tokens.
  - Two Visage editors in one process must not share global theme state. Watch out for Visage static palettes or singletons.
  - The Mutable Instruments/Arturia redesign can add skins, but `jlimit(0,1,…)` and the two names `graphite`/`porcelain` are part of the contract (screenshot names at :436, clamping at :233).

## 10. UI must never change audio

- 2 routings × 192 blocks: switching skin, section, string and size every 16 blocks, while comparing against a reference processor with no editor, must give bit-identical output (ui_contract:332-369).
- **Recommendation:** Visage rendering and its event thread must never write to processor state except through parameter gestures. No GPU work on the audio thread. Don't let bgfx initialisation call the processor.

## 11. Test-facing editor API to keep, with new or changed members

| Status | Members |
|---|---|
| Keep | `showEnginePage(bool)`, `showSection(bool, int)`, `selectString(int)`, `selectedString()`, `setSkin`, `getSkin`, `palette()` (DualResonatorEditor.h:12-18) |
| New | `controls()` / `findControl(id)` returning the model, and `renderSnapshot(scale)` |
| Keep | `ParameterControl` API on the model: `parameterId`, `commitText`, `beginEdit`, `cancelEdit`, `displayText`, `hasInputError`, `valueBounds`, `nativeEditorHandle`, `refreshChoice`, `isVisible`, `isEnabled`, `getBounds`, `getX` (ParameterControl.h:17-26) |
| Replace | `slider()`, `combo()` and `toggle()` with `style()`, `doubleClickDefault()`, choice items and `tooltip()` |

The test pass messages, "PASS: 54 fixed-size snapshots, 88 unique controls reachable, 100 stable parameter identities" (ui_contract:505) and the final PASS line (518), make good acceptance criteria for the migration.
