# Visage reference for the MASTER SPARK UI migration (checked against source)

**How this was checked:** I read the local clone `E:\_visage_research\visage\` at commit `f5b6292` (2026-11-15). The GitHub commits page shows the same commit as current `main` (checked 2026-11-20). I read the tags and commit hashes from `E:\_visage_research\visage_hist\`, and issue #47 from github.com. I did not compile or run anything.

## A. Claims that check out

**Version and build**
- **Tags:** `v0.1.0` is `7654e32`; `v1.0.0` is `5754ff8` (2026-11-02). `CMakeLists.txt` still says `project(visage VERSION 0.1.0)`.
- **bgfx is gone:** commit `575daef` replaced it. `AGENTS.md` says "There is no bgfx", "changes are breaking for users", and warns about the spirv_cross failure on a fresh Visual Studio configure.
- **CMake basics:**
  - Requires CMake 3.17.
  - The target is `add_library(visage STATIC ...)` with no alias.
  - It uses `target_compile_features(visage PUBLIC cxx_std_20)`.
  - It sets `CMAKE_POSITION_INDEPENDENT_CODE` ON only when the parent hasn't defined it. Commit `13db658` is that fix.
  - The options `VISAGE_AMALGAMATED_BUILD`, `VISAGE_ENABLE_WIDGETS`, `VISAGE_LIVE_SHADERS`, `VISAGE_ADDRESS_SANITIZER`, `VISAGE_ENABLE_GRAPHICS_DEBUG_LOGGING` and `VISAGE_APPLICATION_NAME` all exist.
  - `VISAGE_BUILD_EXAMPLES` and `VISAGE_BUILD_TESTS` are ON only when Visage is the top-level project.
- **Dependencies:**
  - freetype `VER-2-14-1`
  - Vulkan-Headers `v1.4.341`
  - glslang and SPIRV-Cross `vulkan-sdk-1.4.341.0`
  - Fontconfig is required on Linux.
- **Windows:** links `d2d1 dwrite Windowscodecs d3d11 dxgi d3dcompiler` and sets `WINVER=0x0A00`.
- **Assets:** `add_embedded_resources(target "header.h" "namespace" "${FILES}")` exists in `visage_file_embed`.

**Frame (`visage_ui/frame.h`)**
- Every virtual override and event signature listed in the report is correct.
- The `on*()` accessors exist, plus `onChildBoundsChanged`, `onChildAdded`, `onChildRemoved`, `onVisibilityChange`, `onHierarchyChange`, `onMouseEnter/Exit/Up/Move/Drag/Wheel`, `onKeyRelease` and `onTextInput`.
- The three `addChild` overloads, `removeChild`, `setBounds`, `setNativeBounds`, `localBounds` and `nativeWidth` match.
- So do `redraw`/`redrawAll`, `setCached`, `setAlphaTransparency`, `setBlurRadius`, `setPostEffect`, `setBackdropEffect`, `setLayerBlendMode`, `setMaskType`/`onDrawMask` and `setOnTop`.
- So do `setAcceptsKeystrokes`, `setIgnoresMouseEvents(bool ignore, bool pass_to_children)`, `setReceiveChildMouseEvents`, `requestKeyboardFocus`, `takeMouseDrag`, `setMouseRelativeMode`, `setCursorStyle`, `readClipboardText`/`setClipboardText`, `addUndoableAction`, `triggerUndo`/`triggerRedo`, `setPalette`, `setPaletteOverride` and `paletteValue`.

**Canvas, text, paths and effects**
- Every Canvas shape method listed exists, with the argument order the report gives.
- The text call is `text(const String&, const Font&, Font::Justification, x, y, w, h, Direction dir = Direction::Up)`.
- The Font constructors exist, plus `withSize` and `withDpiScale`.
- `svg()` has the quick-path caveat in a source comment: it ignores opacity, clip paths and masks.
- `shader`, `graphLine`, `graphFill`, `heatMap`, `image`, `saveState`/`restoreState`, `setPosition`, `setClampBounds`/`trimClampBounds`, `time`, `deltaTime`, `frameCount`, `setDithering` and `takeScreenshot` all exist.
- `BlendMode` is exactly `Opaque, Alpha, Add, Sub, Mult, MaskAdd, MaskRemove, MaskMult`.
- `Brush::solid/horizontal/vertical/linear/radial` exist, as do Gradient's `addColorStop`, `fromSampleFunction`, `setRepeat` and `setReflect`.
- `BlurPostEffect::setBlurRadius`, `BloomPostEffect::setBloomSize`/`setBloomIntensity` and `ShaderPostEffect::setUniformValue` exist.
- `Animation<T>` is a template with `kLinear, kEaseIn, kEaseOut, kEaseInOut`, `target`, `setAnimationTime(int ms)` and `isAnimating`.

**Layout and theming**
- The Layout setters are as listed, and `Frame::setFlexLayout` calls `layout().setFlex`.
- The size literals `_px`, `_npx`, `_vw`, `_vh` and `_vmin` exist in `visage::dimension`.
- All the theme macros exist.
- `Palette` has `setColor(ColorId, Color|Brush)`, `setValue`, `initWithDefaults` and `encode`/`decode`.

**Widgets**
- The listed buttons, `TextEditor` and its setters, and `GraphLine`, `BarList`, `HeatMap`, `ColorPicker`, `ShaderQuad`, `ShaderEditor`, `PaletteColorEditor`/`PaletteValueEditor`, `ScrollBar`, `ScrollableFrame`, `PopupMenu`, `ValueDisplay`, `SvgFrame` and `UndoHistory` all exist.
- There is **no Slider, Knob, Dial or Rotary class** in any `visage_*` header. I searched again and found none.

**App, windowing and threading**
- `ApplicationEditor` and `ApplicationWindow` have the members listed.
- `EventTimer` (`startTimer(int ms)`, virtual `timerCallback()`) and `runOnEventThread` are in `visage_ui/events.h`.
- **Win32:**
  - The plugin window is created with `WS_CHILD`.
  - It subclasses the parent with `SetWindowSubclass`.
  - It installs a `WH_GETMESSAGE` hook.
  - It takes its starting DPI from the parent's monitor (`MonitorFromWindow(parent, ...)`).
  - DPI awareness is `PER_MONITOR_AWARE_V2` with `PER_MONITOR_AWARE` as the fallback, and it handles `WM_DPICHANGED`.
  - `VBlankThread` uses `WaitForVBlank`.
  - The TODO in `handleHookedMessage` exists.
  - There is no `WM_IME_*` or `Imm*` code.
- **CLAP example:**
  - `guiCreate` calls `make_unique<ApplicationWindow>()` and `setWindowDimensions(80_vmin, 60_vmin)`.
  - `guiSetParent` calls `show(window->ptr)`.
  - `guiSetSize` uses `setWindowDimensionsFromHost` on macOS and `setNativeWindowDimensionsFromHost` elsewhere.
  - `onWindowContentsResized` calls `guiRequestResize`, and `guiAdjustSize` calls `adjustWindowDimensions`.
  - `guiDestroy` does `close(); app_ = nullptr;`.
  - On Linux, `processPluginFdEvents()` is called from the posix fd callback.
- **Commits:** `5dc3b61` and `28d8926` mean what the report says.
- **Issue #47:** mtytel closed it on 2026-01-22 with "Closing this because I don't plan to support JUCE integration". The `JuceVisageBridge` commits were never merged.

## B. Claims that are wrong or imprecise

1. **Linux backend choice.** There is no CMake option called `VISAGE_WINDOWING`. It is a **runtime environment variable** (`getenv("VISAGE_WINDOWING")`, value `x11` or `wayland`). The CMake option is `VISAGE_WAYLAND` (default ON).
2. **Shader compiler variable.** Setting `VISAGE_SHADER_COMPILER` is correct (`embedded.cmake`). Internally Visage then sets the cache variables `VISAGE_SHADER_COMPILER_EXECUTABLE` and `VISAGE_SHADER_COMPILER_TARGET`. It builds a host `shader_compiler` itself if you don't provide one.
3. **`createPluginWindow` signature.** It is `createPluginWindow(const Dimension& width, const Dimension& height, void* parent_handle)`, not `int`s.
   - `ApplicationWindow::show(const Dimension& w, const Dimension& h, void* parent)` also takes `Dimension`s.
   - Other overloads: `show()`, `show(void*)`, `show(w, h)`, `show(x, y, w, h)`, `showMaximized()`, `hide()`, `isShowing()`, `runEventLoop()`.
4. **`setMouseRelativeMode`.** The bool parameter is named `visible` in the header, so its meaning isn't obvious. Check what it does on each platform before building infinite-drag knobs on it.
5. **The `WH_GETMESSAGE` hook is not global.** It is a **thread-local** hook (`GetCurrentThreadId()`). It is reference-counted across Visage windows and installed when the window is created, not only while a text editor has focus. After `f5b6292`, keys are routed to text input only while a text editor has focus.
6. **Issue #47 was macOS.** The reporter was on macOS 15.5 with JUCE 8.0.7, and the problems were in secondary JUCE windows (a `DocumentWindow` and a frameless `Component`). The show-before-adding-children finding comes from that setup. It has not been confirmed on Windows or inside a plugin editor.
7. **Reading `PopupMenu` correctly.** `PopupMenu` is not a `Frame`; it builds a `PopupMenuFrame`. The signatures are:
   - `addOption(int option_id, const String& name)`, which returns `PopupMenu&` for chaining with `.select(bool)`, `.enable(bool)` and `.withFont(...)`
   - `onSelection()` and `onCancel()` callbacks
   - `show(Frame* source, Point position = {kNotSet, kNotSet})`
8. **Reading `ValueDisplay` correctly.** It is declared in `visage_ui/popup_menu.h`. There is no separate header for it.
9. **Button callback.** `Button` has `onToggle()` with the signature `void(Button*, bool)`, as `notify` calls it. There is no separate `onClick`, so wire clicks through `onToggle` or `mouseUp`.
10. **Pattern A code (ZL).** The ZLVisageTest editor really does call `window.show(0, 0, getPeer()->getNativeHandle())` and `setWindowDimensions(...)` in `resized()`. That code predates the bgfx removal, so nothing about it is verified against the current API.

## C. Important things the report leaves out

**Callbacks.** `CallbackList<T>` (`visage_utils/events.h`):
- `list = fn` replaces the callbacks (it keeps the default virtual-dispatch callback where one is set).
- `list += fn` appends one.
- `connect(fn)` returns a RAII `CallbackConnection`.
- `Frame::listen(list, fn)` ties a connection to the frame's lifetime.
- Use `listen` or `connect` to subscribe to another frame's events. That avoids dangling lambdas when frames are destroyed.

**Who runs timers and posted callbacks.**
- `EventManager::checkEventTimers()` runs every `EventTimer` and drains the `runOnEventThread` queue.
- Its only non-test caller is the window's draw callback, set up in `ApplicationEditor::addToWindow` (`application_editor.cpp:176`). That callback fires when the window presents a frame.
- Consequence: `EventTimer` callbacks and `runOnEventThread` work only run while a Visage window is drawing. If the window is hidden or detached, posted parameter updates can stall.
- For DSP-to-UI updates in a JUCE host, `juce::MessageManager::callAsync` or a `juce::Timer`, followed by `frame.redraw()`, is the safer choice. Visage and JUCE share the same UI thread on Windows, so either is fine there.

**ApplicationEditor details.**
- `onShow`, `onHide` and `onCloseRequested` callbacks.
- `setWindowless(int w, int h)`, `drawWindow()` and `window()`.
- `setMinimumDimensions(float, float)`.
- `adjustWindowDimensions` has both `int*` and `uint32_t*` overloads.
- `isFixedAspectRatio()`, and `aspectRatio()` as a virtual.

**ApplicationWindow details.**
- `setTitle`, `setWindowOnTop`, `setWindowDecoration(Window::Decoration)` and `setNativeWindowDimensions(int, int)`.
- `setNativeWindowDimensionsFromHost` and `setWindowDimensionsFromHost` take `int`s. If no window exists yet, they fall back to setting the frame's own dimensions.

**Input and events.**
- **`MouseEvent` fields:**
  - positions: `position`, `relative_position`, `window_position`
  - buttons: `button_id`, `button_state`
  - modifiers and click count: `modifiers`, `repeat_click_count`
  - wheel: `wheel_delta_x/y`, `precise_wheel_delta_x/y`, `wheel_reversed`, `wheel_momentum`
- **`MouseEvent` helpers:** `isShiftDown`, `isAltDown`, `isMainModifier`, `isLeftButton`, `isRightButton`, `shouldTriggerPopup`, `relativeTo(frame)`.
- **`KeyEvent`:** `keyCode()`, the same modifier helpers, `isRepeat()`.
- **Fine-drag and reset gestures:** Shift-drag works through `isShiftDown()`. For double-click reset, check `repeatClickCount() == 2` in `mouseDown`.
- **More Frame virtuals:** `hitTest(Point)` returns `HitTestResult`, and there are drag-source hooks (`isDragDropSource`, `startDragDropSource`, `cleanupDragDropSource`). File drop also has `dragDropFileExtensionRegex`, `receivesMultipleDragDropFiles`, `dragFilesEnter` and `dragFilesExit`. These matter for sample or IR drop zones.
- **More Frame utilities:** `setVisible`, `setDrawing`, `findParent<T>()`, `positionInWindow()`, `relativeBounds(other)`, `setCursorVisible`, `aliveToken()`, `paletteColor(ColorId)` and `canUndo`/`canRedo`.

**Canvas details.**
- Coordinate arguments are templates, so each one takes a `float` or a `Dimension`.
- `setColor` accepts `0xAARRGGBB`, `Color`, `Brush` or `theme::ColorId`. There is also `setBrush`.
- `setBlendedColor(ColorId from, ColorId to, float t)` takes theme ids.
- `stroke(path, x, y, w, h, stroke_width, Join = Round, EndCap = Round, std::vector<float> dash_array = {}, float dash_offset = 0, float miter_limit)`. Dashes are built in, which is useful for modulation rings and comb visualisations.
- `shader(Shader*, x, y, w, h, const float* data, int data_w, int data_h = 1)` lets a custom shader read float data. That makes GPU spectrum and resonance displays possible (commit `ba0679e`).
- `fill(path, x, y)` is the overload that fills a path at its own bounding box.
- Other members: `setNativePixelScale` / `setLogicalPixelScale`, `color(ColorId)`, `value(ValueId)`.

**Path details.**
- `moveTo`, `lineTo`, `verticalTo`, `horizontalTo`, `close`, `quadraticTo`, `smoothQuadraticTo`, `bezierTo`, `smoothBezierTo`, `arcTo(rx, ry, rot, large, sweep, ...)`.
- `addRectangle`, `addRoundedRectangle(r | rx, ry | per-corner)`, `addEllipse`, `addCircle`.
- `combine(other, FillRule)`, `offset`, `stroke(width, Join, EndCap, ...)`.
- `scaled`/`scale`, `translated`/`translate`, `rotate`/`rotated`, `transform`/`transformed`, `reversed`, `setFillRule`, `length()`.

**Palette details.** Every `setColor` and `setValue` call has an `OverrideId` overload, which allows per-section themes (for example separate palettes for Resochord and ModalSynth). There are also `addColor` / `addBrush` / `setColorMap` for colour-index maps.

**Layout details.** `setFlexReverseDirection`, `setFlexWrapReverse`, and the `_vmax` literal. Enable the literals with `using namespace visage::dimension;`.

**Animation default.** The default constructor uses `kRegularTime` (80 ms), easing in with `kEaseIn` and out with `kEaseOut`. `kSlowTime` is 240 ms and `kFastTime` is 50 ms.

**Linking.**
- `visage` links its sub-libraries `PRIVATE`. The include directories (`SYSTEM PUBLIC`) are the source root plus the generated include directory. Consumers include `<visage/ui.h>` and the other amalgamated headers.
- `cxx_std_20` is `PUBLIC`, so the JUCE plugin target becomes C++20.
- The default symbol visibility is hidden.
- On macOS the default deployment target is 10.15 if you don't set one.

**JUCE on Windows: DPI units (my inference, not tested).**
- `setNativeWindowDimensionsFromHost` expects physical pixels.
- `AudioProcessorEditor::getWidth()` returns JUCE logical units.
- Pass `w * peer->getPlatformScaleFactor()` (or the editor's scale) rather than the raw width. Otherwise, resize the child HWND through `setWindowDimensionsFromHost` (logical) and check the result on 125% and 150% displays.
- On macOS, `getNativeHandle()` returns an `NSView*`, which is what `show(void*)` expects there.

## D. Consolidated reference for the migration plan

**Pinning and CMake**
- Pin `v1.0.0` (`5754ff8`) or `f5b6292`.
- `FetchContent` or `add_subdirectory(visage)`, then `target_link_libraries(MasterSpark PRIVATE visage)`. Add an alias yourself if you want `visage::visage`.
- C++20, Ninja preferred on Windows. Optionally point `-DVISAGE_SHADER_COMPILER=<path>` at a prebuilt compiler to speed up CI.
- Embed fonts and SVG assets with `add_embedded_resources(MasterSparkAssets "ms_assets.h" "ms::assets" "${FILES}")`, then use `Font(size, ms::assets::Font_ttf)` and `canvas.svg(EmbeddedFile, x, y, w, h)`.

**Graphics backends:** D3D11 on Windows, Metal on macOS, Vulkan on Linux (X11 or Wayland), WebGL2 on the web. There is no desktop OpenGL.

**Root and hosting**
- **Option 1 (recommended upstream path):** a CLAP/VST3 wrapper that hosts `visage::ApplicationWindow` directly, following `examples/ClapPlugin`.
- **Option 2 (JUCE editor, not officially supported):**
  1. The editor owns `std::unique_ptr<ApplicationWindow>`.
  2. In `parentHierarchyChanged()`, once there is a peer, call `show(Dimension w, Dimension h, getPeer()->getNativeHandle())`. Build the frame tree after `show()`; issue #47 needed that order on macOS.
  3. Make sure the editor fills the peer (the child window sits at the peer's (0,0)).
  4. Have `resized()` push the size, with the DPI caveat in section C.
  5. Call `close()` in the destructor.
- **Option 3 (avoid):** windowless rendering blitted into JUCE. It is slow, reads back from the GPU to the CPU every frame, and depends on internal API.

**Custom controls.** Knobs, sliders, XY pads, comb and mode displays, and the ADSR are all `Frame` subclasses:
- Draw with `draw(Canvas&)`, using `arc`/`roundedArc`, `ring`, `circle`, `segment`, `roundedRectangle`, `Path` + `stroke` with dashes, `graphLine`/`graphFill`, and `shader` with a data array for spectra.
- Handle input in `mouseDown`/`mouseDrag`/`mouseUp`/`mouseWheel`, checking `isShiftDown` for fine adjustment and `repeatClickCount` for double-click reset. `setMouseRelativeMode` needs checking first.
- Expose your own `CallbackList<void(float)>`.
- Animate with `Animation<float>` plus `redraw()` from `draw()`.

**Theme.**
- Declare `VISAGE_THEME_COLOR` / `VISAGE_THEME_VALUE` ids.
- Create one `Palette` on the root with `setPalette`.
- Give each module a sub-theme with `VISAGE_THEME_PALETTE_OVERRIDE`, `frame.setPaletteOverride`, and `palette.setColor(overrideId, colorId, ...)`.

**Parameters.**
- UI to host: `beginChangeGesture` on mouse down, `setValueNotifyingHost` while dragging, `endChangeGesture` on mouse up.
- Host to UI: poll from a `juce::Timer` or a listener plus `MessageManager::callAsync`, then set the control value and call `redraw()`. Don't rely on `EventTimer` or `runOnEventThread` while the window may not be drawing.
- Leave Visage's undo off for parameter controls.

**Built-ins you can reuse:**
- `ToggleTextButton` / `ToggleIconButton` (`onToggle(Button*, bool)`)
- `PopupMenu` (`addOption(id, name)`, `onSelection`, `show(this)`)
- `TextEditor` with `setNumberEntry` for value entry
- `ScrollableFrame`, `SvgFrame`, `GraphLine`, `HeatMap`
- `BloomPostEffect` / `BlurPostEffect` for glow and frosted panels

**Risks**
- No accessibility support.
- Probably no Win32 IME (no `WM_IME` code). This matters for Chinese text entry; plain ASCII and number fields are fine.
- No file picker (#22), no letter spacing (#87).
- The API is still breaking, and JUCE is unsupported.
- The Win32 TODO about DPI-unaware hosts resizing by key command.

Key local files:
- `E:\_visage_research\visage\visage_ui\frame.h`
- `E:\_visage_research\visage\visage_ui\events.h`
- `E:\_visage_research\visage\visage_graphics\canvas.h`
- `E:\_visage_research\visage\visage_graphics\path.h`
- `E:\_visage_research\visage\visage_graphics\palette.h`
- `E:\_visage_research\visage\visage_graphics\theme.h`
- `E:\_visage_research\visage\visage_ui\layout.h`
- `E:\_visage_research\visage\visage_app\application_editor.h`
- `E:\_visage_research\visage\visage_app\application_window.h`
- `E:\_visage_research\visage\visage_windowing\windowing.h`
- `E:\_visage_research\visage\visage_windowing\win32\windowing_win32.cpp`
- `E:\_visage_research\visage\examples\ClapPlugin\clap_plugin.cpp`
- `E:\_visage_research\visage\examples\ClapPlugin\clap_plugin.h`
- `E:\_visage_research\visage\visage_graphics\embedded.cmake`
- `E:\_visage_research\visage\CMakeLists.txt`
- `E:\_visage_research\zlvisagetest\source\PluginEditor.cpp`
