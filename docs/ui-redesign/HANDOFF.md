# MASTER SPARK 界面迁移交接文档

更新日期：2026-11-20。本文是继续这项工作所需的全部上下文，细节记录分布在下面的链接里。

| 文档 | 内容 |
|---|---|
| [visage-migration-plan.md](visage-migration-plan.md) | 迁移计划，以及 P1–P4 每阶段的完成记录（最权威） |
| [p0-visage-spike.md](p0-visage-spike.md) | P0 技术验证的构建手册与验收清单 |
| [mockups/master-spark-ui-v3.html](mockups/master-spark-ui-v3.html) | **定稿设计 v3**（Arturia 式数字界面 × MI 配色与纹理），导出图在 `mockups/png/v3-*.png` |
| [research/](research/) | 现有编辑器、参数、处理器、测试合同的调研，以及核对过源码的 Visage 参考（`visage-verified.md`） |

v1（`master-spark-ui.html`）和 v2（`master-spark-ui-v2.html`）是被否决的方向，只作参考：v2 的模拟质感负责人觉得不错，但最终方向要更数字化，MI 只借鉴配色与纹理。

## 1. 现状一句话

插件仍以 JUCE 编辑器为默认界面，行为与 0.6.24 一致。打开 CMake 选项 `MS_ENABLE_VISAGE` 后，同一个编辑器里可以叠加一个 Visage（GPU）渲染器：顶栏、预设浏览器、MASTER 列、状态栏和 Resochord 整页已经是 v3 设计并接上真实参数，ModalSynth 页仍是占位。

| 阶段 | 状态 | 内容 |
|---|---|---|
| P0 | ✅ | Visage 嵌入 JUCE 编辑器：自建子 HWND，由 `juce::HWNDComponent` 定位；离屏截图 |
| P1 | ✅ | 控件逻辑与布局抽离到框架无关的 `ui/model/`（`ControlModel` / `EditorModel`），JUCE 降为视图 |
| P2 | ✅ | v3 组件库 `ui/visage_shell/kit/`（不依赖 JUCE），`kit::Binding` 接口，`ControlModelBinding` 适配器 |
| P3 | ✅ | v3 外壳、`PresetLibrary`、处理器遥测（电平、GR、示波器、MIDI、CPU） |
| P4 | ✅ | v3 Resochord 页（弦主屏、PITCH、STRING 检查器、四个模块与小屏），每弦能量遥测 |
| **P5** | ⏳ 下一步 | v3 ModalSynth 页 |
| **P6** | ⏳ | 收尾：Visage 成为默认渲染器，删除 JUCE 视图，测试与截图迁移，无障碍，宿主 × DPI 矩阵 |

## 2. 构建与运行（Windows）

**工具链**：VS 2026（18.x）带 C++ 桌面负载和 Windows SDK 10.0.26100。用 VS 自带的 CMake 即可（`…\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin`）。本机只有 Windows PowerShell 5.1，没有 `pwsh`，所以构建脚本用 `powershell.exe -File` 调用。

**默认构建**（C++17，不带 Visage）：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ./scripts/build_source.ps1 -Generator 'Visual Studio 18 2026'
```

构建目录 `build/master-spark`，应得到 9/9 CTest 通过。

**Visage 构建**（C++20）：

```powershell
cmake -S . -B build/visage-p0 -G "Visual Studio 18 2026" -A x64 -DBUILD_TESTING=ON -DMS_ENABLE_VISAGE=ON
```

```powershell
cmake --build build/visage-p0 --config Release --parallel 4
```

```powershell
ctest --test-dir build/visage-p0 -C Release --output-on-failure
```

- 应得到 11/11 通过：多出 `visage_shell_snapshots` 和 `visage_kit_interaction`。
- 默认会拉取 Visage `f5b6292…`，这是 P0–P4 实际构建和测试过的提交。Visage 的 `v1.0.0` 标签没有测试过。也可以用 `-DMS_VISAGE_SOURCE_DIR=<本地 checkout>` 指向本地副本。
- 首次配置约 4–5 分钟（拉取 freetype、glslang、SPIRV-Cross，并编译 shader compiler）。

**运行 Visage 界面**：
- 设置环境变量 `$env:MASTER_SPARK_RENDERER='visage'` 后启动 `build/visage-p0/MiawyResonator_artefacts/Release/Standalone/MASTER SPARK.exe`，或者在 Settings → Renderer 里切换。
- 预设目录：`$env:MASTER_SPARK_PRESETS='<repo>/presets/0.6.7'`。
- `docs/ui-redesign/p3/capture-standalone.ps1 -Exe <exe> -Out <png>` 会启动程序、截取窗口后关闭。
- 离屏渲染：`MasterSparkVisageSnapshot.exe <输出目录>`，输出外壳 8 张 + 组件样板 4 张。

## 3. 代码地图

```
plugins/DualResonator/
  DualResonatorEditor.*         JUCE 编辑器 = EditorModel 的 JUCE 视图 + VisageHostComponent 宿主
  ParameterControl.*            单个控件的 JUCE 视图（含原生 Win32 EDIT）
  PresetLibrary.*               预设扫描（manifest.json 标签）、切换、载入
  DualResonatorProcessor.*      新增 Telemetry/readTelemetry/readScope（只读遥测）
  ui/model/ControlModel.*       单个控件：文本、解析、gesture、tooltip、选项、布局状态（不依赖 GUI）
  ui/model/EditorModel.*        88 个控件、导航、显示/启用规则、布局（目前是 JUCE 坐标）
  ui/ControlModelBinding.*      ControlModel → kit::Binding 适配（插件侧唯一同时接触两边的地方）
  ui/VisageHostComponent.*      子 HWND + VisageView；绑定、遥测、预设库、原生 EDIT
  ui/visage_shell/VisageView.*  框架边界：ShellInfo / ShellLive / ShellBindings / ShellCallbacks
  ui/visage_shell/Shell.*       v3 外壳（顶栏、MASTER、状态栏、ModalSynth 占位）
  ui/visage_shell/ResochordPage.cpp   v3 Resochord 页
  ui/visage_shell/kit/          Theme / Painter / Binding / Widgets / KitBoard（v3 组件库）
src/dsp/Resochord.*             新增 takeCombPeak（每弦能量，纯观测）
src/dsp/OutputLimiter.h         新增 gain()（只读）
tools/visage_snapshot/          离屏截图（CTest visage_shell_snapshots）
tools/visage_kit_test/          无窗口交互合同（CTest visage_kit_interaction，24 项）
```

## 4. 必须守住的约定

1. **`EditorModel` 是唯一的真值来源。** JUCE 视图和 Visage 页面都从它读取可见、启用和文本，任何新规则都写进模型。
2. **组件库不依赖 JUCE**（`MasterSparkVisageUi` 只链接 visage）。参数一律通过 `kit::Binding` 访问，插件侧用 `ControlModelBinding`。
3. **gesture 合同**：一次拖动只发一对 begin/end；gesture 之外不写参数；禁用的控件不响应。跟随选中弦的代理在 begin 时锁定目标。这些由 `visage_kit_interaction` 和 `kitBindingContract` 守护。
4. **遥测只读**：音频线程以 relaxed 方式写入，不参与处理；UI 合同的音频不变性测试会逐采样比对。
5. **默认构建零影响**：所有 Visage 代码都在 `MS_ENABLE_VISAGE` 之后，SemiBold 字体也只在 Visage 构建中嵌入。
6. **数值文本输入始终用原生 Win32 EDIT**（IME、剪贴板）。解析统一走 `ControlModel::commitText`。
7. **设计坐标为 1080×720**，并且等于编辑器的逻辑坐标。`KitContext::k` 负责缩放。新页面的坐标照抄 v3 HTML。

## 5. 下一步：P5（v3 ModalSynth 页）

依据：v3 第 02 张（`mockups/png/v3-modal-*.png`），HTML 中的 `modal()` 函数给出了全部坐标。参照 `ResochordPage.cpp` 的写法新建 `ModalPage.cpp`，挂在 `Page::Modal` 上，然后删除 `Shell.cpp` 里的 `PagePlaceholder`。

1. **MODES 主屏（12,56,830,250）**：
   - 左侧模态谱：发光柱按对数频率排布，奇模态青色、偶模态紫色，柱顶短线表示 T60，激励强的模态下方有琥珀点。
   - 右侧物体视图：当前 Shape 的线稿；激励点 ● 绑定 `modal_excite`，拾音点 ▲ 绑定 `modal_listen`，两者都可拖动；下方是材质条。
   - **数据来源**：先用参数按引擎公式在 UI 侧计算。公式见 `research/modal_params.md` §2：比率表按 Shape 插值，幅度 = 材质 × sin²(π·excite·n) × sin²(π·listen·n)，Q 与 T60 也在那里。HTML 原型已经按这套公式画过。
   - 如果要显示 tension 和瞬态这类动态，需要在音频线程把 `ModalSynth` 的模态快照复制进 atomics（seqlock 或双缓冲）。**不要在 UI 线程直接调用 `ModalSynth` 的 getter**，它们不是线程安全的。
2. **PITCH（12,318,400,120）**：模式分段（Free/Scale/Scale All/MIDI/MIDI All）、ROOT、SCALE、FREQUENCY 读数（`modal_freq`，双击输入）。
3. **BODY（420,318,422,120）**：SHAPE、MATERIAL（显示文本已有 “A / B 0.37” 形式）、DECAY、BRIGHT、STRUCT（`modal_stretch`），以及标题条上的 FREEZE 开关。
4. **RESONANCE / POSITION（y 450）**：Spread、Inharm、Tension；Excite、Listen、Odd/even、Modes、Dec env。
5. **INPUT / MIDI EXCITER（y 576）**：
   - INPUT：Drive、TYPE 下拉（`modal_excFiltMode`）、Cutoff、Shelf，加滤波器响应小屏。Cutoff/Shelf 的禁用规则来自模型。
   - MIDI EXCITER：Exciter、Pitch 开关，Hammer、Hardness、Vel→Bright，加锤击力曲线小屏 F = K·x^1.3。启用规则来自模型。
6. **旧子模式**（`modal_subMode` 为 1 Strings 或 2 Grid，只会出现在读回的旧工程里）：显示 LEGACY 徽章，并按 `EditorModel` 的可见性显示对应控件（Pipe、Strike Y 等）。可见集合与 `adaptiveLayoutContract` 的断言保持一致，最简单的做法是直接读 `ControlModel::isVisible()`。
7. **测试**：
   - 在 `tools/visage_kit_test` 中照 `resochordPage()` 补 `modalPage()`：激励点/拾音点拖动、TYPE 选项、禁用控件不响应、Resochord 页下 Modal 控件不响应。
   - 在快照工具里补 Modal 页的静态绑定（`VisageView.cpp` 的 `put(...)` 列表）。
8. **短标签**：在 `VisageHostComponent` 的 `shortLabels` 中补齐（如 `modal_stretch` → STRUCT，`modal_velBright` → VEL→BR）。

## 6. 再下一步：P6（收尾）

- **Visage 成为默认渲染器**：保留 JUCE 回退，在 GPU 窗口创建失败时自动使用。
- **把 `EditorModel` 的布局换成 v3 坐标**，删除 `ParameterControl` / `EnginePage` / `ResonatorLookAndFeel`。
- **迁移 UI 合同测试**：
  - 54 张截图改由 Visage 离屏渲染生成（`VisageView::saveSnapshotPng` 的路径），文件名和 `captures.json` 不变。
  - 原生 EDIT 测试改为挂在 Visage 宿主上。
  - 修掉偶发失败：`resonator_ui_contract` 里 “unrelated filter automation preserves active numeric edit” 依赖前台焦点（P4 曾失败一次，重跑通过），改为不依赖焦点的断言。
- **无障碍**：在编辑器上提供 `AccessibilityHandler`，把模型控件作为虚拟子节点暴露。
- **宿主 × DPI 矩阵**：Reaper、Live、Bitwig、Cubase × 100/125/150/200% × UI 缩放 75–150%；开关编辑器 20 次；同时开两个实例；pluginval 等级 10 并开启 GUI 测试。重点关注 `HWNDComponent` 与 `setTransform` 的配合、DPI 不感知的宿主、`WH_GETMESSAGE` 钩子与宿主快捷键。
- **人工点检**：旋钮拖动与 Shift 精细、双击恢复默认、双击数值打开原生 EDIT、预设箭头与菜单、Load/Save、LED 与电平条、拾音点把手、选弦。目前这些只有无窗口测试覆盖，还没有在真实窗口里用鼠标验证。

## 7. 已知问题与待负责人决定

- Visage 中 “·” 与 “°” 两侧的字形间距偏大，界面文案已尽量避开。
- P4 实机截图里 Blend 显示 55/45（默认值是 0.5），旋钮位置与读数一致，推测是 Standalone 恢复了此前会话的状态，尚未确认。
- `Clear` 按钮沿用旧 Reset 的行为（只清尾音与 MIDI 状态）。快速入门文档写的是“恢复参数默认值”，需要统一。
- 状态栏帮助已经替代浮动 tooltip（Visage 下关闭了 JUCE TooltipWindow）。是否保留浮动 tooltip，由负责人决定。
- `manifest.json` 的 `category` 对所有预设是同一句旧文案。浏览器标签按 blend 推导（STRINGS / HYBRID / BODY），如需正式分类，请在 manifest 中补字段。
- Visage 官方不支持 JUCE（issue #47），API 仍在破坏性变更期，因此已锁定提交。没有 Win32 IME 处理，所以文本输入继续用原生 EDIT。

## 8. 外部资源

- Visage：https://github.com/VitalAudio/visage（锁定 `f5b629238771bdb3e0d7d0a5b9485431b71e5472`）。
- Inter 4.1 SemiBold 来自 rsms/inter 的发布包，SHA-256 记录在 `THIRD_PARTY_NOTICES.md`。
- 调研阶段的本地克隆 `E:\_visage_research\`（仓库之外）只用于阅读，不是构建依赖。
