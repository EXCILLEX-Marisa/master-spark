#include "GridMembrane.h"
#include <algorithm>
#include <cmath>

void GridMembrane::prepare(double sampleRate)
{
    currentSampleRate = sampleRate;
    // Build the circular mask and its Dirichlet boundary stencil.
    const float center = (kGridN - 1) * 0.5f;
    const float radius = center + 0.25f;
    gridActiveCount = 0;
    for (int j = 0; j < kGridN; ++j)
        for (int i = 0; i < kGridN; ++i)
        {
            const int cell = j * kGridN + i;
            const bool inside = (i - center) * (i - center) + (j - center) * (j - center)
                                <= radius * radius;
            gridMask[(size_t) cell] = inside ? 1 : 0;
            if (inside) gridActiveCells[(size_t) gridActiveCount++] = cell;
        }
    // Build adjacency only after EVERY mask entry is known. Reading the
    // right/down mask in the first pass made the Laplacian directional.
    for (int j = 0; j < kGridN; ++j)
        for (int i = 0; i < kGridN; ++i)
        {
            const int cell = j * kGridN + i;
            const bool inside = gridMask[(size_t) cell] != 0;
            int count = 0;
            const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (auto& d : dirs)
            {
                const int ni = i + d[0], nj = j + d[1];
                // 界外/掩膜外邻居 → 恒 0 哨兵槽（正确的 Dirichlet 边界）
                int neighbor = kGridZeroSlot;
                if (ni >= 0 && ni < kGridN && nj >= 0 && nj < kGridN
                    && gridMask[(size_t) (nj * kGridN + ni)])
                    neighbor = nj * kGridN + ni;
                gridNeighbors[(size_t) cell][(size_t) count++] = neighbor;
            }
            gridNeighborCount[(size_t) cell] = (uint8_t) (inside ? 4 : 0);
        }
}

void GridMembrane::reset() noexcept
{
    // Grid 子模式：清零位移场（哨兵槽恒 0）
    gridU.fill(0.0f);
    gridUp.fill(0.0f);
    gridCurrentIsU = true;
    gridTensionEnv = 0.0f;
}

// ============================================================================
// Grid 子模式：2D FDTD 圆形膜（0.6.1）
// 离散波动方程（Jacobi 双缓冲）：u_next = g·(2u + λ²_eff·(Σnb − 4u)) − g²·u_prev + force
// λ 采用方形网格近似映射，不是圆膜基频校准；λ = 2·N·f1/(sr·√2)，步内上限 0.69，
// 高音高拆 1..4 子步。激励力注入击点，双线性读点 L/R（R 镜像 X）。
// ============================================================================

void GridMembrane::process(juce::AudioBuffer<float>& buffer,
                           const juce::AudioBuffer<float>& dryBuffer,
                           int numChannels, int numSamples, const Settings& settings)
{
    const auto& [frequency, globalDecay, inharmonicity, excitationPosition,
                 listeningPosition, currentVelocity, outputGain, dryWet, frozen] = settings;
    const float sampleRateF = static_cast<float>(std::max(1.0, currentSampleRate));

    const float effectiveBaseFreq = std::clamp(frequency, 20.0f, 4000.0f);

    // λ_target = 2·N·f1/(sr·√2)；每步 λ ≤ 0.69（CFL 稳定域），高音高拆子步
    const float lambdaTarget = 2.0f * (float) kGridN * effectiveBaseFreq
                             / (sampleRateF * 1.41421356f);
    // Nonlinear stiffness includes its Jacobian in the CFL budget, not only
    // the instantaneous wave speed. For k<=0.5, dF/du <= 1+1.125*k times A.
    const float stiffnessBudget = std::sqrt(1.0f + 0.6f * inharmonicity);
    const int substeps = (int) std::ceil(std::clamp(lambdaTarget * stiffnessBudget / 0.69f, 1.0f, 4.0f));
    const float lam = std::min(lambdaTarget, 0.69f * (float) substeps / stiffnessBudget) / (float) substeps;
    const float lam2 = lam * lam;
    gridF1 = lam * (float) substeps * sampleRateF * 1.41421356f / (2.0f * (float) kGridN);

    // 阻尼：每步乘 g_step，使每样本衰减 = 10^(−3/(T60·sr))；Freeze = 无损
    float gStep = 1.0f;
    if (!frozen)
    {
        const float t60 = std::max(globalDecay, 0.01f);
        gStep = std::pow(10.0f, -3.0f / (t60 * sampleRateF * (float) substeps));
    }

    // 击点（X = Excitation Pos，Y = Membrane Hit Y）
    const int hitX = (int) std::round(std::clamp(excitationPosition, 0.0f, 1.0f) * (float) (kGridN - 1));
    const int hitY = (int) std::round(std::clamp(membraneHitY, 0.0f, 1.0f) * (float) (kGridN - 1));
    const int hitCell = std::clamp(hitY, 0, kGridN - 1) * kGridN + std::clamp(hitX, 0, kGridN - 1);

    const float readX = std::clamp(listeningPosition, 0.0f, 1.0f) * (float) (kGridN - 1);
    const float readY = 0.5f * (float) (kGridN - 1);
    const float readRX = (float) (kGridN - 1) - readX;

    const float velocityScale = 0.2f + 0.8f * currentVelocity;

    float* chL = buffer.getWritePointer(0);
    float* chR = numChannels > 1 ? buffer.getWritePointer(1) : buffer.getWritePointer(0);
    const float* dryL = dryBuffer.getNumChannels() > 0 ? dryBuffer.getReadPointer(0) : chL;
    const float* dryR = dryBuffer.getNumChannels() > 1 ? dryBuffer.getReadPointer(1)
                                                       : dryBuffer.getReadPointer(0);

    const int readRow = (int) readY;
    const float readFy = readY - (float) readRow;
    const int rowA = readRow * kGridN;
    const int rowB = std::min(readRow + 1, kGridN - 1) * kGridN;

    auto* gridCurrent = gridDisplacement().data();
    auto* gridPrior = gridPrevious().data();
    for (int sample = 0; sample < numSamples; ++sample)
    {
        const float drive = chL[sample] * velocityScale;

        for (int step = 0; step < substeps; ++step)
        {
            // 非线性张力（Inharmonicity 旋钮，0 = 线性理想膜）：
            // 大振幅处膜面绷紧 → 局部波速上升 → 音高爬升（tam-tam 效应）。
            // λ²_eff 随Stored energy 平滑增长，钳在 CFL 稳定域内。
            float lam2Eff = lam2;
            if (inharmonicity > 0.001f)
            {
                // q = u^T A u / N is strain energy, not displacement energy.
                // F = a(q) A u is the gradient of a bounded-slope potential:
                // V = N*a0/2*((1+k)q-k*q0*log(1+q/q0)). Unlike delayed
                // energy-controlled stiffness, it is not an external actuator;
                // numerical conservation/stability still needs measurement.
                double strain = 0.0;
                for (int active = 0; active < gridActiveCount; ++active)
                {
                    const int cell = gridActiveCells[(size_t) active];
                    const double value = gridCurrent[(size_t) cell];
                    double lap = 4.0 * value;
                    for (int neighbor : gridNeighbors[(size_t) cell]) lap -= gridCurrent[(size_t) neighbor];
                    strain += value * lap;
                }
                const float q = static_cast<float>(std::max(0.0, strain) / static_cast<double>(kGridCells));
                gridTensionEnv = q;
                lam2Eff = lam2 * (1.0f + 0.5f * inharmonicity * q / (q + 0.0001f));
            }

            // Outside-mask cells start at zero in both banks and are never
            // excited or written. Preserve their boundary value without
            // scanning/writing them on every substep.
            for (int active = 0; active < gridActiveCount; ++active)
            {
                const int cell = gridActiveCells[(size_t) active];
                const float u = gridCurrent[(size_t) cell];
                const float lap = gridCurrent[(size_t) gridNeighbors[(size_t) cell][0]]
                                + gridCurrent[(size_t) gridNeighbors[(size_t) cell][1]]
                                + gridCurrent[(size_t) gridNeighbors[(size_t) cell][2]]
                                + gridCurrent[(size_t) gridNeighbors[(size_t) cell][3]]
                                - 4.0f * u;
                // Poles have radius gStep (amplitude decay), not sqrt(gStep).
                // Multiplying the entire old recurrence by gStep doubled T60.
                float un = (2.0f * u + lam2Eff * lap) * gStep
                    - gStep * gStep * gridPrior[(size_t) cell];
                // A force enters u_next, not u_current: the latter also
                // drives neighbouring cells before the stencil is evaluated.
                if (cell == hitCell) un += drive * lam2;
                gridPrior[(size_t) cell] = un;
            }
            // Same recurrence and float operation order; swap two roles
            // instead of copying 401 floats in each direction per substep.
            std::swap(gridCurrent, gridPrior);
            gridCurrentIsU = !gridCurrentIsU;
            gridCurrent[kGridZeroSlot] = gridPrior[kGridZeroSlot] = 0.0f;

        }

        // 双线性读点（L 在听点，R 镜像 X——鼓面另一侧拾音）
        const float gx = std::clamp(readX, 0.0f, (float) (kGridN - 1));
        const int x0 = (int) gx;
        const float fx = gx - (float) x0;
        const int x1 = std::min(x0 + 1, kGridN - 1);
        const float sampleL = (gridCurrent[(size_t) (rowA + x0)] * (1.0f - readFy)
                             + gridCurrent[(size_t) (rowB + x0)] * readFy) * (1.0f - fx)
                            + (gridCurrent[(size_t) (rowA + x1)] * (1.0f - readFy)
                             + gridCurrent[(size_t) (rowB + x1)] * readFy) * fx;
        const int rx0 = (int) readRX;
        const float rfx = readRX - (float) rx0;
        const int rx1 = std::min(rx0 + 1, kGridN - 1);
        const float sampleR = (gridCurrent[(size_t) (rowA + rx0)] * (1.0f - readFy)
                             + gridCurrent[(size_t) (rowB + rx0)] * readFy) * (1.0f - rfx)
                            + (gridCurrent[(size_t) (rowA + rx1)] * (1.0f - readFy)
                             + gridCurrent[(size_t) (rowB + rx1)] * readFy) * rfx;

        const float wetL = sampleL * outputGain;
        const float wetR = sampleR * outputGain;
        chL[sample] = dryL[sample] * (1.0f - dryWet) + wetL * dryWet;
        if (numChannels > 1)
            chR[sample] = dryR[sample] * (1.0f - dryWet) + wetR * dryWet;
    }
}

void GridMembrane::setHitY(float y)
{
    membraneHitY = std::isfinite(y) ? std::clamp(y, 0.0f, 1.0f) : 0.5f;
}
