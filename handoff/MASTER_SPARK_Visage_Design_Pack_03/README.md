# MASTER SPARK — Visage UI Design Pack 03 · Final handoff

2026-11-27 · EXCILLEX · 1080 × 720 logical px

本包是下一轮 UI 改版的设计合同与视觉资源，不是插件新功能需求书。以仓库 V3 定稿的功能、参数、行为为基线，吸收 Slate + Ash 的平面构成与编辑式排版、Blinksonic 的几何符号及图形交互方法。两个主题采用完全相同的页面结构。Rev 03：最终视觉交接。开放圆弧控件替代多数标量滑块；Master Play 上下各三个等宽区域，03 Engine paths 仅显示信号路径；ModalSynth 上方去除材质/模式选择块、扩大物体视图。延续 Rev 02：MIDI Exciter 整组迁往 Master Play，MIDI 音高模式留在各引擎；未来全局激发语义详见 `spec/MIDI_EXCITATION_CONTRACT.md`。推荐 Carbon 为默认，Limestone 为浅色替代。

## 给 Codex 的阅读顺序

1. `CODEX_HANDOFF.md`：任务边界、工程约束与实施顺序。
2. `spec/VISUAL_SYSTEM.md`：颜色、文字、图形、控件和交互规范。
3. `spec/PAGE_CONTRACT.md`：三页布局、V3 参数保留表、图示语义。
4. `spec/design-tokens.json`：机器可读的主题及尺寸。`assets/boards/` 是本轮新绘制的双主题组件样板；`assets/icons/` 是 18 个独立 SVG 几何图标。
5. `reference/`：已同步 MIDI Exciter 页面迁移的三页静态 SVG 与 PNG 对照，每主题三页。这些是 Rev 03 最终视觉方向的布局基准，控件形态已经同步；实际文字、数值、可见性和 DPI 由源码决定。
6. `spec/MIDI_EXCITATION_CONTRACT.md`：激发、音高、带音高脉冲的独立语义与迁移阶段。
7. `fonts/FONT_SPEC.md`：独立字体目录及仓库字体复用规范；无字体二进制。
8. `spec/FINAL_REVISION.md`：最后一轮决策、坐标与优先级。
9. `spec/ACCEPTANCE.md`：验收检查与回归测试合同。

可以直接打开 `preview.html` 浏览全部页面参考及组件样板。所有 SVG 都是可编辑的矢量图形，无生成式位图；没有字体文件随包发布。设计不要求引入 SVG 解析器，建议用 Visage 原生图元重建。

## 来源与优先级

- 仓库： https://github.com/EXCILLEX-Marisa/master-spark
- 功能基线：`docs/ui-redesign/mockups/master-spark-ui-v3.html`（读取时 blob SHA `54d1b31f10d828a29c7878a1bfb8036c14f21b0c`）。
- 工程约束：`docs/ui-redesign/HANDOFF.md`（文档内日期 2026-11-20），实际分支可能已继续开发，执行时检查最新源码。
- 视觉基线：此前对话确定的 Carbon / Limestone 三页配色探索、几何符号、控制器分类与三页职责。旧参考图里字体、间距、颜色的细节与本轮 Token 存在差别，以新规范为准。
- 当前源码 / `EditorModel` / 行为测试优先于静态稿中的示意参数；用户明确的需求优先于包内建议。若现有参数范围、命名或状态与稿件冲突，保留实际语义并记录差异。

本包没有修改 GitHub，也没有编译或验证 Visage 实机。图示、频谱、输出读数及状态均为静态设计数据；实际交互和遥测绑定需由 Codex 在目标仓库验证。本包的三页、双主题和组件样板均已导出 SVG/PNG；允许在保证对称、无重复控件及完整参数覆盖的前提下按实机调整。
