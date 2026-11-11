# 离线双模态实验

共用清单为 [coupled_modes.json](coupled_modes.json)。MATLAB ode113 和 SciPy DOP853 分别积分连续方程。MATLAB expm 另作离散步参考，C++ 用 2×2 闭式指数推进。模型入口编入独立的 ResonatorDynamicsLab 可执行程序。

在仓库根目录运行以下命令。Windows 使用当前 CMake 构建目录，Python 需要 NumPy、SciPy 和 Matplotlib。

    cmake --build build/master-spark --config Release --target ResonatorDynamicsLab SingleEffectHostTest
    py -3 tools/resonator_lab/dynamics/run.py artifacts/coupled-modes-run --cpp build/master-spark/Release/ResonatorDynamicsLab.exe --host build/master-spark/Release/SingleEffectHostTest.exe

输出目录须为新目录。可用 --matlab 指定 MATLAB 可执行文件，用 --reference 指定已封存的 0.6.24 VST3。脚本校验参考二进制 SHA-256。宿主渲染用 Mix=0 的脉冲独立核对时间与增益。模型的 CPU 数字来自离线 C++ 批次计时，产品端点 CPU 另由宿主测量。

## 输出

- experiment.json 与 summary.json 记录条件、工具、哈希及各验收结果。
- matlab、scipy、cpp 中的小端 float64 轨迹按 A 实部、A 虚部、B 实部、B 虚部排列，从 t=0 包含到清单时长末点。
- cpp 中保留六轮状态推进计时。energy.png 显示内部归一化能量。
- listening 含原始和等 RMS 的 PCM。blind 含固定随机顺序的匿名试听，先完成笔记再打开 blind-key.json。
- vst3 保留真实宿主的脉冲、输出、清单和回调记录。


## 储能耦合的合成留出实验

    py -3 tools/resonator_lab/dynamics/energy_coupling.py artifacts/energy-coupling-run

脚本以 MATLAB 独立轨迹为合成数据，对三档力度的内部状态加入固定种子的观测噪声。拟合冻结后比较四档新力度，以及固定耦合模型。另保留失谐、不等阻尼和第二次击弦的求解器对照。内部状态可观测是本实验的假设。
