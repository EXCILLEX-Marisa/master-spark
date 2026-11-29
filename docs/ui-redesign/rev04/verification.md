# Rev 04 验证记录 · 2026-11-29

## Windows Release

| 项目 | 结果 |
| --- | --- |
| Visage VST3 和 Standalone | 构建通过 |
| JUCE 回退构建 | 构建通过，CTest 9/9 |
| Visage CTest | 11/11，通过快照、控件交互、UI 合同、预设、双引擎及 VST3 宿主检查 |
| Windows 原生窗口 | 双实例、20 次关闭重开、75/100/125/150% 宿主缩放、JUCE 回退切换。六张实拍逐页核对了对应主题的背景色，Visage 控件测试覆盖了弹出菜单配色和实例间隔离。 |
| pluginval 1.0.4 | 最终 VST3 严格等级 10，通过 |
| 旧版本对照 | 103 项参数清单完全一致。55 组在 VST3 测试宿主中逐样本一致，共 2,775,264 个双声道采样帧。55 份保存的声音预设逐字节一致，两版报告的延迟均为 0。 |

55 组对照覆盖三个 Source、三个 Target、两种 Articulation、静音与音频输入、三种采样率和不同处理块长，以及三个 Modal 子模式、Blend 两端、滤波、Freeze、状态保存恢复、旁路、复位和持续按键 10 秒。JUCE UI 合同还验证旧状态和原生数值编辑。

首次并行运行 REAPER 渲染及 GUI 合同时，原生数值编辑用例出现一次焦点相关失败。独立运行完整 CTest 后通过。原生窗口缩放测试在同一台 Windows 环境完成，系统 DPI 切换和多显示器迁移未单独测试。

## REAPER 7.81 x64

隔离实例加载了 Limestone 补色前的 Rev 04 VST3。三份工程分别在同一轨道输入音频和 MIDI。MIDI 从 0.65 秒按住到 1.95 秒。每次渲染为 3 秒、48 kHz 的双声道音频。补色后的二进制在 VST3 测试宿主中重新完成了 55 组对照，输出与补色前逐样本一致。

| Source | 0.2–0.5 秒 RMS | 1.2–1.7 秒 RMS | 峰值 |
| --- | ---: | ---: | ---: |
| Audio | 0.1541515 | 0.0112037 | 0.2622792 |
| MIDI | 0.0000000 | 0.0477677 | 0.1967750 |
| Audio + MIDI | 0.1541515 | 0.0503344 | 0.2762674 |

## 本地证明文件

| 证据 | 路径 |
| --- | --- |
| Visage CTest | F:/Dev/build/visage-rev04/visage-ctest-limestone.txt |
| JUCE CTest | F:/Dev/build/visage-rev04/juce-ctest-limestone.txt |
| 原生 Visage 测试 | F:/Dev/build/visage-rev04/native-smoke-limestone.txt |
| pluginval | F:/Dev/build/visage-rev04/rev04-pluginval-limestone.txt |
| 音频和预设对照 | F:/Dev/build/visage-rev04/audio-comparison-limestone.json |
| REAPER 工程和音频 | F:/Dev/build/visage-rev04/reaper |
| Visage 快照 | F:/Dev/build/visage-rev04/Testing/visage-shell |

VST3 模块 SHA-256 为 ca556b30f709909d22b063df37631a862ed1eb9b842c76d1cf1620a6e0eb4471。Standalone SHA-256 为 096c79451347826560573224243e8fc157e3528a4adfe9794e8786cb0e573ac3。

## 系统安装复核

Windows 系统 VST3 的两个文件与已验证候选包的哈希一致，VST3 组件 ID 与上一版一致。旧系统包已备份并复核哈希。直接从系统目录加载新版后，12 组宿主配置的状态与编辑器检查通过，pluginval 严格等级 10 通过。
