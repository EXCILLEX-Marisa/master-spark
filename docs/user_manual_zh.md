# MASTER SPARK 用户手册（历史 0.6.14）

本文保留旧版本参数和路由说明。当前界面与操作请使用 [0.6.20 beta 候选快速上手](master_spark_beta_quickstart_zh.md)；下文的 Series、Cross-feedback、Chord Octave 与旧 Link/隐藏开关说明不代表当前产品行为。

Miawy Resonator 是一个立体声共振器效果器：**Resochord**（六弦反馈共鸣和弦）与
**ModalSynth**（模态共振器）并联处理同一输入，Blend 决定两者比例，Dry/Wet 只混一次干声。
支持 MIDI，零报告延迟。

## 快速上手

1. 加载插件，`Dry/Wet` 拉到 1，`Blend` 拉到 0（纯 Resochord）。
2. 播放音轨——前三个 comb（C4/E4/G4 附近）会跟着输入"唱"起来。
3. 想要和弦感：`Scale Mode` 切到 Chord，`Chord Table` 选 Major Triad 或 Harmonic 1。
4. 想要华丽高频：`Excite Air` 0.6 左右，`Buzz` 0.3–0.6，
   `Shimmer` 0.4–0.8，`Even Level` 0.4–0.7。（`String Loop` 默认开启，无需设置。）

## Resochord 参数

### 共振器
- **Comb Mode**：Harmonic（标准）/ Negative（反相，暗色）/ Dispersion（环内全相散，金属感）。
- **Cross-feedback**：弦间互馈，0.10 以内安全；会让和弦"糊"成一体。
- **Strike**：0.6.14改为起音驱动的短噪声激励，帮助敲响/拨响弦的泛音，不是干声音头增强器。用平滑能量的上升与谷值重触发识别起音，每次送出约8ms的柔性带限脉冲；25ms最短间隔防连抖，持续低频不应按每个波峰反复喂噪声。先从0.1–0.3尝试，开大增加共鸣的敲击性，不直接加工干声。
- **Tilt**：湿信号输出倾斜，+1 亮 / −1 暗（500Hz/2kHz 搁架对）。
- **Comb Spread**：六弦立体声展开（等功率律）。
- **Softness**（0.6.22 新增，替代原 Input Position）：Plasmonic 式柔软听感研究旋钮。
  一个旋钮联动四件事，全部随旋钮交叉淡化：①激励过 1.8 kHz 软化（软锤头音头）；
  ②环内 2.4 kHz 柔化（缩短高频窄峰寿命，f0 损耗由 String Loop 补偿公式偿还，
  T60 面板值仍成立）；③饱和级淡向线性（Plasmonic 该路径无波形整形，密集泛音簇
  过饱和是互调粗糙度的直接来源）；④Even Level 均匀尾加深（推向 Plasmonic 的
  常开 2/(1+L) 归一）。**0 = 与旧版逐位一致**。建议：本底偏亮偏冲先试 0.3–0.6；
  想要接近 Plasmonic Sympathetic 的软尾，0.7–1.0。
- **Pickup position**：拾音点在弦上的位置，0 为经典写读拓扑；
  挪开会改变谐波结构（类似拾音器位置）。
- **Output Guard**（默认 Off）：湿信号 −1 dBFS 软拐点限制。密集和弦 + Strike + Buzz
  推满时开启，瞬态永不削顶；关闭时与旧版逐位一致。
  该开关当前未在面板显示，可在宿主的插件参数自动化里访问。

### String Detail（华丽感五件套）
- **Excite Air**：激励路径高频搁架（2.4 kHz，最高 +15 dB，随阻尼变暗自动增强）+ 电平补偿。
  "越暗越亮"的补偿——阻尼拉低后不再发闷。
- **String Loop**（默认开启；面板未放开关，始终生效，宿主自动化里仍可关闭）：
  反馈环换成全通分数延迟 + TPT 低通 + 2 Hz 直流阻断，按每根弦的基频
  补偿滤波相位（音高精确），并偿还环内损耗使 T60 面板值成立。
- **Buzz**：0.6.12按“旧性格保留、低频少作用”的方向调整。2·f0滑动拾音与非线性咬合感在中高频恢复，350Hz附近渐进减弱低频/中低频影响；不再把所有音头一起避让。原主输出及反馈不改，不恢复旧的全频激励回声；起音可以有中高频纹理，但不以加强kick低频打击为目标。单声道输入的宽度仍由Spread/Shimmer决定。Buzz开启的音色是有意变化，不保证逐样本复现旧版。
- **Even Level**：每弦按近期环电平自适应提升（最高 +6 dB），衰减中的弦保持存在感。
- **Shimmer**：三件超频套装——6.8 kHz Sparkle 架（随阻尼增强）、右声道拾音相位去相关
  （立体声光晕）、响度驱动的 Swell 绽放反馈。
- **Bow**：0.6.13改为跟随外部音频的拉弦延续，不是常开噪声源。有输入时渐渐补充弦环能量，输入停下后释放运弓驱动，弦本身仍按Decay自然衰减；不会把整条湿声硬切掉。先从0.2–0.4尝试。纯静音不发声，内部共鸣和交叉反馈不会维持起弓；仅有MIDI不单独开弓，MIDI调音与Strike保留原逻辑。
- **Bow Pressure**：实时控制柔性摩擦的驱动与力量上限，20ms平滑；低压力更轻，高压力更有咬合。0.6.13修复旧版运行中压力未送达实际计算的问题。Buzz维持已接受的0.6.12风格；Bow=0音频不变。

### 音高与和声
- **Scale Mode**：Free（按 comb 频率自由）/ Scale（量化到音阶）/ Chord（根音+和弦）/
  MIDI（每弦分配音符）/ MIDI All。
- **Chord Table**（Chord 模式）：19 个声部预设（Major Triad / Lydian 13th / Harmonic 1/2 /
  Guitar 等），内置设计微失谐——同度也带慢拍。Legacy Intervals 保留旧的音程步进方式。
- **String Detune**：结构化每弦失谐，弦间反向漂移（最高 ±92 音分）——"活和弦"底色。
  所有调音模式生效。
- **Root / Scale Type / Chord Octave**：根音、音阶、八度。
- **Comb Link**：弦 1 的 Feedback/Damping/Level 覆盖全部已启用弦。
- **Detune 1–6**：每弦手动失谐（±200 音分）。
- **Chord Interval 2–6**：仅 Legacy Intervals 档使用的音程步进。

### 每弦（COMB 1–6）
- **On / Freq / Feedback / Damping / Level**：开关、基频（20 Hz–20 kHz）、反馈（0–0.99，
  内部换算为等效衰减时间）、阻尼（200 Hz–20 kHz 环内低通）、电平。

## MIDI
- Scale Mode = MIDI：音符按顺序分配到弦；MIDI All：全部按住音符优先。
- 非 MIDI 模式下note-on参与弦音高分配；当前Strike由音频起音触发，不是独立MIDI噪声敲击器。

### 0.6.5 多体耦合与模态非线性
- **Routing**（Dynamics 区，默认 Parallel）：切到 **Series** 后插件从"两台并联效果器"
  变成"一件物理乐器"——弦（Resochord）振动经琴桥（直通 + 1.2 kHz 一阶低通的桥点响应）
  传给木身（ModalSynth 模态库）。Blend 在 Series 下不参与混音。
- **Bridge Coupling**：多少弦能量过桥进木身。低 = 单薄电声感，高 = 整体木质绽放。
- **Body Level**：Series 下木身与弦的读出比例。0 = 纯弦，1 = 纯木身共振，
  0.65 附近是"带木尾的和弦"。
- **Modal Tension**（Acoustic Space 区）：模态域非线性——环内电平越大，全体模态
  频率块级上移（gong/tam-tam 的涨音）。偏移上限一个半音，平方律让弱奏保持音准。
  默认 0 = 精确调音。Parallel 模式历史输出逐位不变。

### ModalSynth 0.6.1 新增：Grid 膜（2D 物理波传播）
- Sub Mode 选 **Grid**：20×20 圆形膜的真实波动方程求解（FDTD），不再是模态近似——
  敲击后波纹在鼓面上真实传播、反射、叠加。
- 击点：Excitation Pos = X，Membrane Hit Y = Y（中心 = 基频主导，边缘 = 高模态亮）；
  听点：Listening Pos = L 声道拾音，R 声道自动镜像到对侧（立体声宽度真实来自空间）。
- Decay 直接控制膜的阻尼；MIDI 音高跟踪基频（高音高自动多子步求解）。
- **Inharmonicity 旋钮在 Grid 模式 = 非线性张力**：振幅越大膜面越绷、音高爬升
  （tam-tam/gong 效应），大力度敲击会听到音头涨音。
- **注意**：Freeze 在 Grid 模式 = 冻住当前波形（不再接受新输入），不是持续激励的
  无限延音——要持续驱动的无限锣，把 Decay 拉到 10 秒即可。

### ModalSynth 0.6.4 高频重构
- **模态表解析延拓到 32 项**：Plate 按方板 (m²+n²)/2 简并对劈裂序列、Beam/Cantilever 按
  真实梁渐近线延拓（旧的"超频折叠堆叠"废除——超声模态现在诚实地静默，而不是堆在
  一个频率上）。Modes 上限 64 → 32（省一半 CPU），默认仍 24。
- **幅度延续律放缓**：材质表 16 项之外按每材质专属斜率延续（Metal ×0.93 等），
  5 kHz 以上模态不再被 ×0.85 外推按死。
- **高频衰减地板**：高频模态衰减时间 τ 有下限（τ₀·(f0/f)^0.75，随亮度缩放）。
  旧版 3.4 kHz 处 τ≈1.4 ms（高频只响音头）；现在默认态高频 τ≈18–24 ms，
  Brightness 拉高后可达数百 ms——持续听感里的"亮层"由此而来。
- **Excitation/Listening Pos 默认 0.27 / 0.41**（原 0.5/0.5 恰好是 sin² 节点，
  静音一半模态）。想刻意要"只有奇次泛音"的空心音色，把两个位置拉回 0.5 即可。

### ModalSynth 0.5.1 新增（Rings/Corpus 设计启发）
- **Structure**（Modal 模式）：Rings 式查表刚度。0.25 = 精确谐波级数；低于 0.25 泛音向基频
  聚拢成非谐波簇；高于 0.25 逐渐展开、高阶越拉越远。与 Inharmonicity（随机微失谐）正交。
- **Odd/Even Stereo**（Modal 模式）：奇数/偶数模态分离到左右声道（Rings 主/辅输出拓扑）。
  0 = 经典单声道输出。
- **String 模式 Decay 拉到 9.5 秒以上**：环增益平滑滑向自持——无限延音不再需要 Freeze 开关，
  往回拉即恢复衰减（Rings damping≥0.95 机制）。

## 已知局限（诚实清单）
- **ModalSynth Freeze** 时尾音理论上无限——宿主离线渲染（bounce）按插件报告的
  60 秒追加长度截断。Resochord 侧尾音报告随参数动态计算（上限 120 秒）。
- **经宿主自动化关闭 String Loop 时**振铃音高略低于面板频率（Legacy 环阻尼滤波器的固有群延迟，
  330 Hz 处约 −16 音分）——精确音高请保持 String Loop 开启（默认即开）。
- Resochord 是零延迟反馈拓扑，不做过采样；极高频弦（>8 kHz）+ 低阻尼时高频可能有
  轻微混叠，属设计取舍。
- 授权层说明：SynesthiaFX（同厂另一产品）的机制研究仅用于设计启发，本产品未复制其
  任何代码或采样。

## 系统要求与宿主
- Windows VST3 / Standalone（macOS AU 构建可用，未官方验证）。
- 已验证：插件格式级宿主契约测试（装载/自动化/bounce 长度/状态往返）。
- 建议宿主：Reaper、Bitwig Studio、Ableton Live、Studio One。

## 一页配方

| 目标 | 设置 |
| --- | --- |
| 银色弦乐铺底 | 3 弦 Fb 0.97 Damp 3500 + Air 0.65 + Buzz 0.4 + Even 0.6 |
| 大教堂合唱 | 6 弦 Fb 0.985 + Chord Table: Lydian 13th + String Detune 0.4 + Shimmer 0.6 + Guard On |
| 金属打击质感 | Dispersion 模式 + Strike 0.7 + Buzz 0.6 + Spread 0.8 |
| 八度云 | Chord Table: Octaves + String Detune 0.6 + Air 0.8 + Even 0.8 |
