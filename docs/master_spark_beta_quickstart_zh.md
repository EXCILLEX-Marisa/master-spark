# MASTER SPARK — beta 候选快速上手（0.6.21）

厂商 EXCILLEX。Windows 64 位 VST3 / Standalone。此文件对应当前候选，公开 beta 的版本与发布时间由用户确认。

## 加载与基本混音

插件安装目录：`C:\Program Files\Common Files\VST3\EXCILLEX\MASTER SPARK.vst3`。更新后重新加载实例；如宿主仍显示旧版本，请重扫插件。界面左上角可查版本。

Resochord 与 ModalSynth 始终并联接收输入，切换页面不会关闭任何引擎。Blend 左侧为 Resochord，右侧为 ModalSynth；Dry / Wet 统一混入一次原始干声。Output 后是可选的零延迟采样峰值 Limiter；Bypass 返回原始输入。

## Resochord

1. 先把 Blend 拉向左侧，播放音轨。六条竖向 Level 独立控制各弦；点击 STRING 标题只选择编辑对象。
2. Pitch mode 选 Scale 时，右侧菜单只显示音阶；选 Chord 时只显示和弦，String 1 Frequency 决定和弦音区。两种选择独立保留。
3. Comb Link 默认 On，共享 String 1 的 Feedback / Damping；各弦 Level 始终独立。String Loop 默认 On，也可在顶部关闭。
4. 需要音色变化时，再少量增加 Strike、Buzz、Bow 或 Shimmer；Detune 用来增加弦间拍频和宽度。
5. 旧自定义和弦会显示 Custom (saved)，旧状态保持；逐弦 Scale steps 不再作为界面控制。

## ModalSynth

1. Blend 拉向右侧，Model 选择 Modal / Sympathetic / Inharmonic / Grid。
2. Sound 页左侧只显示该模型实际使用的参数。Modal 调共振体、材质与模态关系；两种弦模型调衰减、亮度和弦特性；Grid 调衰减、非线性与空间位置。
3. 右侧 Drive 对进入共振体的激励作饱和；Input filter 处理外部音频。四个控件始终在固定位置：Off 时 Cutoff 灰显，只有 Hi Shelf 启用 Shelf gain。
4. MIDI Exciter 页集中放内部脉冲与物理锤。启用 MIDI exciter 后发送 MIDI note-on；Hammer 越大越偏向物理锤，Hardness 调锤子的起音。
5. Velocity brightness 只用于 Modal 模型，即使 MIDI exciter 关闭，也可由 MIDI 力度控制。音高行为由常驻的 Pitch mode 栏设置。

## 工程、预设与输入

Save / Load 保存或加载 `.resonator` 声音预设。Reset 恢复参数默认值并清除尾音；旧工程已保存的关闭开关会继续恢复为 Off，不会被新实例默认值覆盖。

数字区双击打开 Windows 原生数值输入，Enter 提交、Esc 取消。界面固定 1080×720；Settings 可切换两套皮肤。

## 反馈信息

报告问题时请附：插件版本、DAW 及版本、采样率、块长、使用的模型、预设与复现步骤；CPU 问题请注明是在刚加载、调参后、持续播放还是尾音阶段发生。

本轮自动检查、声音精确对照与本机 CPU 测量见 `reports/0.6.21/acceptance.md`。0.6.21 延续 0.6.20 的界面，优先减少计算开销；ModalSynth 物理算法改造暂缓。公开前的实际 DAW 操作和听测仍由用户确认。
