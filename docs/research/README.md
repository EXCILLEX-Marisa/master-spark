# MASTER SPARK 物理与数学研究路线

以可演奏的共鸣体为目标。Resochord 提供调性共鸣，ModalSynth 探索状态耦合、非线性和传播，产品继续用现有并联 Blend。产品端点 CPU 优化与 MATLAB、SciPy、C++ 离线研究并行推进，所有代码沿 main 管理。

## 验证约定

- 每个节点写明状态、单位、输入、边界与可证伪预测。解析推导、数值一致、真实物理数据、听测和产品准入分别记录。
- 冻结实验清单、种子、工具版本、源码和二进制哈希。MATLAB 作参考，SciPy 从方程独立实现，C++ 复核离散递推。VST3 宿主测真实插件的时钟、音频与 CPU。
- 自有唯象模型保留线性极限、适用域、参数辨识与冻结后留出输入。成熟模型写论文式手稿，包含相关工作、推导、对照、结果、消融和限制。失败实验可复跑。
- 原始 WAV、状态轨迹和每轮回调耗时归档于本地 artifacts。研究源码、节点计划和摘要随 main 保存。产品接入须通过既有 CPU 门槛、模型验收、宿主回归和听测，保留旧参数身份与预设回放。

## 节点计划

1. [统一实验入口和基线](01-experiment-baseline.md)
2. [Resochord 端点 CPU](02-resochord-endpoint-cpu.md)
3. [双模态无源耦合](03-passive-coupled-modes.md)
4. [ModalSynth 物理标定](04-modal-calibration.md)
5. [自有唯象模型 · 储能相关耦合](05-energy-dependent-coupling.md)
6. [Duffing 与振幅相关损耗](06-duffing-and-loss.md)
7. [FPUT 非线性链](07-fput-chain.md)
8. [Grid 与连续介质](08-grid-continuum.md)
9. [Kerr QNM 材料](09-kerr-qnm.md)
10. [SSH 拓扑共振](10-ssh-topological-resonance.md)
11. [同步、混沌与随机激发](11-synchrony-chaos-noise.md)
12. [避免交叉与开放系统](12-avoided-crossing-open-systems.md)

首批执行 1–3。第 3 节点的能量轨迹与盲听对照具备后，推进 4–6。QNM 材料可在独立实验中复用现有 Modal bank。其余节点按各自的数值依赖推进。

## 当前证据

- 共用清单已贯通 MATLAB、SciPy、C++ 与真实 VST3 宿主的脉冲校准。 [复跑入口](../../tools/resonator_lab/dynamics/README.md)
- 双模态通过离线数值门槛，匿名对照已生成，主观听测待签核。 [第一篇技术手稿](passive-coupled-modes-manuscript.md)
- ModalSynth 已完成单模态极点与四模态激励、拾音标定。 [四模态标定](04-modal-calibration.md#四模态激励与拾音)
- 储能相关耦合律已通过第一轮合成留出验证。 [唯象模型记录](results/energy-dependent-coupling.md)
- Resochord 两项 Buzz 热路径优化已通过逐位回归与分项 ABBA。三个端点仍高于 0.50 倍。 [端点报告](results/resochord-endpoint-report.md)

## 原始参考

- [Bilbao、Ducceschi、Zama 的能量守恒积分法](https://arxiv.org/abs/2206.12391)
- [Bilbao、Torin、Chatziioannou 的碰撞建模](https://arxiv.org/abs/1405.2589)
- [FPUT 计算实验原始报告](https://digital.library.unt.edu/ark:/67531/metadc1018377/)
- [Berti 的 Kerr QNM 数据及适用域](https://pages.jh.edu/eberti2/ringdown/)
- [声学 SSH 链理论与实验](https://arxiv.org/abs/2103.03859)
- [Lorenz 的确定性非周期流](https://journals.ametsoc.org/doi/abs/10.1175/1520-0469%281963%29020%3C0130%3ADNF%3E2.0.CO%3B2)
- [Zener 的非绝热穿越论文](https://doi.org/10.1098/rspa.1932.0165)
