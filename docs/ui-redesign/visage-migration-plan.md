# MASTER SPARK：界面迁移到 Visage 的计划

状态：草案，等待负责人确认（2026-11-20）。
设计稿：[mockups/master-spark-ui.html](mockups/master-spark-ui.html)，导出图在 [mockups/png/](mockups/png/)，两个皮肤各一张，另有 @2x 版本。导出脚本是 [mockups/export.ps1](mockups/export.ps1)。
调研原文在 [research/](research/)。其中 [visage-verified.md](research/visage-verified.md) 已经对照 Visage 源码 `f5b6292` / `v1.0.0` 核对过。

**设计稿 v2（2026-11-20，待选定）**：[mockups/master-spark-ui-v2.html](mockups/master-spark-ui-v2.html)，导出图为 `mockups/png/v2-*.png`。v2 更贴近 Mutable Instruments 的面板语言，相对 v1 的结构性差异如下，如果选用 v2，P2–P5 照此执行：
- **布局**：上下导轨 + 左侧引擎面板（830 宽）+ 右侧常驻 MASTER 窄面板（232 宽）。v1 底部那条 Master 横条取消；引擎切换移到顶部导轨。
- **旋钮**：四级（84 / 66 / 42 / 28）；不画数值弧，只有丝印刻度；数值在拖动或悬停时以气泡显示，同时写入状态导轨。这一点会影响 P2 组件库：`KnobWidget` 改为刻度 + 气泡。
- **状态显示用 LED**：12 音 LED 环（替代 v1 的单八度键盘，点击 LED 设根音）；弦推子帽内的 LED 亮度表示弦能量；模态谱改为 24 列 × 7 级 LED 柱阵；Level/GR 改为 LED 梯。弦能量与电平需要 §4 列出的处理器 atomics。
- **只保留两处必须显示文字的凹陷小窗**：音阶/和弦名（配上下步进按钮）、频率读数。
- **SHAPE / MATERIAL 外圈丝印名称**，替代 v1 的字形芯片。
- **字体**：需要额外打包 Inter SemiBold / Bold。Visage 不能合成粗体，v2 的标题和标签都依赖粗体。
- 合同层面与 v1 相同：选中弦检查器、竖直电平推子、ModalSynth 单页呈现。

**设计稿 v3（2026-11-20，当前推荐方向）**：[mockups/master-spark-ui-v3.html](mockups/master-spark-ui-v3.html)，导出图为 `mockups/png/v3-*.png`。负责人的反馈是：要更数字化、科技化（Arturia 方向）；MI 只借鉴配色与细节纹理。因此 v3 回到数字界面结构，同时吸收 v2 的配色与纹理：
- **布局**：顶栏为品牌、引擎 tab、数字预设浏览器（类别标签与收藏）、文件按钮；左侧是引擎页（830 宽）；右侧常驻 MASTER 列（218 宽），包含 Blend、输出示波器、分段电平表与 GR、Limiter 和 Bypass；底部是状态栏。
- **大屏可直接操作**：Resochord 主屏把 6 根弦横向排列，弦电平条、On 指示灯和拾音位置把手都能在屏内直接拖动或点击，屏底是两八度键盘；ModalSynth 主屏是模态谱，加上物体视图（激励点和拾音点可拖动）与材质条。
- **每个模块带一块小屏**，显示参数的作用：MODEL 三站谱线、激励包络、Tone 频响、六根弦的声像、滤波器响应、锤击力曲线。
- **旋钮**：恢复数值弧并加端点圆点；旋钮帽为平面，中心用彩色圆点标明分组（MI 式配色：珊瑚 = 激励，黄 = 深度/双极，琥珀 = 空间/主控）。
- **纹理**（MI 细节）：面板铺 8 px 点阵；模块标题条用 45° 斜线排线；四角印套准十字；标题旁带线稿小图标。在 Visage 中，点阵和斜线用平铺纹理或片元 shader 实现，屏幕网格用 `Canvas::shader` 或预绘图层。
- **相对现有合同的变化**：弦电平从竖直推子改为屏内横向电平条，On 改为屏内指示灯，弦选择改为 STRING 模块标题条上的 1–6 分段按钮。因此 UI 合同测试里关于 `LinearVertical` 推子与 `reso.select.N` 按钮的断言，要在 P1 改写成基于模型的断言。
- **字体**：同 v2，需要额外打包 Inter SemiBold。

## 1. 目标与不可破坏的约束

**目标**
- 用 Visage（GPU 渲染，Windows 上走 D3D11）重写整个编辑器，视觉上按设计稿走 MI 面板与 Arturia 机箱结合的路线。
- DSP、参数 ID、预设格式、宿主状态一律不动。

**保留的约束**（来自 `tests/resonator_ui_contract.cpp` 与 `tests/dual_resonator_contract.cpp`）

| 约束 | 处理 |
|---|---|
| 逻辑尺寸固定 1080×720，不可调整大小；75–150% 缩放存在全局 settings 中 | 保留。Visage 窗口的物理尺寸 = 1080×720 × 缩放 × DPI |
| 100 个参数，88 个可见控件，ID 唯一；退役参数（routing、bridge、bodyGain、crossFb、oct、chordTable、subMode、chInt*）不出现在界面上 | 保留，改由控件模型注册表检查 |
| 每个控件都能通过页面/弦/区块导航到达；可见控件互不重叠；控件不超出父页面边界 | 保留，布局只在模型层计算 |
| 文本输入使用原生 Win32 `EDIT`（IME、剪贴板）；非法输入不产生 gesture；合法输入恰好产生一对 begin/end | 保留 `NativeValueEditor`，把它挂到 Visage 窗口的 HWND 下 |
| 皮肤按实例保存（`EDITOR_UI`），只有 graphite/porcelain 两个，不进入 APVTS，也不进入预设 | 保留，`ResonatorPalette` 改为 Visage `Palette` 的来源 |
| 任何界面操作都不改变音频输出，也不改变预设字节 | 保留 |
| 在没有窗口、没有 GPU 的情况下，测试中也能构造编辑器 | 关键：Visage 窗口延迟到真正有 peer 时才创建 |

## 2. 架构：三层

```
DualResonatorEditor : juce::AudioProcessorEditor, juce::Timer   ← 外壳，保留类名，测试和宿主都靠它
 ├─ ui/model/   与框架无关、可无头测试（纯 C++ + JUCE 参数）
 │   ControlModel     每个参数一个：id/title/style/bounds/pageId/visible/enabled/
 │                    tooltip/displayText/commitText/choiceItems/doubleClickDefault/gesture
 │   PageModel        Resochord / Modal / Global；refreshContext() 里的可见/启用规则做成纯函数
 │   Layout.h         设计稿坐标的唯一来源（constexpr 矩形表）
 │   VizSnapshot      从处理器 atomics 读出的可视化数据（弦 Hz/电平、模态快照、MIDI、GR）
 ├─ ui/visage/  只负责绘制和输入路由
 │   MsKnob MsFader MsHSlider MsLedButton MsSegmented MsDropdown MsRootKeys
 │   MsPanel MsReadout MsStringBank MsModalSpectrum MsMorphRail MsHeader MsMaster MsStatusBar
 │   Theme.h          VISAGE_THEME_COLOR 声明 + 两套皮肤 + Resochord/Modal 的 PaletteOverride
 └─ NativeValueEditor（保留，parent 改为 Visage 子窗口的 HWND）
```

**嵌入方式**（JUCE 宿主路线；Visage 官方不支持 JUCE，见 issue #47）
- 编辑器持有 `std::unique_ptr<visage::ApplicationWindow>`。
- 在 `parentHierarchyChanged()` / `visibilityChanged()` 中，一旦拿到 `getPeer()`，就调用 `window->show(w, h, getPeer()->getNativeHandle())`，然后再 `addChild` 构建 frame 树。issue #47 在 macOS 上要求这个顺序。
- `resized()` 用 `setNativeWindowDimensionsFromHost(w·scale, h·scale)` 推送物理像素，必须在 100/125/150/200% DPI 下实测。
- 析构时 `close()`，并且先于 `NativeValueEditor` 销毁。

**线程**
- Visage 的 `EventTimer` / `runOnEventThread` 只在窗口绘制时才会被驱动。因此继续用 `juce::Timer`：15 Hz 刷新模型，可视化 30 Hz。值变化后调用 `frame.redraw()`。
- 不使用 Visage 自带的 undo。

**参数绑定**
- `ControlModel` 内部用 `juce::ParameterAttachment`。
- 拖动开始时 begin，拖动中 setValue，松开时 end。双击恢复默认值，右键弹出 `visage::PopupMenu` 的 “Restore default”。

## 3. 设计稿对现有合同的改动（需要负责人拍板）

1. **ModalSynth 不再分 Sound / MIDI Exciter 两个区块。** 设计稿把 30 个参数全部放在一页。
   - `showSection()` 保留为兼容接口，改为高亮/聚焦对应模块。
   - 测试 `:289-294` 依赖 “section 0 隐藏 hammer”，这类断言要改成 “两个区块同时可见且不重叠”。
   - 旧版 Strings/Grid 子模式仍按模型切换下排内容，显示 LEGACY 徽章。
2. **Resochord 的选中弦检查器保持现有语义**：频率、反馈、阻尼、失谐只显示选中弦；电平推子与 On 六条全部可见。现有可见性断言不变。
3. **新增非参数界面元素**：预设浏览器、信号流、电平表、状态栏、可视化。它们不是 `ControlModel`，88 的计数不变。
4. **Reset 改名为 Clear**：现在的行为只是清掉尾音和 MIDI，与快速入门文档里 “恢复参数默认值” 的说法不符。
5. **悬停帮助改到状态栏显示**（Arturia 式）。tooltip 文本保留，测试 `:385-392` 不变。是否另外保留浮动 tooltip 由负责人决定。
6. **截图测试**：`createComponentSnapshot` 改为 `editor.renderSnapshot(scale)`，走 Visage 离屏渲染 + D3D11 WARP。文件名、尺寸、`captures.json` 不变。像素不再逐位一致，以后如需视觉回归，用容差比较。过时的 `tests/fixtures/*-1120/760.png` 用新图替换。

## 4. 处理器端要补充的可视化数据（只读，音频线程无锁写入）

| 数据 | 来源 | 形式 |
|---|---|---|
| 输入/输出峰值、两个引擎的 wet 电平、Limiter GR | `process()`（DualResonatorProcessor.cpp:181-206） | `std::atomic<float>` |
| 每根弦的启用状态与包络/电平 | `Resochord::isCombEnabled`，evenState 跟随器 | 6 × atomic |
| 模态快照：频率、Q、幅度、listenGain，共 32 组 | `modal_.process` 之后 | seqlock 或双缓冲 |
| MIDI 当前音符/力度、按住的音符 | `process()` 开头扫描 midi | 128 位掩码 + 最后一个音符 |
| 引擎休眠标志（blend 位于端点时） | C:133-134 | atomic bool |

另外两件事：
- 先修掉调研中发现的竞态：`ModalSynth` 的 getter 不能在 UI 线程直接调用；`getTailLengthSeconds` 读取了非原子状态。
- 模态谱也可以在 UI 线程直接按公式从参数计算（设计稿就是这么画的），处理器快照只用来补上 tension/瞬态这类动态部分。

## 5. 分阶段计划

| 阶段 | 内容 | 验收 |
|---|---|---|
| **P0 技术验证（go/no-go）** | 用 FetchContent 锁定 Visage `v1.0.0`（`5754ff8`），整个目标改为 C++20（JUCE 9 没问题）；编辑器里嵌入一个 Visage 窗口，画出设计稿外壳的静态版本；原生 EDIT 叠加其上；离屏截图走 WARP | Standalone 加上 Reaper、Ableton Live、Bitwig、Cubase 中能打开/关闭/重开，100/150% DPI 下尺寸正确，键盘输入不被宿主吞掉，pluginval 10 级通过，CTest 全绿 |
| **P1 模型抽离** | 把 `ParameterControl` 的逻辑搬进 `ControlModel` / `PageModel` / `Layout.h`，暂时仍用 JUCE 绘制；测试改用 `editor.controls()` / `findControl(id)` | 9 个 CTest 全绿，测试中不再出现 `slider()/combo()/toggle()` |
| **P2 组件库 + 主题** | 旋钮、推子、开关、分段、下拉、根音键盘、读数、面板；两套皮肤的 Palette；嵌入 Inter（另加 SemiBold） | 设计稿第 04 张（组件规格）在 Visage 中逐项复现 |
| **P3 外壳** | 顶栏、预设浏览器（扫描目录 + manifest.json）、引擎模块切换、信号流、Master、状态栏 | 第 01 张复现，Load/Save/Clear/Settings 行为不变 |
| **P4 Resochord** | Pitch 条、六弦条（振动弦与推子）、检查器、MODEL 形变轨道、EXCITE/TONE/SPACE | 第 02 张复现，Link/Chord 的启用规则测试通过 |
| **P5 ModalSynth** | 模态谱、BODY、RESONANCE/POSITION、MIDI EXCITER/INPUT、LEGACY 子模式 | 第 03 张复现，过滤器/激励器的启用规则测试通过 |
| **P6 收尾** | 54 张截图测试迁移；无障碍（编辑器上加 `AccessibilityHandler`，把模型控件作为虚拟子节点暴露）；宿主 × DPI 矩阵；删除 `ResonatorLookAndFeel` 与 JUCE 控件 | 输出 “54 fixed-size snapshots, 88 unique controls reachable, 100 stable parameter identities” |

### P1 完成记录（2026-11-20）

新增 `plugins/DualResonator/ui/model/`，只依赖 `juce_audio_processors`，不依赖 GUI 或 Visage：
- **`ControlModel`**：负责值文本、带单位的数值输入解析与拒绝、gesture、tooltip、双击默认值、右键恢复默认，以及上下文选项（`reso_scType` 在音阶与和弦之间切换，ID 规则 100+ 保持不变）；同时保存由 `EditorModel` 写入的 bounds、visible、enabled、style。
- **`EditorModel`**：持有全部 88 个控件，以及页面/区块/弦的导航和全部显示与启用规则（Link、Chord、模态子模式、滤波器、激励器、hammer）。布局为纯函数；模态页面只在四个输入变化时才重排。坐标暂时沿用 0.6.24，v3 的坐标在 P4/P5 写入同一处。

JUCE 一侧改为视图：
- `ParameterControl` 只负责绘制、JUCE 控件、APVTS attachment 和原生 EDIT，通过 `syncFromModel()` 拉取状态，隐藏或禁用时自动关闭编辑。
- `EnginePage` 和编辑器只负责转发导航。
- 编辑器新增 `model()` 与 `viewFor(id)`。

测试 `resonator_ui_contract.cpp` 的改动：
- 全部改为经 `editor.model()` 断言，不再出现 `slider()/combo()/toggle()`。
- 只有原生 EDIT 与读数热区仍按视图检查。
- 新增断言：每个模型控件都有视图，且视图的可见性、启用状态和 bounds 与模型一致。

用 Visage 渲染时，同一个 `EditorModel` 就是 P2–P5 的数据源。

验收：默认构建 9/9 CTest 通过；Visage 构建 10/10 通过（含 `visage_shell_snapshots`）；`resonator_ui_contract` 仍输出 “54 fixed-size snapshots, 88 unique controls reachable, 100 stable parameter identities”。

### P2 完成记录（2026-11-20）

v3 组件库位于 `plugins/DualResonator/ui/visage_shell/kit/`，属于 `MasterSparkVisageUi` 静态库，不依赖 JUCE：
- **`Theme.h`**：v3 两套皮肤的 token（0 = graphite，1 = porcelain，与 `EditorPreferences::skin` 一致）。用 `Token`（成员指针）按角色取色，因此同一个控件在两套皮肤下自动换色。
- **`Painter`**：以设计坐标（1080×720）作画，按 `KitContext::k` 缩放。负责文字基线（Medium / SemiBold）、折线圆弧、带发光的折线，以及 MI 式纹理：8 px 点阵、45° 斜线、24 px 屏幕网格、套准十字和标题小图标。
- **`Binding`**：控件与参数之间唯一的接口，包括数值、文本、帮助、启用、错误、begin/set/end、reset、选项、文本输入请求。`StaticBinding` 用于样板和测试。
- **控件**：`Knob`（数值弧、端点圆点、平面旋钮帽、分组色点、悬停/拖动光晕、拖动数值气泡、禁用、输入错误；纵向拖动，Shift 10 倍精细，双击旋钮恢复默认，双击数值请求文本输入，右键菜单）、`Segmented`、`Dropdown`（`visage::PopupMenu`）、`Toggle`、`Readout`、`FineSlider`、`Module`（带斜线的标题条、编号徽章、图标、套准十字）、`Screen`、`Meter`。
- **`KitBoard`**：用组件库重建 v3 第 03 张样板，也就是验收物。

插件侧：
- `ui/ControlModelBinding.*` 把 `ControlModel` 适配成 `kit::Binding`：gesture 不重入，gesture 之外不写参数，禁用时不响应，选项按索引映射（和弦 ID 100+）。
- 字体：只有 Visage 构建会嵌入 `Resources/fonts/Inter-SemiBold.ttf`（Inter 4.1，OFL，THIRD_PARTY_NOTICES 已更新）；默认构建的二进制资源不变。

测试：
- **`visage_kit_interaction`**（新 CTest）：无窗口地驱动控件，共 13 项：拖动只产生一对 gesture、100 px = 半程、Shift 10 倍精细、钳位、双击恢复默认、双击数值请求输入且矩形正确、禁用无响应、分段选择、开关、精细滑条、读数。
- **`visage_shell_snapshots`**：新增 kit 样板 4 张（两套皮肤 × 1x/2x），与 `mockups/png/v3-kit-*.png` 逐项一致。
- **`resonator_ui_contract`**：Visage 构建下新增 `kitBindingContract`，通过真实 `ControlModel` 验证适配器。

已知差异：Visage 中 “·” 与 “°” 的字形两侧间距比浏览器大，P3 统一改用细间距或图形分隔符。旧 P0 的 `visage_shell/Widgets.*` 和 `ShellFrame` 仍是 v1 风格的外壳，P3 会用组件库重写并删除它们。

验收：默认构建 9/9 CTest 通过；Visage 构建 11/11 通过（新增 `visage_kit_interaction`；`resonator_ui_contract` 含 `kitBindingContract`）。样板渲染存档在 `docs/ui-redesign/p2/kit_*.png`。

### P3 完成记录（2026-11-20）

**v3 外壳**：`ui/visage_shell/Shell.*`，完全由组件库搭建，替换并删除了 P0 的 `ShellFrame` / `Widgets`。
- **顶栏**：品牌、两个引擎 tab（引擎休眠时显示 SLEEP）、预设浏览器、LOAD / SAVE / CLEAR、设置按钮（显示 UI 缩放百分比）。
  - 预设浏览器：类别标签、名称、factory/user 与序号；两侧箭头前后切换并循环；点击名称弹出按类别分组的菜单。
- **MASTER 列**：
  - Blend：84 px 旋钮，青到紫的渐变弧，配 R/M 读数。
  - 输出示波器，带发光线。
  - Dry/Wet 与 Output 旋钮。
  - 24 段 L/R 电平表（-48..0 dBFS）和 GR 条，峰值以 dBFS 显示。
  - Limiter / Bypass 开关，以及引擎状态行（active / sleep / BYPASSED）。
- **状态栏**：悬停帮助（过长时按词截断）、宿主提示（TYPING / INVALID 时为珊瑚色）、MIDI 音符与力度、版本号、CPU。
- **页面区**：P4/P5 之前是占位。Resochord 显示六根弦的实时音高与驻波，ModalSynth 显示指引；两者都提示可经 Settings 切回 JUCE。

**接口**：`VisageView` 改为接收 `kit::Binding`（`ShellBindings`）和两份快照：`ShellInfo`（变化不频繁的信息）与 `ShellLive`（遥测）。仍不依赖 JUCE。

**宿主**：`VisageHostComponent`
- 用 `ControlModelBinding` 绑定 5 个全局控件。
- 数值文本输入改为直接调用 `ControlModel::commitText`。
- 持有 `PresetLibrary`，处理切换与选择，并在文件对话框载入或保存之后重新扫描。
- 每个 tick 读取处理器遥测。

**处理器遥测**（只读，音频线程以 relaxed 方式写入，不参与处理）：
- 每个声道的块峰值、限幅器最深衰减（`OutputLimiter::gain()`）、按 8 倍抽取的单声道示波器环形缓冲（1024 点）。
- 引擎 awake / bypass 标志、最近一个音符和力度、`AudioProcessLoadMeasurer` 测得的负载。
- 读取时会清零峰值与 GR 累加器。

**`PresetLibrary`**：扫描 `MASTER_SPARK_PRESETS`、插件二进制旁边的 `Presets`、用户目录 `%APPDATA%/Miawy/MASTER SPARK/Presets`，并读取 `manifest.json`。
- manifest 里的 `category` 对所有预设都是同一句旧文案，所以标签按 blend 推导（STRINGS / HYBRID / BODY），`purpose` 用作帮助文本；用户预设标为 USER。
- 载入走 `setPresetInformation`，因此不改动皮肤等 UI 偏好。

**测试**：`resonator_factory_presets`（maturity 合同的 `--presets` 分支）新增两组断言：
- 预设库：10 条全部列出、标签推导、循环切换、库载入与直接读文件载入的结果一致且 UI 偏好不变、越界被拒绝。
- 遥测：峰值、限幅器衰减、音符、读取后清零、示波器、bypass。

快照工具新增 8 张外壳渲染（两套皮肤 × 两个页面 × 1x/2x），存档在 `docs/ui-redesign/p3/`。

验收：默认构建 9/9 CTest 通过；Visage 构建 11/11 通过。另外实际启动 Visage 版 Standalone（`MASTER_SPARK_RENDERER=visage`，脚本 `p3/capture-standalone.ps1`）：外壳正好铺满编辑器，读到真实参数（Blend 50/50、三根弦开启），悬停帮助与 CPU 读数正常，进程正常退出（截图 `p3/standalone-visage.png`）。

尚未人工验证的鼠标操作：拖动旋钮、预设箭头与菜单、原生 EDIT 输入。这些已由无窗口的 kit 交互测试和 binding 合同覆盖，但还需要在宿主中手动点一遍，并在 P6 的宿主 × DPI 矩阵中复测。

### P4 完成记录（2026-11-20）

**v3 Resochord 页面**：`ui/visage_shell/ResochordPage.cpp`，挂在 `ShellRoot` 上，只在 Resochord 页可见。
- **STRINGS 主屏**：
  - 六行弦：编号、音名、Hz、能量驻波（振幅取自实测的每弦环路峰值，半波数随音高变化）、失谐值、可拖动的电平条（双击恢复默认）。
  - 行首的 LED 点击切换 On；点击行的其余位置选中该弦（只是导航，不写参数）；选中行高亮。
  - 屏顶的拾音点把手可拖动（`reso_outputPosition`），竖直虚线跟随。
  - 两八度键盘：点亮弦音，琥珀点表示根音，Scale 模式下显示音阶点；标题显示当前模式与音阶/和弦。
- **PITCH**：模式分段、ROOT 与 SCALE/CHORD 下拉（菜单随模式在音阶和和弦之间切换，沿用模型的 100+ ID 规则）、DETUNE、LINK/LOOP 开关。
- **STRING n 检查器**：
  - 标题显示弦号与音名，Link 时右侧提示 “linked to string 1”；标题条里有 1–6 选择器。
  - 频率读数（双击输入）、精细滑条、FEEDBACK / DAMPING / DETUNE；Chord 和 Link 下的禁用状态来自模型。
  - 绑定通过 `SelectedString` 代理跟随选中的弦。代理在 begin 时锁定目标，所以拖动途中切换选中弦也不会把一个 gesture 拆到两个参数上。
- **MODEL / EXCITE / TONE / SPACE**：各组旋钮带分组色点，每组下方一块小屏：
  - MODEL：三站谱线，按形变位置加权。
  - EXCITE：strike 冲击与 bow 持续的示意包络。
  - TONE：示意频响，包括 Tilt 的 500 Hz / 2 kHz 搁架、Shimmer 6.8 kHz、Buzz 350 Hz 以上、Softness。
  - SPACE：六根弦按引擎声像公式 `0.5 + spread·(i/5 − 0.5)` 排布。

**数据**：
- `Resochord::takeCombPeak`：每个采样多一次 `fabs`/`max` 的纯观测量，不进入环路或输出。
- 处理器把它作为 `Telemetry::stringPeak` 发布，读取时清零；UI 侧带释放，所以尾音读起来是在“振”。
- 宿主为全部 88 个模型控件建立 `ControlModelBinding`，按参数 ID 查找，并带 v3 短标签。
- `ShellInfo` 新增选中弦、根音、音阶掩码（经 `ScaleQuantizer` 计算）和 Link 状态。
- 选弦经编辑器的 `selectString` 完成，所以 JUCE 视图保持同步。

**布局说明**：Visage 页面的坐标写在页面代码里。`EditorModel` 里仍是 JUCE 视图使用的 0.6.24 坐标，因为 UI 合同测试仍在检查 JUCE 视图；P6 删除 JUCE 视图时，再把模型布局换成 v3 坐标。

**测试**：
- `visage_kit_interaction` 新增 11 项页面交互，经 `ShellRoot::hit()` 做设计坐标命中：LED 一对 gesture、电平条拖动、点行选弦、选择器、检查器跟随选中弦、拖动途中切换选中弦不拆分 gesture、拾音点把手、ModalSynth 页下 Resochord 控件不响应。共 24 项。
- `resonator_factory_presets` 新增每弦能量断言（开启的弦有能量，关闭的弦为 0）。

**验收**：
- 默认构建 9/9；Visage 构建 11/11。第一次全量运行时 `resonator_ui_contract` 在 “unrelated filter automation preserves active numeric edit” 失败一次；单独连跑 4 次、整套重跑都通过。这一项依赖原生 EDIT 保持键盘焦点（失焦即取消属于预期行为），属于桌面焦点相关的偶发失败，P6 会改为不依赖前台焦点的写法。
- 实机 Standalone 截图存为 `p4/standalone-resochord.png`，离屏渲染存为 `p4/shell_*_reso_*.png`。

## 6. 主要风险

- **Visage 官方不支持 JUCE**，API 仍在破坏性变更期。缓解：锁定 commit，并把所有 Visage 调用限制在 `ui/visage/` 内。
- **IME**：Visage 没有 `WM_IME_*` 处理。中文预设名之类的输入继续走原生 EDIT。
- **DPI**：JUCE 用逻辑像素，Visage 用物理像素，DPI 不感知的宿主下有已知 TODO（windowing_win32 `handleHookedMessage`）。在 P0 中实测。
- **键盘**：Visage 在本线程挂了 `WH_GETMESSAGE` 钩子，要确认它和 JUCE 的焦点处理、宿主快捷键不冲突。
- **无障碍**：单一 GPU 视图天然没有无障碍支持，必须在 P6 补上。
- **字间距**：Visage 没有字间距（issue #87），设计稿已经避开了需要字间距的大写标题。
- **文件对话框**：Visage 没有（#22），继续用 `juce::FileChooser`。

## 7. 附注

- 调研子代理把 Visage 源码克隆到了 `E:\_visage_research\`（在仓库之外），只用于阅读，确认后可以删除。
- 设计稿里的数值（Plate→Beam 0.37、Metal、excite 0.27、listen 0.41、弦频率与失谐偏移）都按引擎的真实公式计算，可以直接当作视觉正确性的参考。
