# 字体资源 / Font handoff

- 主字体：Inter；复用仓库已有 Inter-Medium / Inter-SemiBold 资源和嵌入路径，以实际 checkout 的资源目录与 `THIRD_PARTY_NOTICES.md` 为准。仓库 V3 HTML 引用 `../../../Resources/fonts/Inter-Medium.ttf`，历史 V4/V5 原型同时引用 SemiBold；执行前核对当前 CMake 与 Visage 字体注册。
- 本包独立提供字体规范与字体来源引用，不附带 TTF/OTF/WOFF 二进制，也不要求联网下载新字体。当前资源缺失时由项目负责人确认；不替换为未经授权的字体。
- 字重：正文和数字优先 Regular（已有则用），标签 Medium，模块名称和导航 SemiBold；若缺 Regular 则 Medium。Visage tracking 默认 0；固定宽数字槽或 tabular figures；实际字形可读性优先于静态 SVG 的字体 fallback。
- 逻辑字号：品牌 18、页名 13、模块 12–14、标签 10–12、数值 14–18、主读数 30–42、状态 10–11。禁止 Master 主区无意义小字。重要功能不依赖 8px 微标注。
- 截图验证：确认字体注册、数字稳定、¢、负号、斜杠、箭头、升降号、单位、中文 IME 数值编辑及长预设名。若系统 fallback 渲染与 SVG 预览不同，按实际 Visage 截图调整。
