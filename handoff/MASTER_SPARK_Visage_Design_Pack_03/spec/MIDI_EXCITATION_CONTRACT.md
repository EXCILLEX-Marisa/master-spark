# 04 / MIDI 激发与音高控制的独立语义（Rev 03，沿用 Rev 02 功能决策）

## 用户确认的架构方向

MIDI Exciter 归属 Master Play，不再显示于 ModalSynth。长期目标是全局 MIDI 激发物理建模引擎的能力，与 MIDI 音高控制分开。此决策覆盖 Rev 01 的页面分组，但不自动授权修改 DSP。

## A. 本轮 UI 迁移

依据仓库 `docs/ui-redesign/research/modal_params.md` 中的历史参数定义（执行前核对最新代码）：

| 旧 ID | 新 UI 名称 | 作用/约束 |
|---|---|---|
| `modal_exciter` | Exciter | Note-on 触发原脉冲或锤击；当前 ModalSynth |
| `modal_excPitch` | Pitched Pulse | 激发脉冲带音高；旧实现依赖激发开启及有效 MIDI 音高模式/音符，保留实际依赖 |
| `modal_hammer` | Hammer | 原脉冲与接触力的混合；维持启用条件 |
| `modal_hardness` | Hardness | 锤击硬度；原启用条件（激发开启且 hammer > 0 等） |
| `modal_velBright` | Vel → Bright | 原 ModalSynth 速度—亮度映射；不擅自视为全局或强制绑定激发开关 |

Master 的 MIDI Exciter 区展示当前真实作用域（ModalSynth），保留原参数 ID、范围、文本映射、预设、自动化、可见/启用条件及声音结果。整个组迁移，ModalSynth 不留重复入口。旧子模式的参数可见规则仍按 EditorModel 维护；不可因为页面移动而使旧工程失去参数或误显示不可用控件。必要时在 Master 根据 ModalSynth 当前子模式呈现原条件。

## B. 未来 DSP 演进（独立任务，非本轮实现）

MIDI 事件输入可在全局层分发给两个逻辑上独立的处理路径：

- **Excitation**：Note-on / velocity → 激发事件 → 激发模型 → 目标物理引擎的激发入口。决定是否、何时、以何种能量及形态使物体振动。未来按各引擎物理接口设计，允许扩展到 Resochord、ModalSynth 及后续引擎；全局的含义是统一管理与分发，不预设所有引擎必须同时激发。
- **Pitch**：Note / pitch mode → 调音、频率或音阶量化 → 对应引擎。MIDI / MIDI All 等原模式留在引擎内。控制共鸣频率及其分布，不要求触发激发信号。

激发源可带音高（Pitched Pulse），但激发源频率和被激发共鸣器的固有频率是不同变量；未来可设计独立的激发源音高策略，当前旧 `modal_excPitch` 的条件依赖保持不变。Velocity → Bright 属于表现映射，目前仅有 ModalSynth 语义，不自动提升为所有引擎共用参数。

未来目标的四种组合：

| MIDI 激发 | MIDI 音高跟随 | 目标行为 |
|---|---|---|
| 关 | 关 | 外部音频可激发，原手动/调性设定保持 |
| 开 | 关 | MIDI 触发振动，原设定的共鸣音高保持 |
| 关 | 开 | MIDI 改变共鸣音高，外部音频仍可激发，无额外 MIDI 激发信号 |
| 开 | 开 | MIDI 同时触发振动与更新共鸣音高，两条路径各自执行 |

这些是目标功能契约，不是对当前引擎行为的测试结论。未来实现需另行决定事件时序、velocity 标度、每引擎激发路由、能量归一化、多音符策略、Note-off、外部音频混合、旧预设迁移、实时线程合同和音频测试。不提前添加假控件或改动现有 DSP。当前测试先对照旧行为而非强制满足未来目标。
