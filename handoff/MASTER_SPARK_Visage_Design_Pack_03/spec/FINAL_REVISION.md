# Rev 03 / 最终设计冻结与实施优先级

本次是视觉交接最终轮。保留 V3 参数、DSP、自动化及预设兼容性；沿用 Rev 02 MIDI Exciter 迁移。本文覆盖旧原型中与以下内容冲突的建议，Codex 自定代码阶段与实现细节。

## 1. 控件：圆弧、节点、位置，不统一滑块

- 大多数连续标量：开放 270° 圆弧、细轨、简洁指针或圆点、外置数字；紧凑控件使用约 24 px 圆弧配 14–16 px 数字，主控可放大。保留拖动与数字输入，所有命中区至少 24×24（优先 32×32）。标量弧仅改变视觉，不将纵向拖动变成角度直接映射；使用实际 binding 映射、范围和启用状态。双极弧以真实零点作为 datum，例如 Output 若为 -24..+12 dB 且线性归一化，零点是 2/3；不要假定中点。禁用不可写入。
- String Model、Shape、Material：连续形变节点，不把锚点变成离散模式切换。Shape / Material 仅下方 Body 控制；节点数核对实际实现。Pickup、Excite、Listen：图形手柄加精确数值；有必要才保留短线性位置轨。Fine、每弦电平可以用线性轨。Modes 是实际整数范围，数值与刻度而非随意设八个档位。
- 实施视觉基准见 `assets/boards/*-control-grammar.svg`，布局见 `reference/`。禁止全部恢复传统旋钮或全部改滑块。

## 2. Master Play 对称布局与职责

1080×720；header 0–54；主区 54–399；下区 399–676；footer 676–720。两个内容行均采用 x=0/360/720/1080 的等宽三列，左右 inset 20，中心轴 x=180/540/900。上区：Resochord readout / 02 Engine blend / ModalSynth readout（左右是共同的引擎总览 01）；底区：03 Engine paths / 04 MIDI Exciter / 05 Signal / Limiter。

03 是既有并行湿声路径的只读图示，不放控制器。输入分叉、双引擎、湿声合并对称；图示与源码不符时按源码修正，保持对称。没有路由选择、反馈耦合、虚构实时能量。

02 主区唯一 Blend 控件，双色比例环按实际 R/M 显示比例。04 保持旧 Exciter、Pitched Pulse、Hammer、Hardness、Vel→Bright（当前 ModalSynth only），两开关、曲线与三个等距圆弧。05 负责 Scope、L/R Peak、GR、Limiter、Bypass；必要单位保留。Master footer 独占 Dry/Wet、Output，剩余为必要状态。主区和 footer 不复制同一控件或电平读数；其他引擎页保留快捷 Blend、Dry/Wet、Output、Peak，并与 Master 共用真实状态。静态图里的接触力、振型和输出 trace 是示意，实施时禁止伪造 live 数据。

移除品牌副标题、`Existing V3 master controls`、`Pitch modes remain in engine pages`、`Performance overview` 等常驻小字；保留功能名、作用域、读数、单位、必要示意标记与状态。帮助保留于已有帮助机制或非侵入式展开视图。

## 3. ModalSynth Body/Shape

原材质选择条删除；主物体示意从 150×150 放大到约 189×189；仍保留 Excite / Listen 位置标记和只读数值。Shape、Material 仅下方 Body 参数区操控，不新增模式选择块，也不删除当前合法旧子模式所需控件。Pitch MIDI 控制保留，MIDI Exciter 整组迁至 Master。其余 Modal 参数完整保留。

## 4. 独立交付资源

字体规范 `fonts/`，独立矢量符号 `assets/icons/`，控件/符号总览 `assets/boards/`，三页双主题设计稿 `reference/`，文档 `spec/` 与根目录实施任务。`preview.html` 可本地浏览。SVG 只作参考和几何资产，Visage 实现应使用原生绘图，不整图贴入 UI。无字体二进制，无生成式图像。

## 5. 验收优先级

用户确认的 Rev 03 决策 > 当前源码及参数/行为合同 > Rev 03 设计稿与 Token > 旧版视觉建议。参数语义有冲突时保持实际行为并报告。交付真实 Visage 三页×双主题截图、参数映射、测试日志和已知差异；此设计包没有编译或修改仓库。
