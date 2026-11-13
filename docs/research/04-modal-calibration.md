# ModalSynth 物理标定

## 问题与依赖

现有 Modal 用独立二阶滤波器。标定按小信号频率、T60、激励、拾音分四项，继续使用已封存的实测 VST3 和 M-A 离线入口。

## 方法

- 在 MATLAB 中由频率和 T60 计算数字极点，与当前 RBJ 以及显式旋转状态逐项比对。测实际脉冲波形的极点和衰减，分开报告基频、最大谱峰和不可分辨的低能量模态。
- 在单模态与少模态实验中比较两端振型权重和频率固定时的输入/拾音扫动。将材料损耗、激励、辐射拆为独立参数，每次只改一项。
- 在 44.1/48/96/192 kHz 下使用低幅脉冲与多正弦，检查混叠、状态、自动化与合法物理节点的静音。

## 验收

报告可辨识频带内的频率和 T60 误差，线性参考目标 ±5 cents 和 T60 ±15%。旧工程和预设有可复现的原始音频对照。强非线性和重叠模态另行评估。

## 单模态标定 · 2026-11-14

当前 ModalSynth 的产品编辑器移除了 Model 选择器，新实例直接进入 Modal。早期 Strings 和 Grid 的 DSP 状态与递推分别由 `StringResonator` 和 `GridMembrane` 持有。宿主参数 `modal_subMode` 继续按原 ID、取值和自动化行为恢复旧工程。载入相关旧预设时，编辑器标注对应旧模型，并显示其参数。与拆分前的 Release VST3 对照，三种模式的脉冲、Freeze、状态往返和宿主模式自动化共七组浮点 WAV 逐样本一致。 [兼容回归数据](results/modal-focus-compatibility.json)

首项实验使用目标 **220 Hz、振幅 T60 3 s** 的单个线性谐振器。初始状态为零，仅在第 0 样本施加幅值 0.05 的单样本脉冲，拾音权重固定为 1。目标极点为 \(z=10^{-3/(f_sT_{60})}e^{\pm j2\pi f/f_s}\)。C++ 渲染产品现有 RBJ float 系数与 DFII-T 递推，以及一组双精度显式极点参考。两条路径在 220 Hz 匹配传递函数幅值，并使用同形的带通分子。每个 WAV 左为 RBJ，右为显式极点。MATLAB 用 `roots` 依系数复算极点，SciPy 从 WAV 的整周期过零间隔和 RMS 对数斜率独立估测。

| 采样率 | RBJ 实测频率 | RBJ 实测 T60 | 显式极点实测频率 | 显式极点实测 T60 |
| ---: | ---: | ---: | ---: | ---: |
| 44.1 kHz | 220.004825 Hz | 2.999823 s | 220.000000 Hz | 3.000000 s |
| 48 kHz | 219.991249 Hz | 3.000877 s | 220.000000 Hz | 3.000000 s |
| 96 kHz | 219.990847 Hz | 3.003340 s | 220.000000 Hz | 3.000000 s |
| 192 kHz | 220.177690 Hz | 2.995488 s | 220.000000 Hz | 3.000000 s |

八组均通过 ±5 cents、T60 ±15% 门槛。现有路径的最大音高误差为 1.398 cents，最大 T60 相对误差为 0.151%。显式极点仍为离线参考。后续用少模态验证几何、材料损耗、激励与拾音权重，并检查低频长衰减时 float 系数的分辨率。 [原始数值报告](results/modal-pole-calibration.json)

### 复跑

从仓库根目录执行，使用包含 NumPy 和 SciPy 的 Python。示例假设 Release 构建目录为 `build/repo-verify`，且输出目录尚未创建。

```powershell
$out = Join-Path (Get-Location) 'build/modal-calibration-run'
& build/repo-verify/Release/ResonatorResearchTest.exe --modal-pole-calibration $out
matlab -wait -batch "addpath('tools/resonator_lab/modal_calibration'); verify_poles('$($out.Replace('\','/'))')"
py -3.13 tools/resonator_lab/modal_calibration/measure_poles.py $out
```

兼容回归使用拆分前提交 `09d65ad` 的 Release VST3，以相同输入和参数渲染两个版本。报告记录模块 hash，核对输入和输出的浮点样本。

```powershell
py -3.13 -m tools.resonator_lab.modal_calibration.compare_vst `
  --host build/repo-verify/Release/SingleEffectHostTest.exe `
  --reference 'build/modal-focus-reference/MASTER SPARK.vst3' `
  --candidate 'build/repo-verify/MiawyResonator_artefacts/Release/VST3/MASTER SPARK.vst3' `
  --output build/modal-focus-validation/compare-run
```


## 四模态激励与拾音

选用现有 Modal 路径的 Pipe 形状表，前四个名义频率为 220、440、660、880 Hz。材料表选 Metal，Decay 设为 2.5，关闭 Tension、Decay Envelope、微失谐、音阶吸附、输入滤波、Drive 和 MIDI 激励。位置按 0–1 无量纲归一，使用幅值 0.05 的单样本脉冲。每次从零状态起算，静音预滚 1 s 以稳定拾音平滑。

第 m 个模态的振型参考为 φₘ(x) = sin(mπx)。每个模态以现有 C++ 二阶节在激励波腹处的脉冲响应作为基底 hₘ[n]。现有 DSP 把激励权重 φₘ(xₑ)² 写入分子，拾音使用 φₘ(0.998xₚ + 0.001)²，并以 50 ms 时间常数平滑。C++ 离线有符号对照以 φₘ(xₑ)φₘ(xₚ) 对同一基底加权。固定位置时交换 xₑ、xₚ，两者乘积相同，因而有符号对照满足互易性。实验使用理想化坐标与既有 Pipe、Metal 调音表，实测材料标定和声辐射仍待研究。 [模态展开参考](https://www.dsprelated.com/freebooks/pasp/Modal_Expansion.html)

### 对照与结果

MATLAB 和 SciPy 分别从 C++ 导出的波腹二阶节和振型公式合成 2 s 参考波形。SciPy 另从实际 WAV 的 0.12–0.36 s 和 0.80–1.00 s 窗口按四个已知基底拟合模态振幅。44.1、48、96、192 kHz 各渲染八种位置组合和一组块长复测。最大波形相对 RMS 误差为 **0.088%**。

| 对照 | 现有 Modal 路径 |
| --- | --- |
| 在中心敲击或在中心拾音 | 第二模态在所测窗口内相对波腹参考至少低 104 dB |
| 四分之一处敲击，0.45 s 时将拾音从中心移到四分之一处 | 第二模态晚窗振幅为同一时间窗参考的 99.95%–99.96% |
| 中心敲击后做同样的拾音移动 | 第二模态仍至少低 104 dB |
| 激励结束后只移动激励点 | 输出逐样本一致 |
| 尾音拾音事件使用 31 与 128 样本处理块 | 对齐事件采样点后输出逐样本一致 |
| 交换留出位置 0.37 与 0.61 | 现有映射相对 RMS 差为 0.120%–0.124%，有符号对照逐样本一致 |

48 kHz 时，Decay=2.5 的四个极点分别给出约 2.270、1.350、0.997、0.804 s 的振幅 T60。Decay 继续作为音色控制。后续材料损耗研究使用逐模态的实测或预测 T60。 [波形误差、模态权重与哈希](results/modal-position-calibration.json)

有符号对照的初次 float 实现将位置权重分别乘到驱动与拾音，192 kHz 的交换残差为 0.0631%。本轮是线性单脉冲，最终实现按线性关系将固定激励权重与拾音权重相乘后用于同一脉冲基底，消除了随驱动大小改变的 float 舍入残差。该对照在离线研究入口内运行。

### 复跑四模态实验

从仓库根目录运行。使用 Python 3.13、NumPy、SciPy、Matplotlib 和 MATLAB。输出包括原始 float WAV、MATLAB 数值、汇总 JSON、预测图，以及使用同一增益的 48 kHz 试听文件。拼接试听的第一段为四分之一处敲击，第二段为中心敲击，两段都在 0.45 s 移动拾音。

```powershell
cmake --build build/repo-verify --config Release --target ResonatorResearchTest
py -3.13 tools/resonator_lab/modal_calibration/measure_positions.py `
  --engine build/repo-verify/Release/ResonatorResearchTest.exe `
  --matlab 'C:/Program Files/MATLAB/R2025b/bin/matlab.exe' `
  --output build/modal-position-recheck
```
