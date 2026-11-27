# Rev 03 参数映射

核对基线为提交 216502b6 加工作树已有的 P5 实现。正式插件有 100 个宿主参数，EditorModel 管理其中 88 个。下表中的 ID 沿用原有范围、步长、默认值和格式，由 APVTS 和 ControlModel 提供。解读宿主参数时可查同目录的 [100 个参数清单](parameters.json)。

| 位置 | 现有参数 ID | 条件和交互 |
| --- | --- | --- |
| Master Play / Engine blend、引擎页底栏 | `blend` | 同一个比例。Master 显示双色环，引擎页显示短比例轨。两处随页面互斥。 |
| 三页底栏 | `mix`、`outputDb` | Dry / Wet 与 Output。Output 使用现有参数映射换算 0 dB 的位置。 |
| Master Play / Signal | `reso_outGuard`、`bypass` | 延用 Limiter 和 Bypass。电平、GR 和输出波形由处理器遥测提供。 |
| Master Play / MIDI Exciter | `modal_exciter`、`modal_excPitch`、`modal_hammer`、`modal_hardness`、`modal_velBright` | ModalSynth 专用。Pitched Pulse 和 Hammer 受 Exciter 开关控制，Hardness 还要求 Hammer 大于零。Velocity → Brightness 独立启用，只在当前 Modal 算法提供，旧 Strings / Grid 隐藏。 |
| Resochord / String field、String inspector | 六组 `reso_c{1..6}On`、`reso_c{1..6}Freq`、`reso_c{1..6}Fb`、`reso_c{1..6}Damp`、`reso_c{1..6}Lv`，以及 `reso_det{1..6}` | 弦图保留静音、选弦、电平。检查器编辑当前弦的频率、反馈、阻尼和失谐。Link 状态下受链接影响的控件遵循模型的启用规则。 |
| Resochord / Pitch | `reso_scMode`、`reso_scRoot`、`reso_scType`、`reso_detuneSens`、`reso_combLink`、`reso_stringLoop` | Free、Scale、Chord、MIDI、MIDI All；和弦选择沿用 `reso_scType` 的上下文菜单对 `reso_chordTable` 的映射。 |
| Resochord / Model | `reso_combMode` | Harmonic、Negative、Dispersion 的连续形变。 |
| Resochord / Excite | `reso_strike`、`reso_exciteAir`、`reso_bow`、`reso_bowPressure` | 参数保留，图形显示接触与持续激励的示意。 |
| Resochord / Tone | `reso_softness`、`reso_buzz`、`reso_evenLevel`、`reso_shimmer` | 原参数及用途，曲线为示意。 |
| Resochord / Space | `reso_outputPosition`、`reso_tilt`、`reso_combSpread` | Pickup 在弦图与位置控件共享绑定。 |
| ModalSynth / Pitch | `modal_scMode`、`modal_scRoot`、`modal_scType`、`modal_freq` | Free、Scale、Scale All、MIDI、MIDI All 及原音高绑定。 |
| ModalSynth / Body | `modal_freeze`、`modal_shape`、`modal_mat`、`modal_decay`、`modal_bright`、`modal_stretch` | Shape 与 Material 只在下方 Body 编辑。Grid 保留 Freeze、Decay，Strings 另保留 Bright。 |
| ModalSynth / Resonance | `modal_spread`、`modal_inharm`、`modal_tension`、`modal_pipe` | Strings 保留 Spread、Inharm 和 Pipe，Grid 保留 Inharm。 |
| ModalSynth / Position | `modal_excite`、`modal_listen`、`modal_stereo`、`modal_modes`、`modal_decEnv`、`modal_hitY` | 前两项与物体图中的手柄共享参数。Modes 为 4–32。Grid 保留 Excite、Listen、Strike Y，Strings 隐藏位置控件。 |
| ModalSynth / Input | `modal_harmonics`、`modal_excFiltMode`、`modal_excFiltCut`、`modal_excShelfGain` | 七种原始滤波选项。Cutoff 在 Type 非 Off 时启用，Shelf 仅在 Hi Shelf 启用。 |

其余 12 个参数继续由宿主、旧工程或上下文映射访问。其中 `modal_subMode` 由存档或自动化恢复。新页路由是编辑器实例状态，Page、Scale、Skin、Preset 等操作沿用原先的宿主参数和存储边界。
