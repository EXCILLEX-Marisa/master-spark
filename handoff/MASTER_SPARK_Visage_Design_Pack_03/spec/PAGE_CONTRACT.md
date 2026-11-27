# 02 / 页面设计与功能保留合同

## 统一 Shell

逻辑尺寸 1080×720，缩放交给现有 KitContext。建议区域：header 0–54，正文 54–676，footer 676–720；具体分配允许根据实际文字与命中区域调整。统一导航顺序 Master Play / Resochord / ModalSynth（沿用上一轮参考图），默认进入何页由现有持久化逻辑与负责人决定；Master Play 是视图名称，不代表新增播放传输控制。保留预设上一/下一、预设浏览器、Load、Save、Clear、Settings、UI 缩放。Clear 保持现有清尾音及 MIDI 状态语义，不能擅自实现参数重置。

Resochord/ModalSynth footer 保留紧凑的 Blend、Dry/Wet、Output 与 L/R 峰值摘要。Master footer 只保留 Dry/Wet、Output 与 MIDI、采样率、CPU 等必要状态，不再复刻主区 Blend 或 Peak。参数帮助沿用原行为，Master 不常驻无意义小字。小空间不足时允许将帮助改为可展开区域，不能遮挡控件；完整电平、GR、Limiter 和 Bypass 放 Master Play。所有页面共享真实状态。

## Resochord：线性构成

视觉重点是六弦驻波/能量场和五度圈；上部约 250–270 px，主图约占宽度 68–72%，和弦图占 28–32%。中段约 130 px：Pitch + String Inspector。下部约 210–230 px：Model、Excite、Tone、Space。参考 `reference/*/resochord.svg`；将多数连续标量滑轨升级为 `control-grammar` 开放圆弧控件，适当增加曲线空间、降低标题字重。保留两八度音高带或同等可读的现有音阶/弦音显示。

| V3 分组 | 必须保留的控件或信息 | 新视觉表达 |
|---|---|---|
| Strings | 六根弦：on/off、选中弦、音名、Hz、detune、level、能量，pickup 把手 | 行波示意、端点、选中状态、可拖电平、真实数据 |
| Pitch | Free / Scale / Chord / MIDI / MIDI All、Root、Scale/Chord、Detune sensitivity、Link、Loop | 分段模式与选择器；真实启用规则 |
| String inspector | 1–6 弦选择、Frequency、Fine、Feedback、Damping、Detune、T60（若可计算） | 大数字、开放弧/双极弧、链接提示 |
| Model | String Model：Harmonic / Negative / Dispersion 的连续形变 | 三站点轨道 + 三组谱线；按归一化真实映射定位 |
| Excite | Strike、Air、Bow、Pressure | 瞬态、气噪及弓弦包络示意；不新增发生器 |
| Tone | Softness、Buzz、Even、Shimmer | 组合音色示意曲线；按实际算法或明确标注 schematic |
| Space | Pickup、Tilt、Spread | 位置轨道、双极值、六弦声像分布 |

### 五度圈与弦图语义

采用五度顺序：C–G–D–A–E–B–F♯–D♭–A♭–E♭–B♭–F（等音名称可根据实际调性显示）。对 pitch class `p`（C=0），角度索引 `k=(7*p)%12`，从 12 点开始顺时针 `30*k` 度。根音、音阶内音、当前激活弦、静音弦、选中弦应有可区分的形状；按五度圈顺序构造激活音类多边形，不把静音弦算入激活和弦，不将音类重复当作额外节点。若显示弦级别能量，单独图例；同音多弦不强行取平均作为音高概率。自由音高/微分音模式下不要伪造十二平均律精确匹配；显示量化投影或无适用和弦提示。五度圈以可视化与已有选弦行为为主；不擅自新增和弦编辑、转位或自动作曲行为。

弦图端点固定、pickup 标记跟随实际位置。若现有遥测仅是 per-string peak，则用振幅包络驱动示意驻波，不能称为真实瞬时空间振型。能量、弦电平（参数）、声像是不同语义。禁用与静音根据实际 model 区别呈现。

## ModalSynth：物体构成

上部主图是按对数频率分布的模态谱与放大的 body 几何物件（约 189×189 logical px，原 150×150）；删除 Body/Shape 下方材质或模式选择块，不在此处建立 Shape/Material 的第二份控制。中段 Pitch、Body；下段 Resonance、Position、Input（MIDI Exciter 整组迁往 Master Play），使用不等宽布局给图示足够面积。不存在调制矩阵。参考 `reference/*/modalsynth.svg`，新增图示仅可表达已有参数的作用。

| V3 分组 | 必须保留的控件或信息 | 新视觉表达 |
|---|---|---|
| Modes | 模态频率、奇偶分类、幅值、T60/激励标记（如可靠可得） | 细谱茎、频率轴、明确的单位与图例 |
| Body view | Shape、Material、Excite、Listen 位置 | 放大物体示意、位置标记及只读形态；Shape/Material 只在下方 Body 控制；只绑定真实维度 |
| Pitch | Free / Scale / Scale All / MIDI / MIDI All、Root、Scale、Frequency | 与 Resochord 共享选择器语言，不混淆模式 |
| Body | Freeze、Shape、Material、Decay、Bright、Struct | 形变节点带、数值及开放圆弧；保留连续属性 |
| Resonance | Spread、Inharm、Tension | 频率比与偏离谐波栅格的可视化 |
| Position | Excite、Listen、Odd/Even、Modes、Dec Env | 两组位置权重谱茎、位置手柄、开放弧与整数模式数 |
| Input | Drive、Type、Cutoff、Shelf | 滤波器响应小图；真实启用/禁用状态 |
| Legacy | 旧 `modal_subMode` 相关参数（如 Strings/Grid、Pipe、Strike Y） | 仅在当前模型规定的可见条件下显示；兼容旧工程 |

### 图示数学语义

频谱频率轴 `x∝log(f)`；具体范围、比例表、插值、Nyquist 过滤、亮度和衰减模型以最新源码为准。交接文档 P5 给出的基础位置权重为 `sin²(π·excite·n) × sin²(π·listen·n)`，具体幅度映射与材质权重、T60 依 `research/modal_params.md` 和 DSP 校验；奇偶声道映射按实际实现，不能仅由颜色猜测。频谱表示模型权重或实际遥测时须明确区分。Chladni/振型图若由独立几何公式近似，应标注 `Body schematic`，不把它说成当前引擎实际求解的二维驻波；激励点与拾音点只映射真正存在的参数维度。Filter 图按真实类型/响应；无可用响应计算时用明确示意。锤击力图迁至 Master Play，见下节。

## Master Play：空间构成

将现有 Master 列放大成独立全局视图，主图保留大面积留白。两种引擎以线性弦阵与模态物件为符号，中间以双色圆环表达 Blend。不要将双环交叠解释为实际交叉反馈或耦合，除非将来有对应 DSP。图形交互只针对已有 Blend（以参数归一化值驱动；R/M 标注为比例，不推断响度）。

- 两个引擎的名称及实时状态摘要；可跳转到对应编辑页。
- Blend 唯一主控位于中央 02；Dry/Wet、Output 唯一主控位于 Master footer；其他引擎页面的快捷控件与其使用同一 binding。
- 05 Signal / Limiter：输出示波器、L/R peak、dBFS 刻度、gain reduction、Limiter、Bypass；保留真实 telemetry 与状态。
- MIDI Exciter：原 ModalSynth 的 Exciter、Exciter Pitch（界面改称 Pitched Pulse）、Hammer、Hardness、Vel→Bright 迁入独立区域，保留既有绑定及条件；当前明确标识 `ModalSynth` 作用域。锤击力图 `F=K·x^1.3` 为 V3 示意，实际指数及时间域曲线须核对源码。
- MIDI 音高控制（各引擎的 Pitch Mode 等）留在原引擎页面，与 MIDI 激发分开。未来全局 MIDI 激发物理建模引擎的 DSP 语义见 `MIDI_EXCITATION_CONTRACT.md`；本轮不增加尚无实现的路由、开关或参数。
- 03 Engine paths：独立只读双引擎并行湿声路径图，居中输入、对称分叉/合并。它不重复 Blend、Dry/Wet、Output、Limiter、Bypass；无伪路由开关，不暗示耦合或额外激发路由。实际图示应核对当前处理器结构；有差异按源码更正。未来扩展架构可采用页面区域的模块化拆分，不在本轮实现额外处理功能。

参考 `reference/*/masterplay.svg`。上下两行共用 x=0/360/720/1080 的对称网格，内容留边 20；上排 y=54–399，下排 y=399–676。上排左右只读引擎图形，中间 02 Blend；下排 03/04/05 对齐。图中样例数据不能被写入实际状态。

## 实施核对表

上述表格是 V3 可见功能的分组清单，非完整 APVTS 参数 ID 清单。Codex 应从当前 `EditorModel` 导出每种页面/模式的可见控件 ID、绑定、文本、范围、默认值、启用条件；逐项标注新位置及测试，尤其检查 legacy 条件和 V3 未显式展示的隐藏参数。未映射参数须说明原因并修正，不以静态示意参数替代源码。
