# Codex 实施任务：MASTER SPARK Visage 视觉重构

## 目标

将现有 V3 UI 视觉体系升级为连续画布、克制字体、几何物件与专属符号组成的实验声音工具。新增独立 Master Play **视图**，将原右侧 Master 栏移至该页；保留底部精简全局控制。Resochord、ModalSynth 保留原有引擎编辑功能并释放横向空间。本轮将原 ModalSynth MIDI Exciter 整组迁至 Master Play；现有 MIDI 音高模式留在各引擎。此次仅迁移 UI，不实施未来的全局激发 DSP 扩展，详见 `spec/MIDI_EXCITATION_CONTRACT.md`。

## Rev 03 最终设计约束

先阅读 `spec/FINAL_REVISION.md`，它覆盖旧版中同质化滑块、Master 重复混合控制与 ModalSynth 上部选择条的建议。标量以开放圆弧为主，保留实际位置与精调的线性手柄；Master 上下两行分别 3×360 px 等宽分区，03 是只读 Engine paths，05 管理 Limiter/Bypass；Master footer 唯一提供 Dry/Wet、Output，Blend 与电平仅在主区域，其他引擎页 footer 保留快捷功能。ModalSynth 的 Body/Shape 上部只保留放大的图形、实际位置手柄与必要读数，下部 Body 是 Shape/Material 的唯一参数控制区。移除无意义小字。

## 禁止变更的范围

- 不添加 LFO、ENV、RAND、调制源、调制矩阵、宏参数、场景系统、生成音序、跨引擎耦合、第三/第四引擎、压缩器或任何不存在的处理功能。未来扩展仅在布局/视图架构中保留空间，不显示假控件或不可用按钮。
- 不更改参数 ID、枚举顺序、真实范围、映射曲线、默认值、序列化格式、宿主自动化、预设兼容性、DSP 算法和声音。
- 不把静态 SVG 中的数值写进参数模型，不硬编码当前和弦、模态数、频率、CPU 或电平。
- 不为视觉效果绕开 `EditorModel` 或 `kit::Binding`；不在音频线程分配内存、加锁或调用绘图。
- 不以位图铺底、截图切片或整页 SVG 贴图冒充原生 UI；不新增字体依赖、UI 框架或更改 Visage 锁定版本，除非确有必要且记录原因。

## 实施前审计

读取仓库最新 `AGENTS.md`（如存在）、`docs/ui-redesign/HANDOFF.md`、`visage-migration-plan.md`、`research/visage-verified.md`、`research/modal_params.md`、V3 HTML。以当前分支为准建立 UI 参数覆盖映射及测试基线；不要根据历史交接文档断言 P5/P6 当前是否完成。记录现有 Page 枚举、参数绑定、布局、快照工具、主机窗口、预设和状态保存规则。读取 `spec/MIDI_EXCITATION_CONTRACT.md` 并核对当前参数依赖与路由。先记录 baseline commit 和已有测试失败，再修改。

## 建议代码地图（路径前缀 plugins/DualResonator/）

| 位置 | 工作 |
|---|---|
| `ui/visage_shell/kit/Theme.*` | 语义 Token、双主题；无业务参数逻辑 |
| `ui/visage_shell/kit/Painter.*` | 线、点、圆弧、谱茎、几何符号；按现有 API 实现 |
| `ui/visage_shell/kit/Widgets.*` | 开放圆弧/双极圆弧、形变轨道、开关及位置控件；复用 binding |
| `ui/visage_shell/Shell.*` | 三页导航、全局控制栏、预设、状态栏；移除重复的右侧列 |
| `ui/visage_shell/ResochordPage.cpp` | 六弦、五度圈、原四模块 |
| ModalSynth 页面实际文件 | 复用现有实现或完成未迁移部分；保留 V3 引擎参数（MIDI Exciter 整组迁往 Master） |
| Master Play 页面（新增视图文件，名称由 Codex 决定） | Blend、输出、MIDI Exciter 原绑定及只读引擎摘要；为未来全局激发留接口 |
| `ui/model/EditorModel.*` / `ControlModel.*` | 页路由、可见/启用状态、原始值与文本；只在需要时扩展 UI 状态 |
| `ui/ControlModelBinding.*` / `VisageHostComponent.*` | 复用 binding、原生 Win32 EDIT、预设与遥测 |
| `tools/visage_snapshot/` / `tools/visage_kit_test/` | 补三页 × 双主题快照与交互回归 |

## 建议执行阶段（可按实际代码合并或拆分）

A. Token 与原生组件：导入语义色，先验证 kit 样板。实现共用开放圆弧数值控件、双极圆弧、连续 morph、位置标记、图标；验证数值输入与 gesture 合同。保留现有组件接口或做兼容适配。

B. Shell 与页面导航：增加 Master Play 视图路由，逻辑尺寸保持 1080×720，底部全局栏按页面职责复用现有 binding（Master 页不再复制主区 Blend/Peak）。任何一个时刻由同一参数模型驱动页面和全局栏，不能出现重复写入或隐藏控件吃事件。预设、Clear、设置保持原语义。

C. Resochord：将六弦图与五度圈作为主视觉；将现有 Model、Excite、Tone、Space 图示及参数放到新网格。验证 pitch 模式、选弦、静音、link、loop、频率精调、弦电平、pickup 的原始行为。

D. ModalSynth：模态谱、放大的 body/position 图形（无选择块）、下方 shape/material 连续形变、resonance、input；不显示 MIDI Exciter 控件或其子页，回收面积；保持旧子模式与可见性合同。避免将 Position 的正弦权重误作可分配的调制源。若真实引擎尚无二维振型遥测，明确显示为 schematic，不假装实测。

E. Master Play：从旧 MASTER 区迁移既有 Blend、Dry/Wet、Output、Limiter、Bypass 与遥测；迁入 Exciter、Pitched Pulse（旧 Exciter Pitch）、Hammer、Hardness、Velocity→Brightness（当前 Modal 专属），保留原 binding 与启用条件，明确标记当前作用于 ModalSynth。按 Rev 03 的对称网格构建双引擎视觉物件及 03 只读并行路径；从 Master 主区删除重复 Dry/Wet/Output，05 独占 Limiter/Bypass，Master footer 仅提供 Dry/Wet/Output 与必要状态。其位置和大小仅在明确映射真实量时响应参数。无新增 Play/Stop/Hold 等功能。

F. 验收：按 `spec/ACCEPTANCE.md` 逐项完成，输出真实 Visage 截图、参数映射核对表、测试日志和剩余问题。必要时根据截图调整视觉，但保留统一色基底和物理图示逻辑。

## 工程合同（来自仓库交接文档）

`EditorModel` 为唯一真值来源；组件库不依赖 JUCE；参数访问经 `kit::Binding`，适配器为 `ControlModelBinding`。一次拖动一对 begin/end，gesture 外不写参数，禁用控件不响应，代理控件 begin 锁定当前弦目标。遥测只读、线程安全；不直接跨线程调用不安全的引擎 getter。原生 Win32 EDIT 负责数值输入、IME 和剪贴板，`ControlModel::commitText` 解析。`KitContext::k` 负责缩放；默认非 Visage 构建不受影响。

Codex 可自行选择阶段内实现技术与文件组织，不必机械复制静态稿坐标或图元。重要偏差应在交付总结写明，不自行扩张功能范围。
