# Visage (VitalAudio/visage): research report for moving the MASTER SPARK UI from JUCE to Visage

Sources: a shallow clone of `https://github.com/VitalAudio/visage` at commit `f5b6292` (2026-11-15), read under `E:\_visage_research\visage\`; the GitHub issue tracker; and two community JUCE+Visage repos. WebSearch didn't work in this environment (it returned an API error), so I found community projects through GitHub's repository search pages only. Some JUCE+Visage projects may have been missed.

## 1. Version, status, license
- **License:** MIT (Copyright Vital Audio, LLC).
- **Tags:** `v0.1.0` (2026-10-10) and `v1.0.0` (2026-11-02, commit `5754ff8`). The GitHub Releases page is empty, and `CMakeLists.txt` still says `project(visage VERSION 0.1.0)`.
- **Activity:** very active, with many commits a day in Oct–Nov 2026. The public API is still changing; the repo's `AGENTS.md` says "Public API changes are breaking for users".
- **Rendering backend changed recently (important).** bgfx is gone. Commit `575daef` (2026-10-29) is "Replaced bgfx with the GPU layer on every platform and paced frames off the UI thread". `AGENTS.md` now says "There is no bgfx". Older guides and bridge code that talk about bgfx (including the APC bridge in section 9) describe the old internals.
- **Docs:** there are no API docs. `https://visage.dev` returns 404 at the root, though the README links demos under `visage.dev/examples/`. The headers, `examples/` and `AGENTS.md` are the documentation.

## 2. Build integration
- CMake 3.17+ and C++20 are required.
- The main target is the static library `visage` (`add_library(visage STATIC`). Upstream defines no `visage::visage` alias, so a project that wants that name has to add the alias itself.
- Include the amalgamated headers: `<visage/app.h>`, `<visage/ui.h>`, `<visage/graphics.h>`, `<visage/widgets.h>`, `<visage/windowing.h>`, `<visage/utils.h>`.
- **Options:**
  - `VISAGE_AMALGAMATED_BUILD` (ON), `VISAGE_ENABLE_WIDGETS` (ON).
  - `VISAGE_BUILD_EXAMPLES` / `VISAGE_BUILD_TESTS` (ON only when Visage is the top-level project).
  - `VISAGE_LIVE_SHADERS`, `VISAGE_ADDRESS_SANITIZER`, `VISAGE_ENABLE_GRAPHICS_DEBUG_LOGGING`.
  - `VISAGE_SHADER_COMPILER` (path to a prebuilt `shader_compiler`), `VISAGE_APPLICATION_NAME` (default window title).
- **Dependencies fetched with FetchContent:**
  - freetype `VER-2-14-1`
  - glslang and SPIRV-Cross, used by the in-tree `shader_compiler` that runs at build time
  - Vulkan-Headers `v1.4.341` on Linux, if not installed
  - Fontconfig is required on Linux.
- **Windows system libraries linked:** `d2d1 dwrite Windowscodecs d3d11 dxgi d3dcompiler`, with `WINVER/_WIN32_WINNT=0x0A00`.
- **Backends:** Windows uses Direct3D11 (`gpu_d3d11.cpp`), macOS uses Metal, Linux uses Vulkan (X11 or Wayland, chosen with `VISAGE_WINDOWING`), and the web uses WebGL2. There is no OpenGL backend for desktop.
- **Assets:** `add_embedded_resources(target "header.h" "namespace" "${FILES}")` from `visage_file_embed`. The examples embed fonts, icons and images this way.
- **PIC for plugins:** `CMAKE_POSITION_INDEPENDENT_CODE` is now forced ON unless the parent project defines it (line 12). Issue #32 hit `-fPIC` link errors in a JUCE plugin on Linux; commit `13db658` fixed it.
- **Windows build gotcha (from `AGENTS.md`):** the first configure of a fresh Visual Studio build directory can fail inside the spirv_cross FetchContent sub-build. Re-running configure works, and Ninja is unaffected.

## 3. Core classes

### `visage::Frame` (`visage_ui/frame.h`)
- **Virtual overrides:** `draw(Canvas&)`, `resized()`, `init()`, `destroy()`, `dpiChanged()`, `visibilityChanged()`, `hierarchyChanged()`, `focusChanged(bool is_focused, bool was_clicked)`.
- **Mouse:** `mouseEnter/mouseExit/mouseDown/mouseUp/mouseMove/mouseDrag(const MouseEvent&)`, `bool mouseWheel(const MouseEvent&)`.
- **Keyboard and text:** `bool keyPress/keyRelease(const KeyEvent&)`, `receivesTextInput()`, `textInput(const std::string&)`.
- **File drag and drop:** `receivesDragDropFiles()`, `dropFiles(...)`.
- **Callback alternatives:** `onDraw()`, `onResize()`, `onMouseDown()`, `onKeyPress()`, `onDpiChange()`, `onFocusChange()` and the like. Each returns a `CallbackList`.
- **Children:** `addChild(Frame*)` / `addChild(Frame&)` don't take ownership; `addChild(std::unique_ptr<Frame>)` does. Also `removeChild`.
- **Geometry:** `setBounds(x,y,w,h)` in logical pixels relative to the parent, `setNativeBounds`, `width()/height()`, `nativeWidth()`, `localBounds()`.
- **Redraw:** `redraw()`, `redrawAll()`.
- **Effects and layering:** `setCached(bool)`, `setAlphaTransparency(float)`, `setBlurRadius(float)`, `setPostEffect(PostEffect*)`, `setBackdropEffect(PostEffect*)`, `setLayerBlendMode(BlendMode)`, `setMaskType` / `onDrawMask()`, `setOnTop`.
- **Input routing:** `setAcceptsKeystrokes`, `setIgnoresMouseEvents(bool, bool pass_to_children)`, `setReceiveChildMouseEvents`, `requestKeyboardFocus()`, `takeMouseDrag()`, `setMouseRelativeMode(bool)` (useful for infinite-drag knobs), `setCursorStyle`, clipboard access.
- **Undo:** `addUndoableAction()`, `triggerUndo()` / `triggerRedo()`.

### `visage::Canvas` (`visage_graphics/canvas.h`)
- **Brush:** `setColor(0xAARRGGBB | Color | Brush | theme::ColorId)`, `setBlendedColor(from, to, t)`, `setBlendMode(BlendMode)`.
- **Shapes:**
  - `fill(x,y,w,h)`, `rectangle`, `rectangleBorder`, `roundedRectangle(x,y,w,h,rounding)`, `roundedRectangleBorder`, `left/right/top/bottomRoundedRectangle`, `rectangleShadow`, `roundedRectangleShadow`
  - `circle(x,y,width)`, `fadeCircle`, `ring(x,y,width,thickness)`, `squircle`, `squircleBorder`, `superEllipse`, `diamond`
  - `arc(x,y,width,thickness,center_radians,radians,rounded)`, `roundedArc`, `flatArc`, `roundedArcShadow`, `flatArcShadow`
  - `segment(ax,ay,bx,by,thickness,rounded)`, `quadratic(...)`
  - `triangle*` variants
- **Paths:** `fill(const Path&, ...)`, `stroke(const Path&, ...)`. `Path` has `moveTo`, `lineTo`, `quadraticTo`, `bezierTo`, `arcTo`, `addRoundedRectangle`, `addCircle`, `loadSvgPath`, `combine`, `offset`, `stroke(width, Join, EndCap ...)`, `rotate`, `transformed`. The README also lists dashes.
- **Text:** `text(const String&, const Font&, Font::Justification, x,y,w,h, Direction)`. `Font(size, EmbeddedFile)`, `Font(size, data, size)` and `Font(size, file_path)` are the constructors; `withSize()` and `withDpiScale()` derive variants. Justification values are `kCenter/kLeft/kRight/kTop/kBottom/kTopLeft...`.
- **Images, SVG, shaders, data plots:** `image(...)`, `svg(...)` (the quick path ignores opacity, clip and mask; use `SvgFrame` for full SVG), `shader(Shader*, ...)`, `graphLine/graphFill(GraphData...)`, `heatMap`.
- **State and clipping:** `saveState/restoreState`, `setPosition`, `setClampBounds/trimClampBounds`.
- **Time and other:** `time()`, `deltaTime()`, `frameCount()`, `setDithering`, `takeScreenshot()`.
- **Gradients:** `Brush::solid/horizontal/vertical/linear/radial(...)`, plus `Gradient` with `addColorStop`, `fromSampleFunction`, `setRepeat`, `setReflect`.
- **`BlendMode` values:** `Opaque, Alpha, Add, Sub, Mult, MaskAdd, MaskRemove, MaskMult`.
- **Post effects (`post_effects.h`):**
  - `BlurPostEffect::setBlurRadius`
  - `BloomPostEffect::setBloomSize` / `setBloomIntensity`
  - `ShaderPostEffect::setUniformValue`
  - The README also lists backdrop effects such as frosted glass.
- **Animation (`animation.h`):** `Animation<T>` with `kLinear/kEaseIn/kEaseOut/kEaseInOut` easing, `target(bool)`, `setAnimationTime(ms)`, `isAnimating()`.

### Layout (`visage_ui/layout.h`)
Flexbox-style. Turn it on with `frame.setFlexLayout(true)` and configure it through `frame.layout()`:
- `setFlexRows`, `setFlexGrow`, `setFlexShrink`, `setFlexGap`, `setFlexWrap`
- `setFlexItemAlignment` / `setFlexSelfAlignment` (`ItemAlignment`), `setFlexWrapAlignment`
- `setMargin*`, `setPadding*`, `setDimensions` / `setWidth` / `setHeight`
- Sizes are `Dimension`s with literals `_px`, `_npx`, `_vw`, `_vh`, `_vmin` from `visage::dimension`.

### Theming (`visage_graphics/theme.h`, `palette.h`)
- Declare colors and values with `VISAGE_THEME_COLOR(Name, 0xff...)` and `VISAGE_THEME_VALUE(Name, v)`. `VISAGE_THEME_DEFINE_*` / `VISAGE_THEME_IMPLEMENT_*` cover class scope, and `VISAGE_THEME_PALETTE_OVERRIDE(name)` declares an override.
- Apply a palette to a frame tree with `Frame::setPalette(Palette*)` and `setPaletteOverride(theme::OverrideId)`.
- `Palette` provides `setColor(ColorId, Color|Brush)`, `setValue(ValueId, float)`, `initWithDefaults()`, `encode()/decode()`.
- In drawing code, use `canvas.setColor(ColorId)`, `canvas.value(ValueId)` and `frame.paletteValue(ValueId)`.
- `PaletteColorEditor` / `PaletteValueEditor` widgets can edit a theme live.

### Built-in widgets
- **`visage_widgets`:**
  - Buttons: `Button`, `UiButton`, `IconButton`, `ToggleButton`, `ToggleIconButton`, `ToggleTextButton` (`onToggle`, `setToggled`, `setToggledAndNotify`, `setUndoable`)
  - `TextEditor` (derives from `ScrollableFrame`; `onTextChange`, `onEnterKey`, `onEscapeKey`, `setNumberEntry`, `setMultiLine`, `setPassword`, `setMaxCharacters`, `setFilteredCharacters`, `setDefaultText`)
  - `GraphLine`, `BarList`, `HeatMap`, `ColorPicker`, `ShaderQuad`, `ShaderEditor`, `PaletteColorEditor/ValueEditor`
- **`visage_ui`:** `ScrollBar`, `ScrollableFrame`, `PopupMenu` (`addOption`, `addSubMenu`, `addBreak`, `show(Frame* source, Point)`, `withFont`), `ValueDisplay`, `SvgFrame`, `UndoHistory`.
- **There is no slider, knob, or dial.** I searched every header for those class names and found none. All of MASTER SPARK's knobs, sliders, XY pads and similar controls have to be written as custom `Frame`s.

### DPI
- Coordinates are logical pixels, scaled by `dpiScale()`. `Window` has `convertToNative` / `convertToLogical`.
- Win32 windows are per-monitor DPI aware (`DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2`, falling back to `PER_MONITOR_AWARE`) and handle `WM_DPICHANGED`.

### Redraw model and threading
- Frames are retained, and only frames marked dirty with `redraw()` are redrawn. To animate, call `redraw()` from inside `draw()`, as the examples do.
- On Win32 a `VBlankThread` (DXGI `WaitForVBlank`) paces frames off the UI thread. The window procedure then calls `drawCallback(...)` on the UI thread when the window is painted, so drawing is still main-thread.
- Frames, canvases and windows all belong to the main event thread. Use `visage::runOnEventThread(std::function<void()>)` from other threads, and `EventTimer` (`startTimer(ms)`, `timerCallback()`) for timers.

## 4. Hosting in a plugin: the official pattern
- **Root classes (`visage_app/application_editor.h`, `application_window.h`):** `ApplicationEditor` is the root frame and provides `addToWindow(Window*)`, `removeFromWindow()`, `onWindowContentsResized()`, `setFixedAspectRatio`, `setMinimumDimensions`, `adjustWindowDimensions`. `ApplicationWindow` derives from it and owns a native window: `show(void* parent_window)`, `show(w, h, parent)`, `close()`, `setWindowDimensions`, `setNativeWindowDimensionsFromHost(w,h)`, `setWindowDimensionsFromHost(w,h)`.
- **Lower-level route:** `visage::createPluginWindow(width, height, void* parent_handle)` returns a `std::unique_ptr<Window>`.
- **Reference implementation:** `examples/ClapPlugin/clap_plugin.cpp`.
  1. `guiCreate`: `app_ = std::make_unique<visage::ApplicationWindow>(); app_->setWindowDimensions(80_vmin, 60_vmin);`
  2. `guiSetParent`: `app_->show(window->ptr);`
  3. `guiSetSize`: `setNativeWindowDimensionsFromHost(w,h)` on Windows and Linux, `setWindowDimensionsFromHost` on macOS. macOS works in logical points; the others in native pixels.
  4. `onWindowContentsResized() = [this]{ _host.guiRequestResize(...); }`
  5. `guiDestroy`: `app_->close(); app_ = nullptr;`
  6. Linux only: the posix fd goes through `window()->processPluginFdEvents()`.
- **What the Win32 plugin window does:**
  - Creates a `WS_CHILD` window under the host HWND.
  - Subclasses the parent (`SetWindowSubclass`).
  - Installs a `WH_GETMESSAGE` hook to grab keys and characters while a text editor has focus, forwarding unused keys to the parent.
  - Takes its initial DPI from the parent's monitor.
  - Recent fixes: commits `a297ef4`, `b9c91ce`, `51f6df8`, `639facb`, `8a64146` (separate theme ids, caches and timers between several Visage plugins in one host), `28d8926` (graphics context leak on unload).

## 5. JUCE integration (no official support)
- **The maintainer won't support JUCE.** mtytel closed issue #47 in January 2026 with "Closing this because I don't plan to support JUCE integration." There is no official `juce-visage` module. A contributor's `JuceVisageBridge` was never merged.
- **Pattern A, child window (simplest, uses the GPU swap chain).** From ZL-Audio/ZLVisageTest (`E:\_visage_research\zlvisagetest\source\PluginEditor.cpp`, March 2025, written against the pre-bgfx-removal API):
  - The editor is a `juce::AudioProcessorEditor` + `AsyncUpdater` and holds a `visage::ApplicationWindow` subclass.
  - `parentHierarchyChanged()`: `if (getPeer()) { window.show(0, 0, getPeer()->getNativeHandle()); triggerAsyncUpdate(); }`
  - `resized()`: `window.setWindowDimensions(w, h)`
  - Translated to the current API, attach with `show(w, h, getPeer()->getNativeHandle())`, push size changes with `setWindowDimensionsFromHost` / `setNativeWindowDimensionsFromHost`, and call `close()` in the editor destructor.
  - Caveats:
    - The child HWND sits at (0,0) of the *peer*, not the editor component, which is fine when the editor fills the peer.
    - JUCE and Visage both process the same messages, so DPI mismatches between JUCE scaling and Visage's per-monitor awareness are possible.
    - Issue #47 found that `show()` must run before child frames are added, or rendering glitches (magenta flash, dark bar) appear in secondary JUCE windows.
- **Pattern B, windowless canvas blitted into JUCE (avoid).** From Noizefield/audio-plugin-coder `common/VisageJuceHost.h` (`E:\_visage_research\apc\common\VisageJuceHost.h`), used by kakachaDev/erosionfx:
  - `Renderer::instance().initialize(nullptr, nullptr)`, then `canvas_->setWindowless(w, h)` and a hand-rolled `FrameEventHandler` / `drawStaleFrames()` loop, driven by a 60 Hz `juce::Timer`.
  - Each frame does `canvas_->takeScreenshot()`, swizzles RGBA to BGRA into a `juce::Image`, and paints it with `drawImageWithin`. JUCE mouse events are forwarded by building `visage::MouseEvent`s by hand.
  - Its comments say a real swap chain on a JUCE-owned HWND "initializes but never displays (verified black screen)". It also needs adaptive raster-quality hacks because the GPU-to-CPU readback starves the message thread.
  - It reaches into near-internal API (`frame->region()`, `canvas.addRegion`), its comments still describe bgfx, and it doesn't forward keyboard or wheel input.
  - It is a fallback only, not a recommendation.
- **Recommendation for MASTER SPARK (my judgement, not tested):** use Pattern A against a pinned Visage commit, with `ApplicationWindow::show(w, h, peerHandle)`. If you can drop JUCE's editor, a CLAP or VST3 wrapper that hands the host's parent window straight to Visage, as the CLAP example does, is the path upstream actually tests.

## 6. Parameter binding
Visage has no APVTS equivalent. The usual approach, as erosionfx does it:
- **UI to DSP:** each custom control exposes a callback, `onValueChange(float value01)` → `param->setValueNotifyingHost(v)`. Wrap the drag in `beginChangeGesture()` / `endChangeGesture()` on `mouseDown` / `mouseUp`.
- **DSP or host to UI:**
  - poll `apvts.getRawParameterValue(id)->load()` from a JUCE `Timer` or a Visage `EventTimer`, or
  - use a `juce::AudioProcessorParameter::Listener` that hops to the UI thread with `visage::runOnEventThread` (or `juce::MessageManager::callAsync`), then sets the control value and calls `redraw()`.
- Never touch frames from the audio thread.
- Visage's undo (`ButtonChangeAction`, `UndoHistory`) is separate from the host's undo; leave it off for parameter controls.

## 7. Resizing in hosts
- Visage side: `ApplicationEditor::setFixedAspectRatio`, `setMinimumDimensions`, `adjustWindowDimensions(int*,int*,bool,bool)` (maps to CLAP `guiAdjustSize`), and `onWindowContentsResized`, which tells the host the UI wants a new size.
- On Win32 the plugin window passes the host's `WM_SIZING` on after adjusting it, and lets the host handle its own `WM_DPICHANGED` (covered by tests in `visage_app/tests/win32_plugin_window_tests.cpp`).
- Inside JUCE, `AudioProcessorEditor::resized()` drives the size and pushes it to Visage. Commit `5dc3b61` notes that window-driven resizes no longer report through `onWindowContentsResized`.

## 8. Windows-specific gotchas
- Rendering is D3D11 only. DXGI vblank pacing runs on a separate thread, and frames are skipped while presents back up.
- An open source TODO in `handleHookedMessage` says the plugin window "doesn't scale right if you resize the windows using a key command and parent window was not dpi aware".
- In DPI-unaware hosts, the plugin window starts at whatever DPI Windows gives it (there is a test for this).
- The global `WH_GETMESSAGE` hook is per thread, so it interacts with how the host routes keys.
- Older closed bugs: #44 (crash resizing on Windows 11) and #39 (an NTDDI_VERSION/WRL build error, now fixed with the defines).

## 9. Known limitations
- **Accessibility:** no accessibility support on any platform. Searching for accessibility, UIA and NSAccessibility matched nothing.
- **IME:** macOS implements `NSTextInputClient` (`setMarkedText`). Win32 code has no `WM_IME_*` or `Imm*` handling, only `WM_CHAR`, so CJK composition in the Windows `TextEditor` is probably limited. I haven't tested this, but it matters for a Chinese-speaking team.
- **Text input in DAWs:** it works through the keyboard hook. Open PR #81 ("Fix keyboard handling when Visage is hosted inside a plugin on macOS") and merged PR #123 (accent picker) show this is still being fixed on macOS.
- **Other gaps:**
  - no knob or slider widgets
  - no file picker (open issue #22)
  - no iOS support (open issue #65)
  - letter spacing can't be adjusted (open issue #87)
  - no official JUCE support
  - API not stable yet, so pin a commit or tag (`v1.0.0` = `5754ff8`, or the current `f5b6292`)

## Local research copies (outside the project)
- `E:\_visage_research\visage\` (upstream source and headers)
- `E:\_visage_research\visage_hist\` (full git history, blob-less)
- `E:\_visage_research\zlvisagetest\` (Pattern A example)
- `E:\_visage_research\erosionfx\` and `E:\_visage_research\apc\common\VisageJuceHost.h` (Pattern B example)

Cited URLs:
- https://github.com/VitalAudio/visage
- https://github.com/VitalAudio/visage/issues/47
- https://github.com/VitalAudio/visage/issues/32
- https://github.com/VitalAudio/visage/issues?q=juce
- https://github.com/ZL-Audio/ZLVisageTest
- https://github.com/kakachaDev/erosionfx
- https://github.com/Noizefield/audio-plugin-coder
