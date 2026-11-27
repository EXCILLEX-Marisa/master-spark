# 03 / 验收与回归检查

## 视觉验收（六张真实截图）

- [ ] 1080×720 逻辑布局，三页 × 双主题；100% 下检查文字、轴标、图标及拖动区域；另查现有 UI 缩放范围的最小/最大值及宿主 DPI。
- [ ] Carbon 整页统一深色，Limestone 整页统一浅色；没有大面积相反明度的显示屏与控制区；两个主题几何位置一致。
- [ ] 页面视觉中心有区分（弦 / 模态物件 / 全局混合）；减少规则线及相同控件反复出现；图形有参数语义。
- [ ] 字号、字重、对齐、实际单位、焦点色统一；重要文字/可操作边界满足可读性目标；无溢出、截断、重叠、文字跳动；长预设名与极端读数有合理处理。
- [ ] 所有图标由原生几何图元实现，无位图 UI；禁用、选中、静音、焦点状态同时具有非色彩提示。
- [ ] 五度圈音名顺序、和弦顶点、根音、静音状态正确；模态图轴单位、频率、数量与实际参数一致；示意和真实遥测明确区分。
- [ ] 无新增调制源、宏、场景、播放控制或其他未经批准功能。

- [ ] Master Play 上下三等宽模块对齐，无无意义的小字；03 Engine paths 只读，04 MIDI Exciter、05 Signal/Limiter 及底栏职责互斥；同页无重复 Blend、Dry/Wet、Output 或 Peak 控件。
- [ ] ModalSynth Body/Shape 主物体区域放大，无材质/形态选择块；下方 Body 仍保留全部 Shape/Material 连续控件，位置手柄仍可操作。
- [ ] 常规标量采用开放圆弧；signed zero 准确，物理位置、精调及 morph 使用各自形态，非整页同质滑块；数值读数和最小命中区完整。

## 参数与手势

- [ ] 对照重构前后参数 ID、枚举、范围、默认值、文本、序列化；可见/启用合同和旧工程保持一致。
- [ ] 隐藏页控件不响应；正常/禁用状态；拖动一对 begin/end，gesture 外不写参数；选弦代理在 begin 时锁定。
- [ ] 宿主自动化更新 UI；不同页面的同一参数实时一致，Master 主区与本页 footer 不重复绑定同一控件；页面切换、缩放、失焦、编辑器销毁时不遗留手势。
- [ ] Shift 精细、数值输入、恢复默认等原有手势维持原合同；Win32 EDIT 支持 IME/剪贴板/非法值处理；不会因为无关自动化而打断输入。
- [ ] 弦选择/静音/电平/pickup、Pitch mode、Link/Loop；Modal excite/listen、Shape/Material 连续变化、Filter Type 与禁用规则、Freeze、legacy；Master Blend/DryWet/Output/Limiter/Bypass 与迁入的 MIDI Exciter 全部覆盖。
- [ ] 预设浏览、切换、Load/Save、Clear、Settings 与原行为一致；不更改 DSP 输出，现有音频不变性测试通过。

## MIDI Exciter 迁移专项

- [ ] 两种主题的 ModalSynth 页面及其子页不再显示 MIDI Exciter 组；Master Play 仅有一份可操作的原绑定，隐藏页不响应。
- [ ] 保留 `modal_exciter`、`modal_excPitch`、`modal_hammer`、`modal_hardness`、`modal_velBright` 的实际兼容性、启用条件及旧模式行为；核对最新源码。
- [ ] 明确区分 Pitched Pulse（激发源音高）与各引擎 Pitch Mode（共鸣器音高）。不以新的 UI 标签改变旧依赖。
- [ ] 四种组合（激发开/关 × MIDI 音高模式开/关）逐项对照重构前行为；旧 Pitched Pulse 的条件依赖单独测试。
- [ ] 现有激发仅作用 ModalSynth 时，Master 标注真实作用域；不声称已支持 Resochord 或全局激发。
- [ ] 未来全局激发功能单独立项，不混入本轮视觉回归；参见 `MIDI_EXCITATION_CONTRACT.md`。

## 工程与性能

- [ ] 默认非 Visage 构建、Visage 构建及最新 CTest 基线均通过。历史文档的 9/9、11/11 为当时记录，并非本轮固定数值目标。
- [ ] 复用仓库既有 `visage_shell_snapshots`、`visage_kit_interaction`、UI contract（以当前名称为准），新增页面和双主题覆盖。
- [ ] 核对音频线程无新增锁或分配；跨线程遥测只读且安全；无不安全引擎 getter；UI 静态图元按脏状态更新。
- [ ] 在目标机器记录改版前后 CPU、UI 帧时间/稳定性；对比同宿主、采样率、block size、preset、DPI 与窗口状态；不要凭静态稿声称性能改善。
- [ ] 验证宿主×DPI×UI 缩放、重复打开关闭、多实例、窗口恢复、GPU 失败回退及无障碍；遵循最新仓库 P6 计划。

## Codex 交付清单

提交实际源码变更、参数映射核对表、六张页面截图、组件样板截图、构建/测试日志、性能对比或无法测量的原因、与规范的差异说明、剩余问题。若发现设计和现有参数能力不一致，优先保留功能语义并说明调整。未经确认不将新功能混入视觉提交。
