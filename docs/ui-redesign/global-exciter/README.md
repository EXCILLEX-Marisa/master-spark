# MASTER SPARK 全局激发器

Windows VST3 和 Standalone 的 Master Play 管理 Resochord 和 ModalSynth 的激发。Visage 和 JUCE 回退共用操作规则。

| 控件 | 行为 |
| --- | --- |
| Source | Audio 让两个引擎接收外部音频。MIDI 只把内部激发送往 Target。Audio + MIDI 叠加两路。Dry / Wet 始终混入原始干声。 |
| Target | ModalSynth、Resochord 或 Both。Both 向两台引擎分发同一生成信号。Blend 控制两台引擎的湿声比例。 |
| Strike | 一次 Note-on 发出一次脉冲、锤击或二者的混合。Pitched Pulse 令激发脉冲使用所按琴键的音高。 |
| Sustain | 最近按下且仍按住的琴键决定激发力度。宽频信号在约 5 ms 内淡入，松开最后一个键后约 40 ms 停止供能。共鸣尾音按引擎参数衰减。 |

各引擎的 Pitch Mode 仍负责共鸣器调音。Resochord 可用 Audio 来源与 MIDI Pitch Mode 组合控制外部音频的共鸣。Velocity → Brightness 位于 ModalSynth 的 Body，作用于当前 Modal 模型。

## 旧工程及自动化

工程与预设沿用原状态类型及 schema，DSP revision 更新到 13。旧工程的 Exciter 关闭时进入 Audio，开启时进入 Audio + MIDI，默认 Target 为 ModalSynth，Articulation 为 Strike。加载旧工程时会补齐这三项的默认值，即使同一个实例此前使用过 MIDI-only、Both 或 Sustain。

保留原有 100 个宿主参数的顺序、ID、范围、默认值及显示名称。追加以下三项。

| ID | 默认值 | 用途 |
| --- | --- | --- |
| `exciter_audio_when_midi` | On | 旧 `modal_exciter` 开启时决定内部 MIDI 是否与外部音频叠加。两项一起驱动 Source。 |
| `exciter_target` | ModalSynth | 选择内部 MIDI 的分发目标。 |
| `exciter_articulation` | Strike | 选择一次敲击或持续激发。 |

旧 `modal_exciter` 自动化继续控制 MIDI 激发开关。使用默认音频选项时，开关在 Audio 与 Audio + MIDI 间切换。音高与激发分离后，原先依赖 Free、Scale 或 Chord 被 Note-on 临时改调的工程会产生可听差异。新版本开启 Pitched Pulse 时，激发脉冲在非 MIDI Pitch Mode 也跟随所按音符。

## 实际 Visage 界面

| 页面 | Carbon | Limestone |
| --- | --- | --- |
| Master Play / Strike | [Carbon](screenshots/carbon_master.png) | [Limestone](screenshots/limestone_master.png) |
| Master Play / Sustain | [Carbon](screenshots/carbon_master_sustain.png) | [Limestone](screenshots/limestone_master_sustain.png) |
| Resochord | [Carbon](screenshots/carbon_reso.png) | [Limestone](screenshots/limestone_reso.png) |
| ModalSynth | [Carbon](screenshots/carbon_modal.png) | [Limestone](screenshots/limestone_modal.png) |

[验证记录](verification.txt) · [宿主参数清单](parameters.json) · [前一轮 Rev 03](../rev03/README.md)
