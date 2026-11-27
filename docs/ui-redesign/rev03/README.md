# MASTER SPARK / Visage Rev 03

Rev 03 已接入 MASTER SPARK 0.6.24 的 Windows VST3 和 Standalone。Windows 常规构建默认使用 Visage。首次打开仍进入 Resochord，页签切换属于编辑器实例状态。Settings 提供 Carbon、Limestone 和渲染器切换。GPU 窗口创建失败时由 JUCE 编辑器接管。构建时可用 `-DMS_ENABLE_VISAGE=OFF`，也可用 `scripts/build_source.ps1 -JuceOnly` 验证纯 JUCE 版本。

- Master Play 采用上下三等分布局。双引擎路径图区只读。混合环控制 Blend，Signal 区使用插件的 Scope、L/R 峰值和 GR。Dry / Wet 与 Output 在底栏。
- MIDI Exciter 移到 Master Play，维持 ModalSynth 的实际作用域。各引擎的 MIDI 音高模式保留在引擎页。四种激发开关与 MIDI 音高组合均覆盖现有启用规则和音频一致性测试。
- Resochord 的五度圈将弦的频率投影到最近的半音，静音弦使用独立标记。驻波形状以真实峰值控制振幅。ModalSynth 的谱线是按设定基频计算的参数预览，Body 和 Contact force 标明为示意。
- 读数经原生 Win32 EDIT 和原参数解析路径提交。圆弧拖动、Shift 精细、双击恢复或录入、弦选择代理、切页结束手势均使用现有参数绑定。
- [设计交接包](../../../handoff/MASTER_SPARK_Visage_Design_Pack_03/README.md)
- [参数映射](parameter-map.md) · [100 个宿主参数清单](parameters.json) · [验证记录](verification.txt)

## 实际 Visage 渲染

截图使用固定参数和遥测输入，画面由正式插件共用的 Visage 控件绘制。保存的截图是 1080×720，快照测试同时运行 2160×1440 和两种 legacy 页面。

| 界面 | Carbon | Limestone |
| --- | --- | --- |
| Master Play | [Carbon](screenshots/carbon_master.png) | [Limestone](screenshots/limestone_master.png) |
| Resochord | [Carbon](screenshots/carbon_reso.png) | [Limestone](screenshots/limestone_reso.png) |
| ModalSynth | [Carbon](screenshots/carbon_modal.png) | [Limestone](screenshots/limestone_modal.png) |
| 控件样板 | [Carbon](screenshots/kit_carbon.png) | [Limestone](screenshots/kit_limestone.png) |

## 验证范围

基线来自 216502b6 加已有 P5 工作树，Visage 11/11、JUCE 9/9。Rev 03 收录了已有 P5 在 GitHub 缺少的 ModalSynth 界面与共享模态常量。DSP 方法和形状／材质表与 Git 基线逐项比对，宿主参数清单与改版前逐字节一致。

Windows 窗口测试覆盖默认挂载、双实例、连续开关编辑器、75% / 100% / 150% 的宿主缩放和手动 JUCE 回退。工厂预设、插件状态、自动化以及带 GUI 的 pluginval 严格级别 10 也在验证范围内。性能比较缺少同宿主、同配置的 P5 帧时间记录。Reaper、Live、Bitwig 和 Cubase 的完整 DPI 矩阵、GPU 初始化故障注入、系统屏幕阅读器和中文 IME 实机检查仍待完成。
