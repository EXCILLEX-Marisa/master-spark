# MASTER SPARK 界面迁移交接文档

本文记录 2026-11-23 的 P5 里程碑。Windows 正式插件从 Rev 03 起默认使用新版 Visage，开发、构建及验收记录见 [Rev 03](rev03/README.md)。以下内容保留 P5 时的版本和验证结果。

| 文档 | 内容 |
|---|---|
| [visage-migration-plan.md](visage-migration-plan.md) | 迁移计划，以及 P1–P4 每阶段的完成记录 |
| [p0-visage-spike.md](p0-visage-spike.md) | P0 技术验证的构建手册与验收清单 |
| [mockups/master-spark-ui-v3.html](mockups/master-spark-ui-v3.html) | **定稿设计 v3**（Arturia 式数字界面 × MI 配色与纹理），导出图在 `mockups/png/v3-*.png` |
| [research/](research/) | 现有编辑器、参数、处理器、测试合同的调研，以及核对过源码的 Visage 参考（`visage-verified.md`） |

v1（`master-spark-ui.html`）和 v2（`master-spark-ui-v2.html`）是被否决的方向，只作参考：v2 的模拟质感负责人觉得不错，但最终方向要更数字化，MI 只借鉴配色与纹理。

## 1. 现状一句话

插件仍以 JUCE 编辑器为默认界面，行为与 0.6.24 一致。打开 CMake 选项 `MS_ENABLE_VISAGE` 后，同一个编辑器里可以叠加一个 Visage（GPU）渲染器：顶栏、预设浏览器、MASTER 列、状态栏、Resochord 和 ModalSynth 都已接入 v3 设计和真实参数。

| 阶段 | 状态 | 内容 |
|---|---|---|
| P0 | ✅ | Visage 嵌入 JUCE 编辑器：自建子 HWND，由 `juce::HWNDComponent` 定位；离屏截图 |
| P1 | ✅ | 控件逻辑与布局抽离到框架无关的 `ui/model/`（`ControlModel` / `EditorModel`），JUCE 降为视图 |
| P2 | ✅ | v3 组件库 `ui/visage_shell/kit/`（不依赖 JUCE），`kit::Binding` 接口，`ControlModelBinding` 适配器 |
| P3 | ✅ | v3 外壳、`PresetLibrary`、处理器遥测（电平、GR、示波器、MIDI、CPU） |
| P4 | ✅ | v3 Resochord 页（弦主屏、PITCH、STRING 检查器、四个模块与小屏），每弦能量遥测 |
| P5 | ✅ | v3 ModalSynth 页：模态谱、位置拖动、输入与 MIDI 激励、旧 Strings / Grid 工程 |
| **P6** | ⏳ 下一步 | 默认渲染器、测试与截图迁移、无障碍、宿主 × DPI 矩阵 |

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
- 离屏渲染：`MasterSparkVisageSnapshot.exe <输出目录>`，输出外壳 8 张、旧 Strings / Grid 各 1 张和组件样板 4 张。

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
  ui/visage_shell/Shell.*       v3 外壳（顶栏、MASTER、状态栏）
  ui/visage_shell/ResochordPage.cpp   v3 Resochord 页
  ui/visage_shell/ModalPage.cpp      v3 ModalSynth 页
  ui/visage_shell/kit/          Theme / Painter / Binding / Widgets / KitBoard（v3 组件库）
src/dsp/Resochord.*             新增 takeCombPeak（每弦能量，纯观测）
src/dsp/OutputLimiter.h         新增 gain()（只读）
tools/visage_snapshot/          离屏截图（CTest visage_shell_snapshots）
tools/visage_kit_test/          无窗口交互合同（CTest visage_kit_interaction）
```

## 4. 必须守住的约定

1. **`EditorModel` 是唯一的真值来源。** JUCE 视图和 Visage 页面都从它读取可见、启用和文本，任何新规则都写进模型。
2. **组件库不依赖 JUCE**（`MasterSparkVisageUi` 只链接 visage）。参数一律通过 `kit::Binding` 访问，插件侧用 `ControlModelBinding`。
3. **gesture 合同**：一次拖动只发一对 begin/end；gesture 之外不写参数；禁用的控件不响应。跟随选中弦的代理在 begin 时锁定目标。这些由 `visage_kit_interaction` 和 `kitBindingContract` 守护。
4. **遥测只读**：音频线程以 relaxed 方式写入，不参与处理；UI 合同的音频不变性测试会逐采样比对。
5. **默认构建零影响**：所有 Visage 代码都在 `MS_ENABLE_VISAGE` 之后，SemiBold 字体也只在 Visage 构建中嵌入。
6. **数值文本输入始终用原生 Win32 EDIT**（IME、剪贴板）。解析统一走 `ControlModel::commitText`。
7. **设计坐标为 1080×720**，并且等于编辑器的逻辑坐标。`KitContext::k` 负责缩放。新页面的坐标照抄 v3 HTML。

## 5. P5 完成记录（v3 ModalSynth 页）

- ModalSynth 接入 MODES、PITCH、BODY、RESONANCE、POSITION、INPUT 和 MIDI EXCITER。BODY 中的激励与拾音点可独立拖动，频率读数可双击使用 Win32 EDIT。
- 模态谱是参数预览。形状频率比、材质幅度与 DSP 共用同一组常量，并按当前参数估算频率、振幅和 T60。界面标注 PARAMETER PREVIEW，使用静态参数和设定基频计算。
- Sound 和 MIDI 激励同屏。旧工程恢复 Strings / Grid 时显示 LEGACY，沿用 EditorModel 的可用控件及启用规则。旧模式选择仍由存档或宿主自动化恢复。
- Windows Standalone 的固定逻辑尺寸仍为 1080×720。外窗跟随插件缩放，Visage 以宿主坐标更新原生窗口。在 Windows 125% 与插件 125% 的组合下，确认 1688×1125 的 Visage 客户区可完整显示。
- 交互测试覆盖激励点、拾音点、切页结束手势、TYPE 选项、禁用状态、频率输入请求及旧模型控件。快照覆盖两套皮肤、两个引擎、1×/2×，以及旧 Strings / Grid 的 1×布局。

Windows Release 验证通过：默认 JUCE 9/9 CTest、Visage 11/11 CTest、14 张离屏快照，以及开启 Visage 的构建版 VST3 pluginval 严格等级 10（含 Editor、Editor Automation 和 Open editor whilst processing）。完整的宿主与 DPI 验收仍在 P6。

## 6. 下一步：P6（收尾）

- **Visage 成为默认渲染器**：保留 JUCE 回退，在 GPU 窗口创建失败时自动使用。
- **清理旧视图依赖**：在保留 JUCE 回退的前提下，迁移 Visage 测试对旧布局坐标的依赖。
- **迁移 UI 合同测试**：
  - 54 张截图改由 Visage 离屏渲染生成（`VisageView::saveSnapshotPng` 的路径），文件名和 `captures.json` 不变。
  - 原生 EDIT 测试改为挂在 Visage 宿主上。
  - 修掉偶发失败：`resonator_ui_contract` 里 “unrelated filter automation preserves active numeric edit” 依赖前台焦点（P4 曾失败一次，重跑通过），改为不依赖焦点的断言。
- **无障碍**：在编辑器上提供 `AccessibilityHandler`，把模型控件作为虚拟子节点暴露。
- **宿主 × DPI 矩阵**：Reaper、Live、Bitwig、Cubase × 100/125/150/200% × UI 缩放 75–150%；开关编辑器 20 次；同时开两个实例；pluginval 等级 10 并开启 GUI 测试。重点关注 `HWNDComponent` 与 `setTransform` 的配合、DPI 不感知的宿主、`WH_GETMESSAGE` 钩子与宿主快捷键。
- **人工点检**：旋钮拖动与 Shift 精细、双击恢复默认、双击数值打开原生 EDIT、预设箭头与菜单、Load/Save、LED 与电平条、拾音点把手、选弦。完整的跨宿主手工验证仍属 P6。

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
