# 静态交付验证

- 28 个 SVG：XML 解析成功，单文件 ID 无重复，无嵌入图像；CairoSVG 全部渲染成功。
- 6 张页面及 4 张组件板 PNG 均为 2160×1440（2× 逻辑尺寸）。HTML 相对资源链接已检查。
- 人工查看 Carbon Master/Resochord、Limestone ModalSynth、Carbon 控件样板，修订 Master 标题间距与信号路径。
- 未编译 Visage、未检查真实 DAW 宿主、未执行 DSP 回归；数值、曲线和遥测均为静态示意。实际验收见 ACCEPTANCE.md。
- 字体二进制未包含，独立 FONT_SPEC.md 说明复用仓库资源。
