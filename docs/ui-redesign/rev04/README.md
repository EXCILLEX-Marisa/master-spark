# MASTER SPARK · Visage Rev 04

以全局激发器版本 5fb66cf9 为基线，将 MASTER_SPARK_Design_Pack_04 接入正式插件的 Visage 编辑器。逻辑画布为 1080 × 720，沿用 Inter 和现有原生 Win32 数值输入。

## 实现对照

| 区域 | 本轮实现 |
| --- | --- |
| 共用控件 | 两套主题均已更新。主旋钮将固定数字槽的读数放进弧中心，单位根据空间换行。有符号参数以绑定提供的真实零点为基准。底栏保持紧凑旋钮。 |
| 交互 | 分段选中下划线、开关对勾、独立焦点轮廓、悬停和拖动状态。双击数值打开原生输入，双击弧区恢复默认。新增分段方向键和开关键盘操作，原有 Shift 精调、宿主手势和弦选择锁定继续使用。 |
| Master Play | 保留全局 Source、Target 和 Articulation 绑定。路径图跟随信号源、MIDI 目标和旁路状态，输出轨迹、峰值与限幅衰减取自处理器。 |
| Resochord | 整理六弦、五度圈、弦检查器和四个下方模块。弦的动态波形体现实际峰值，右侧条形继续显示各弦设置的 Level。 |
| ModalSynth | 整理频谱、形体示意和位置控件，保留旧 Strings/Grid 的条件布局。输入滤波与模式位置仍使用当前参数，力度到亮度保留在该页。 |

## 两套配色

Carbon 沿用 Rev 04 的冷石墨底色 `#1A1C1D`。Limestone 在交接稿的暖石灰方向上重配了底色 `#F0EEE6`、面板、分割线、轨道、文字及各功能强调色。相比交接稿的 `#E9E6DD`，本地实现提升了浅色背景的亮度，并加深读数和控件标记。

Visage 主界面和弹出菜单、JUCE 回退及设置菜单使用这两套颜色。禁用的下拉项、开关和读数使用主题中的低强调文本色。

## 插件实拍

以下为 Windows 原生 Visage 子窗口中，新建插件实例的默认状态。此环境捕获的物理分辨率为 1688 × 1125。

| 页面 | Carbon | Limestone |
| --- | --- | --- |
| Master Play | [截图](screenshots/carbon_master_init.png) | [截图](screenshots/limestone_master_init.png) |
| Resochord | [截图](screenshots/carbon_reso_init.png) | [截图](screenshots/limestone_reso_init.png) |
| ModalSynth | [截图](screenshots/carbon_modal_init.png) | [截图](screenshots/limestone_modal_init.png) |

另有 40 张 Visage 原生渲染快照，覆盖三页、两主题、75/100/125/150% 缩放、200% 导出，以及 Strike、Sustain、旧子模式和控件状态。快照工具使用确定性输入，实拍图使用实际默认参数。两者的文件位置见[验证记录](verification.md)。

## 兼容性

DSP、参数定义、自动化、状态和预设格式沿用基线。无需新增迁移步骤。JUCE 回退界面继续通过现有模型提供完整参数操作。
