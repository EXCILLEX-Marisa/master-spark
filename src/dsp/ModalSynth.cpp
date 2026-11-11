#include "ModalSynth.h"
#include "lut_stiffness.inc"
#include <cmath>
#include <algorithm>

// ============================================================================
// 形状预设数据（频率比分布）
// ============================================================================
// Shape 控制物体的几何特性 - 板、梁、膜、钟、玻璃、管，决定模态频率比。
const std::array<ModalSynth::ShapePreset, ModalSynth::NUM_SHAPES>
    ModalSynth::shapePresets = {{
    {"Plate",
        {
        1.0000f, 2.5000f, 2.5100f, 4.0000f, 5.0000f, 5.0200f, 6.5000f, 6.5260f,
        8.5000f, 8.5340f, 9.0000f, 10.0000f, 10.0400f, 12.5000f, 12.5500f, 13.0000f,
        13.0520f, 14.5000f, 14.5580f, 16.0000f, 17.0000f, 17.0680f, 18.5000f, 18.5740f,
        20.0000f, 20.0800f, 20.5000f, 20.5820f, 22.5000f, 22.5900f, 25.0000f, 25.1000f
    }},
    {"Beam",
        {
        1.0000f, 2.7565f, 5.4039f, 8.9330f, 13.3443f, 18.6379f, 24.8138f, 31.8719f,
        39.8123f, 48.6350f, 58.3399f, 68.9271f, 80.3966f, 92.7483f, 105.9841f, 120.1006f,
        135.0994f, 150.9805f, 167.7439f, 185.3895f, 203.9174f, 223.3277f, 243.6201f, 264.7949f,
        286.8520f, 309.7913f, 333.6129f, 358.3168f, 383.9030f, 410.3715f, 437.7222f, 465.9552f
    }},
    {"Membrane",
        {
        1.0000f, 1.5933f, 2.1356f, 2.2954f, 2.6529f, 2.9173f, 3.1564f, 3.5001f,
        3.5985f, 3.6475f, 4.0589f, 4.1317f, 4.2304f, 4.6010f, 4.6101f, 4.8319f,
        4.8319f, 4.9033f, 5.1308f, 5.4122f, 5.5405f, 5.6509f, 5.9766f, 6.1527f,
        6.1632f, 6.2088f, 6.5287f, 6.7463f, 6.8491f, 7.0708f, 7.3253f, 7.4683f
    }},
    {"Bell",
        {
        1.0000f, 2.0000f, 2.4200f, 3.0000f, 4.1600f, 5.4300f, 6.5800f, 7.7000f,
        9.0000f, 10.3000f, 11.8000f, 13.2000f, 14.8000f, 16.5000f, 18.2000f, 20.0000f,
        21.8000f, 23.6000f, 25.4000f, 27.2000f, 29.0000f, 30.8000f, 32.6000f, 34.4000f,
        36.2000f, 38.0000f, 39.8000f, 41.6000f, 43.4000f, 45.2000f, 47.0000f, 48.8000f
    }},
    {"Glass",
        {
        1.0000f, 2.3200f, 3.5800f, 4.2500f, 5.4300f, 6.7800f, 7.9100f, 9.1500f,
        10.4200f, 11.7300f, 13.0800f, 14.4700f, 15.9000f, 17.3600f, 18.8500f, 20.3800f,
        21.9100f, 23.4400f, 24.9700f, 26.5000f, 28.0300f, 29.5600f, 31.0900f, 32.6200f,
        34.1500f, 35.6800f, 37.2100f, 38.7400f, 40.2700f, 41.8000f, 43.3300f, 44.8600f
    }},
    {"Pipe",
        {
        1.0000f, 2.0000f, 3.0000f, 4.0000f, 5.0000f, 6.0000f, 7.0000f, 8.0000f,
        9.0000f, 10.0000f, 11.0000f, 12.0000f, 13.0000f, 14.0000f, 15.0000f, 16.0000f,
        17.0000f, 18.0000f, 19.0000f, 20.0000f, 21.0000f, 22.0000f, 23.0000f, 24.0000f,
        25.0000f, 26.0000f, 27.0000f, 28.0000f, 29.0000f, 30.0000f, 31.0000f, 32.0000f
    }},
    {"Tube",
        {
        1.0000f, 3.0000f, 5.0000f, 7.0000f, 9.0000f, 11.0000f, 13.0000f, 15.0000f,
        17.0000f, 19.0000f, 21.0000f, 23.0000f, 25.0000f, 27.0000f, 29.0000f, 31.0000f,
        33.0000f, 35.0000f, 37.0000f, 39.0000f, 41.0000f, 43.0000f, 45.0000f, 47.0000f,
        49.0000f, 51.0000f, 53.0000f, 55.0000f, 57.0000f, 59.0000f, 61.0000f, 63.0000f
    }},
    {"Cantilever",
        {
        1.0000f, 6.2669f, 17.5475f, 34.3861f, 56.8426f, 84.9130f, 118.6107f, 157.9137f,
        202.8313f, 253.3637f, 309.5108f, 371.2726f, 438.6491f, 511.6403f, 590.2462f, 674.4668f,
        764.3022f, 859.7522f, 960.8170f, 1067.4964f, 1179.7906f, 1297.6995f, 1421.2230f, 1550.3613f,
        1685.1143f, 1825.4820f, 1971.4644f, 2123.0616f, 2280.2734f, 2443.0999f, 2611.5412f, 2785.5971f
    }},
}};

const std::array<ModalSynth::MaterialPreset, ModalSynth::NUM_MATERIALS>
    ModalSynth::materialPresets = {{
    {"Metal",
     {{
        1.0000f, 0.9500f, 0.8500f, 0.7500f, 0.6500f, 0.5500f, 0.4500f, 0.3500f,
        0.2800f, 0.2200f, 0.1800f, 0.1400f, 0.1100f, 0.0900f, 0.0700f, 0.0500f,
        0.0465f, 0.0432f, 0.0402f, 0.0374f, 0.0348f, 0.0323f, 0.0301f, 0.0280f,
        0.0260f, 0.0242f, 0.0225f, 0.0209f, 0.0195f, 0.0181f, 0.0168f, 0.0157f
     }},
     {{
        1.0000f, 0.8500f, 0.7000f, 0.6000f, 0.5000f, 0.4000f, 0.3000f, 0.2000f,
        0.1500f, 0.1100f, 0.0800f, 0.0600f, 0.0400f, 0.0300f, 0.0200f, 0.0100f,
        0.0093f, 0.0086f, 0.0080f, 0.0075f, 0.0070f, 0.0065f, 0.0060f, 0.0056f,
        0.0052f, 0.0048f, 0.0045f, 0.0042f, 0.0039f, 0.0036f, 0.0034f, 0.0031f
     }}},
    {"Wood",
     {{
        1.0000f, 0.6000f, 0.3500f, 0.2000f, 0.1200f, 0.0800f, 0.0500f, 0.0300f,
        0.0200f, 0.0150f, 0.0100f, 0.0080f, 0.0060f, 0.0040f, 0.0030f, 0.0020f,
        0.0018f, 0.0015f, 0.0014f, 0.0012f, 0.0011f, 0.0009f, 0.0008f, 0.0007f,
        0.0006f, 0.0006f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f
     }},
     {{
        1.0000f, 0.7000f, 0.4500f, 0.3000f, 0.1800f, 0.1000f, 0.0600f, 0.0300f,
        0.0200f, 0.0100f, 0.0070f, 0.0050f, 0.0030f, 0.0020f, 0.0010f, 0.0010f,
        0.0009f, 0.0008f, 0.0007f, 0.0006f, 0.0005f, 0.0005f, 0.0005f, 0.0005f,
        0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f
     }}},
    {"Glass",
     {{
        1.0000f, 0.9800f, 0.9500f, 0.9200f, 0.8800f, 0.8200f, 0.7500f, 0.6800f,
        0.6000f, 0.5200f, 0.4500f, 0.3800f, 0.3200f, 0.2700f, 0.2200f, 0.1800f,
        0.1710f, 0.1624f, 0.1543f, 0.1466f, 0.1393f, 0.1323f, 0.1257f, 0.1194f,
        0.1134f, 0.1078f, 0.1024f, 0.0973f, 0.0924f, 0.0878f, 0.0834f, 0.0792f
     }},
     {{
        1.0000f, 0.8000f, 0.6500f, 0.5500f, 0.4500f, 0.3500f, 0.2500f, 0.1800f,
        0.1300f, 0.1000f, 0.0700f, 0.0500f, 0.0400f, 0.0300f, 0.0200f, 0.0100f,
        0.0095f, 0.0090f, 0.0086f, 0.0081f, 0.0077f, 0.0074f, 0.0070f, 0.0066f,
        0.0063f, 0.0060f, 0.0057f, 0.0054f, 0.0051f, 0.0049f, 0.0046f, 0.0044f
     }}},
    {"Damped",
     {{
        1.0000f, 0.5000f, 0.2500f, 0.1300f, 0.0600f, 0.0300f, 0.0150f, 0.0080f,
        0.0040f, 0.0020f, 0.0010f, 0.0010f, 0.0010f, 0.0010f, 0.0010f, 0.0010f,
        0.0008f, 0.0007f, 0.0006f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f,
        0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f
     }},
     {{
        1.0000f, 0.6000f, 0.3500f, 0.2000f, 0.1000f, 0.0500f, 0.0300f, 0.0200f,
        0.0100f, 0.0050f, 0.0030f, 0.0020f, 0.0010f, 0.0010f, 0.0010f, 0.0010f,
        0.0008f, 0.0007f, 0.0006f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f,
        0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f, 0.0005f
     }}},
    {"Sustained",
     {{
        1.0000f, 0.9900f, 0.9800f, 0.9700f, 0.9600f, 0.9500f, 0.9400f, 0.9300f,
        0.9200f, 0.9100f, 0.9000f, 0.8900f, 0.8800f, 0.8700f, 0.8600f, 0.8500f,
        0.8075f, 0.7671f, 0.7288f, 0.6923f, 0.6577f, 0.6248f, 0.5936f, 0.5639f,
        0.5357f, 0.5089f, 0.4835f, 0.4593f, 0.4363f, 0.4145f, 0.3938f, 0.3741f
     }},
     {{
        1.0000f, 0.9500f, 0.9000f, 0.8500f, 0.8000f, 0.7500f, 0.7000f, 0.6500f,
        0.6000f, 0.5500f, 0.5000f, 0.4500f, 0.4000f, 0.3500f, 0.3000f, 0.2500f,
        0.2375f, 0.2256f, 0.2143f, 0.2036f, 0.1934f, 0.1838f, 0.1746f, 0.1659f,
        0.1576f, 0.1497f, 0.1422f, 0.1351f, 0.1283f, 0.1219f, 0.1158f, 0.1100f
     }}},
}};

// ============================================================================
// 构造
// ============================================================================

ModalSynth::ModalSynth()
{
    coeffsDirty = true;
}

// ============================================================================
// 初始化与重置
// ============================================================================

void ModalSynth::prepare(double sampleRate, int maxBlockSize)
{
    currentSampleRate = sampleRate;
    currentBlockSize = maxBlockSize;
    coeffsDirty = true;

    // 预分配到最大容量，避免实时音频中的 malloc
    modes.resize(MAX_MODES);
    detuneOffsets.resize(MAX_MODES);

    // 为所有可能的模态生成固定的随机偏移值（-1.0 ~ +1.0）
    // 固定种子 + 顺序生成：从 16 切到 32 时，前 16 个的偏移不会突变
    juce::Random random(42);
    for (int i = 0; i < MAX_MODES; ++i)
        detuneOffsets[i] = random.nextFloat() * 2.0f - 1.0f;

    // 自适应瞬态包络衰减速率：目标约 150ms 衰减到 10%
    float blocksPerSecond = static_cast<float>(sampleRate) / static_cast<float>(maxBlockSize);
    float decayTimeSeconds = 0.15f;
    float totalBlocks = blocksPerSecond * decayTimeSeconds;
    transientDecayRate = std::pow(0.1f, 1.0f / std::max(totalBlocks, 1.0f));

    // Spec D Issue 5: 内置激励器脉冲衰减率（约 2ms 持续时间）
    // Spec F Issue 3: 脉冲延长到 10ms（原来 2ms 能量不足）
    float exciterSamples = static_cast<float>(sampleRate) * 0.010f;
    exciterDecayRate = std::pow(0.001f, 1.0f / std::max(exciterSamples, 1.0f));

    // Listen position 平滑系数：~50ms 过渡（消除 click 但不过慢）
    listenSmoothCoeff = 1.0f - std::exp(-1.0f / (0.05f * static_cast<float>(sampleRate)));
    tensionAttack_ = 1.0f - std::exp(-1.0f / (0.030f * static_cast<float>(sampleRate)));
    tensionRelease_ = 1.0f - std::exp(-1.0f / (0.300f * static_cast<float>(sampleRate)));
    transientSampleDecay_ = std::pow(0.1f, 1.0f / (0.15f * static_cast<float>(sampleRate)));
    transientPeakDecay_ = std::exp(-1.0f / (0.020f * static_cast<float>(sampleRate)));

    // 初始化 String 子模式延迟线
    for (int s = 0; s < MAX_STRINGS; ++s)
        strings[s].init(STRING_DELAY_SIZE);

    // Grid 子模式：构建圆形掩膜 + 邻居表（Dirichlet 边界，界外贡献为 0）
    {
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

    // 初始化 Excitation Filter 缓冲区
    for (int ch = 0; ch < NUM_CHANNELS; ++ch)
    {
        excCombBuffer[ch].assign(EXC_COMB_SIZE, 0.0f);
        excCombWritePos[ch] = 0;
        excSVF[ch] = {0.0f, 0.0f};
        excFormantSVF1[ch] = {0.0f, 0.0f};
        excFormantSVF2[ch] = {0.0f, 0.0f};
    }

    // Round 7 Issue 4: dry buffer 用于在 exc filter 之前保存原始输入
    // R9.1 Issue 4: 按 max(maxBlockSize, 8192) 上限预分配,避免宿主临时传入更大块
    const int maxExpectedBlock = juce::jmax(maxBlockSize, 8192);
    dryBuffer.setSize(NUM_CHANNELS, maxExpectedBlock, false, false, true);
    dryBuffer.clear();

    reset();
}

void ModalSynth::resetMidiState() noexcept
{
    midiFreqActive = false;
    midiRoot_ = 0;
    midiBaseFreq = 0.0f;
    currentVelocity = 1.0f;
    exciterPhase = 0.0f;
    exciterAmplitude = 0.0f;
    exciterSinePhase = 0.0f;
    hammerContact = false;
    hammerX = 0.0f;
    hammerV = 0.0f;
    coeffsDirty = true;
}

void ModalSynth::reset()
{
    inharmonicRng[0].setSeed(123);
    inharmonicRng[1].setSeed(456);
    // 清零所有模态的滤波器状态
    for (auto& mode : modes)
    {
        for (int ch = 0; ch < NUM_CHANNELS; ++ch)
        {
            mode.s1[ch] = 0.0f;
            mode.s2[ch] = 0.0f;
        }
    }

    // Grid 子模式：清零位移场（哨兵槽恒 0）
    gridU.fill(0.0f);
    gridUp.fill(0.0f);
    gridCurrentIsU = true;
    gridTensionEnv = 0.0f;

    // 0.6.5 Modal Tension 包络清零，块级乘子回 1（系数在下次 processModal 重算）
    tensionEnv = 0.0f;
    modalTensionShift = 1.0f;
    coeffsDirty = true;

    // 重置瞬态检测状态
    previousPeak = 0.0f;
    transientEnvelope = 0.0f;
    tensionControlPhase_ = 0;

    // 重置 String 子模式状态
    for (int s = 0; s < MAX_STRINGS; ++s)
        strings[s].reset();

    // 重置 Excitation Filter 状态
    for (int ch = 0; ch < NUM_CHANNELS; ++ch)
    {
        if (!excCombBuffer[ch].empty())
            std::fill(excCombBuffer[ch].begin(), excCombBuffer[ch].end(), 0.0f);
        excCombWritePos[ch] = 0;
        excSVF[ch] = {0.0f, 0.0f};
        excFormantSVF1[ch] = {0.0f, 0.0f};
        excFormantSVF2[ch] = {0.0f, 0.0f};
    }
}

// ============================================================================
// 音频处理核心
// ============================================================================

void ModalSynth::process(juce::AudioBuffer<float>& buffer,
                         juce::MidiBuffer& midiMessages,
                         const juce::AudioBuffer<float>* /*sidechainBuffer*/)
{
    const int numChannels = std::min(buffer.getNumChannels(), NUM_CHANNELS);
    const int numSamples = buffer.getNumSamples();

    // MIDI 模式：恢复上一次 MIDI 设置的频率
    // （覆盖 syncModalSynthParams 从 GUI 旋钮设置的值）
    if ((scaleMode == 3 || scaleMode == 4) && midiFreqActive)
    {
        baseFrequency = midiBaseFreq;
        quantizer.setRoot(midiRoot_);
        coeffsDirty = true;
    }

    // MIDI 处理：last-note priority，单音模式控制基频
    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn())
        {
            float midiFreq = ScaleQuantizer::midiToFreq(static_cast<float>(msg.getNoteNumber()));
            setFrequency(midiFreq);

            // Spec D Issue 4: 捕获 velocity（0~1）
            currentVelocity = msg.getFloatVelocity();
            if (velocityToBrightness > 0.0f)
                coeffsDirty = true;

            // MIDI Scale 模式：记忆频率 + 更新 root
            if (scaleMode == 3 || scaleMode == 4)
            {
                midiBaseFreq = midiFreq;
                midiRoot_ = msg.getNoteNumber() % 12;
                midiFreqActive = true;
                quantizer.setRoot(msg.getNoteNumber() % 12);
                coeffsDirty = true;
            }

            // Spec D Issue 5: 触发内置激励器
            if (exciterEnabled)
            {
                exciterPhase = 1.0f;
                exciterAmplitude = 0.2f + 0.8f * msg.getFloatVelocity();
                // Hertz 物理锤：note-on 发射一个质量块（速度由力度决定），
                // 接触力 = K·compression^1.3，直到相对速度归零分离。
                hammerV = (0.004f + 0.020f * msg.getFloatVelocity())
                          * (1.0f + 0.5f * hammerBlend);
                hammerX = 0.0f;
                hammerContact = true;
            }
        }
    }

    // 瞬态检测：比较当前块峰值与上一块的峰值记忆
    // 始终更新峰值跟踪和包络衰减（即使 amount=0），避免重新开启时的状态突变
    if (!sampleAccurateTransient_ && tensionParam <= 0.001f)
    {
        float currentPeak = buffer.getMagnitude(0, numSamples);
        bool transientDetected = (currentPeak > previousPeak * 1.08f)
                                 && (currentPeak > 0.002f);
        previousPeak = currentPeak * 0.95f;

        if (transientDetected)
            transientEnvelope = 1.0f;

        transientEnvelope *= transientDecayRate;

        // 仅在 decayEnvAmount > 0 时才触发系数重算
        if (decayEnvAmount > 0.0f && (transientEnvelope > 0.001f || transientDetected))
            coeffsDirty = true;
    }

    // Round 7 Issue 4: 保存原始输入到 dryBuffer（exc filter 之前），
    // 供子模式做 dry/wet 混合时使用，避免 dry 信号被激励滤波器污染
    // R9.1 Issue 4: 容量已在 prepare 预分配(NUM_CHANNELS × maxBlockSize),仅断言
    jassert(dryBuffer.getNumSamples() >= numSamples
            && dryBuffer.getNumChannels() >= numChannels);
    for (int ch = 0; ch < numChannels; ++ch)
        dryBuffer.copyFrom(ch, 0, buffer, ch, 0, numSamples);

    // Excitation Filter（多类型 SVF / Comb / Formant）
    if (excitationFilterMode > 0)
    {
        const float cutNorm = std::min(excitationFilterCutoff
                              / static_cast<float>(currentSampleRate), 0.499f);

        // Parameters are constant during this process call (including MIDI
        // segments). Evaluate the original float formulas once per call,
        // retaining each filter's streaming states and arithmetic order.
        struct SvfCoefficients { float k = 0, a1 = 0, a2 = 0, a3 = 0; };
        const auto coefficients = [](float normalisedCutoff, float k)
        {
            const float g = std::tan(juce::MathConstants<float>::pi * normalisedCutoff);
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1;
            return SvfCoefficients {k, a1, a2, g * a2};
        };
        SvfCoefficients first, second;
        float shelfGain = 1.0f, combFraction = 0.0f;
        int combDelay = 1;
        switch (excitationFilterMode)
        {
            case 1: case 2: case 3:
                first = coefficients(cutNorm, excitationFilterMode == 3 ? 0.5f : 2.0f);
                break;
            case 4:
            {
                const float delay = std::clamp(static_cast<float>(currentSampleRate) / excitationFilterCutoff,
                    1.0f, static_cast<float>(EXC_COMB_SIZE - 1));
                combDelay = static_cast<int>(delay);
                combFraction = delay - std::floor(delay);
                break;
            }
            case 5:
                first = coefficients(cutNorm, 0.3f);
                second = coefficients(std::min(cutNorm * 1.5f, 0.499f), 0.3f);
                break;
            case 6:
                first = coefficients(cutNorm, 1.5f);
                shelfGain = std::pow(10.0f, excShelfGainDB / 20.0f);
                break;
            default: break;
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = buffer.getWritePointer(ch);
            for (int i = 0; i < numSamples; ++i)
            {
                float in = data[i];
                float out = in;

                switch (excitationFilterMode)
                {
                    case 1: case 2: case 3: // LP / HP / BP (SVF)
                    {
                        const float k = first.k, a1 = first.a1, a2 = first.a2, a3 = first.a3;
                        float v3 = in - excSVF[ch].ic2eq;
                        float v1 = a1 * excSVF[ch].ic1eq + a2 * v3;
                        float v2 = excSVF[ch].ic2eq + a2 * excSVF[ch].ic1eq + a3 * v3;
                        excSVF[ch].ic1eq = 2.0f * v1 - excSVF[ch].ic1eq;
                        excSVF[ch].ic2eq = 2.0f * v2 - excSVF[ch].ic2eq;
                        if (excitationFilterMode == 1)      out = v2;
                        else if (excitationFilterMode == 2)  out = in - k * v1 - v2;
                        else                                 out = v1;
                        break;
                    }
                    case 4: // Comb
                    {
                        int idx0 = excCombWritePos[ch] - combDelay;
                        if (idx0 < 0) idx0 += EXC_COMB_SIZE;
                        int idx1 = (idx0 + 1) % EXC_COMB_SIZE;
                        const float frac = combFraction;
                        float delayed = excCombBuffer[ch][(size_t) idx0] * (1.0f - frac)
                                      + excCombBuffer[ch][(size_t) idx1] * frac;
                        out = in + delayed * excCombFeedback;
                        excCombBuffer[ch][(size_t) excCombWritePos[ch]] = out;
                        excCombWritePos[ch] = (excCombWritePos[ch] + 1) % EXC_COMB_SIZE;
                        break;
                    }
                    case 5: // Formant（双 BP 串联）
                    {
                        // SVF 1
                        const float a1_1 = first.a1, a2_1 = first.a2, a3_1 = first.a3;
                        float v3_1 = in - excFormantSVF1[ch].ic2eq;
                        float v1_1 = a1_1 * excFormantSVF1[ch].ic1eq + a2_1 * v3_1;
                        float v2_1 = excFormantSVF1[ch].ic2eq + a2_1 * excFormantSVF1[ch].ic1eq + a3_1 * v3_1;
                        excFormantSVF1[ch].ic1eq = 2.0f * v1_1 - excFormantSVF1[ch].ic1eq;
                        excFormantSVF1[ch].ic2eq = 2.0f * v2_1 - excFormantSVF1[ch].ic2eq;
                        // SVF 2
                        const float a1_2 = second.a1, a2_2 = second.a2, a3_2 = second.a3;
                        float v3_2 = in - excFormantSVF2[ch].ic2eq;
                        float v1_2 = a1_2 * excFormantSVF2[ch].ic1eq + a2_2 * v3_2;
                        float v2_2 = excFormantSVF2[ch].ic2eq + a2_2 * excFormantSVF2[ch].ic1eq + a3_2 * v3_2;
                        excFormantSVF2[ch].ic1eq = 2.0f * v1_2 - excFormantSVF2[ch].ic1eq;
                        excFormantSVF2[ch].ic2eq = 2.0f * v2_2 - excFormantSVF2[ch].ic2eq;
                        out = (v1_1 + v1_2) * 2.0f;
                        break;
                    }
                    case 6: // High Shelf（频率和增益均可调，Round 7 Issue 5）
                    {
                        const float k = first.k, a1 = first.a1, a2 = first.a2, a3 = first.a3;
                        float v3 = in - excSVF[ch].ic2eq;
                        float v1 = a1 * excSVF[ch].ic1eq + a2 * v3;
                        float v2 = excSVF[ch].ic2eq + a2 * excSVF[ch].ic1eq + a3 * v3;
                        excSVF[ch].ic1eq = 2.0f * v1 - excSVF[ch].ic1eq;
                        excSVF[ch].ic2eq = 2.0f * v2 - excSVF[ch].ic2eq;
                        float hp = in - k * v1 - v2;

                        // Gain 直接从 excShelfGainDB 读取（独立旋钮，0~36 dB）
                        out = in + hp * (shelfGain - 1.0f);
                        break;
                    }
                    default: break;
                }
                data[i] = out;
            }
        }
    }

    // Spec D Issue 10: Freeze — 静默输入并锁定共振
    if (frozen)
    {
        // R9.1 Issue 4: 删除原本的 local dryCopy(它实际上从未被读取——
        // sub-mode processor 内部读取的是成员 dryBuffer)。
        // 改为直接复用成员 dryBuffer 缓存当前块输入,供 dryWet 混合使用。
        // 成员 dryBuffer 已在 prepareToPlay 按 maxBlockSize 预分配,这里不重分配。
        jassert(dryBuffer.getNumSamples() >= numSamples);
        for (int ch = 0; ch < numChannels; ++ch)
            dryBuffer.copyFrom(ch, 0, buffer, ch, 0, numSamples);

        // 静默输入（共振继续但无新激励）
        buffer.clear();

        // 临时拉长 decay
        float savedDecay = globalDecay;
        globalDecay = 100.0f;
        coeffsDirty = true;

        switch (currentSubMode)
        {
            case SubMode::Modal:            processModal(buffer, numChannels, numSamples); break;
            case SubMode::Strings:           processStrings(buffer, numChannels, numSamples); break;
            case SubMode::GridMembrane:      processGrid(buffer, numChannels, numSamples); break;
            default: break;
        }

        globalDecay = savedDecay;
        coeffsDirty = true;
        return;
    }

    // Spec G Issue 3: 内置激励器 — 纯脉冲激励（类似 Rings plucker）
    // 0.6.0: Hertz 物理锤混合——hammerBlend 0 = 旧脉冲，1 = 纯物理锤接触力。
    // Round 7 Issue 6: 移除 harmonicEnhance 对 exciter 响度的耦合
    // （harmonicEnhance 现在专表"饱和量"，不再影响激励器幅度）
    if (exciterEnabled && (exciterPhase > 0.001f || hammerContact))
    {
        const float sr = static_cast<float>(std::max(1.0, currentSampleRate));
        // 硬度 → Hertz 刚度：高 K = 短促硬接触（亮），低 K = 长推程（暗）
        const float stiffness = 4.0f + 60.0f * hammerHardness * hammerHardness;
        for (int sample = 0; sample < numSamples; ++sample)
        {
            if (exciterPhase <= 0.001f && !hammerContact) break;

            // 旧脉冲支路（按 blend 缩放）
            float pulse = 0.0f;
            if (exciterPhase > 0.001f)
            {
                if (exciterMidiPitch && midiFreqActive)
                {
                    float freq = midiBaseFreq > 0.0f ? midiBaseFreq : baseFrequency;
                    exciterSinePhase += freq / sr;
                    if (exciterSinePhase >= 1.0f) exciterSinePhase -= 1.0f;
                    pulse = std::sin(exciterSinePhase * juce::MathConstants<float>::twoPi)
                          * exciterPhase * exciterAmplitude * 30.0f;
                }
                else
                {
                    pulse = exciterPhase * exciterAmplitude * 30.0f;
                }
                exciterPhase *= exciterDecayRate;
            }

            // Hertz 锤支路：质量块积分 + 接触力，分离后力归零
            float hammerForce = 0.0f;
            if (hammerContact)
            {
                hammerX += hammerV / sr;
                if (hammerX > 0.0f)
                {
                    hammerForce = stiffness * std::pow(hammerX, 1.3f) * 30.0f;
                    hammerV -= hammerForce / sr * 0.033f;
                    if (hammerV <= 0.0f)
                    {
                        // 分离：反弹速度极小，忽略二次接触
                        hammerContact = false;
                        hammerForce = 0.0f;
                    }
                }
                else
                {
                    hammerContact = false;
                }
            }

            const float excitation = pulse * (1.0f - hammerBlend)
                                   + hammerForce * hammerBlend;
            if (excitation != 0.0f)
                for (int ch = 0; ch < numChannels; ++ch)
                    buffer.addSample(ch, sample, excitation);
        }
    }

    // R9.1 follow-up: Harmonics 属于 excitation 链路，顺序应为
    // Excitation Filter -> Harmonics -> modal/string resonators。
    // 这样谐波增强改变的是进入共振体的激励频谱，而不是事后压扁 resonator 输出。
    if (harmonicEnhance > 0.001f)
    {
        const float drive = 1.0f + harmonicEnhance * 7.0f;
        const float normalisation = std::tanh(drive);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = buffer.getWritePointer(ch);
            for (int sample = 0; sample < numSamples; ++sample)
                data[sample] = applyHarmonicEnhance(data[sample], drive, normalisation);
        }
    }

    // 子模式分支处理
    switch (currentSubMode)
    {
        case SubMode::Modal:
            processModal(buffer, numChannels, numSamples);
            break;
        case SubMode::Strings:
            processStrings(buffer, numChannels, numSamples);
            break;
        case SubMode::GridMembrane:
            processGrid(buffer, numChannels, numSamples);
            break;
        default:
            break;
    }

    // 注意：输出限幅由全局 SoftLimiter 在 PluginProcessor::processBlock() 末尾处理
}

// ============================================================================
// Modal 子模式：原有的 biquad 并联处理
// ============================================================================

void ModalSynth::processModal(juce::AudioBuffer<float>& buffer,
                              int numChannels, int numSamples)
{
    if (coeffsDirty)
    {
        recalculateCoefficients();
        coeffsDirty = false;
    }

    // ======================================================================
    // Input-driven stylized Tension, NOT energy measured inside the body.
    // The envelope runs per sample. Coefficients update on a persistent
    // 32-sample control clock, independent of host and MIDI segment boundaries.
    // ======================================================================
    if (tensionParam <= 0.001f && modalTensionShift != 1.0f)
    {
        modalTensionShift = 1.0f;
        recalculateCoefficients();
    }

    const float inputScale = 1.0f;
    // Spec D Issue 4: velocity 缩放（最低 20%）
    const float velocityScale = 0.2f + 0.8f * currentVelocity;
    // Rings 主/辅输出拓扑：奇数模态 vs 偶数模态。stereoWidth 0 = 两声道
    // 相同的经典输出（odd+even，逐位一致），1 = 奇模全左、偶模全右；
    // 分离时每边能量减半，按 width 提升 sqrt(2) 保持响度。
    const float crossWeight = 1.0f - stereoWidth;
    const float widthGain = 1.0f + stereoWidth * 0.41421356f;

    float* chData[2] = {buffer.getWritePointer(0),
                        numChannels > 1 ? buffer.getWritePointer(1) : buffer.getWritePointer(0)};
    const float* dryCh[2] = {dryBuffer.getNumChannels() > 0 ? dryBuffer.getReadPointer(0) : chData[0],
                             dryBuffer.getNumChannels() > 1 ? dryBuffer.getReadPointer(1)
                                                            : dryBuffer.getNumChannels() > 0 ? dryBuffer.getReadPointer(0) : chData[1]};

    for (int sample = 0; sample < numSamples; ++sample)
    {
        const float dryInputL = dryCh[0][sample];
        const float drive = std::min(1.0f, std::max(std::abs(chData[0][sample]), std::abs(chData[1][sample])));
        const bool sampleTransient = sampleAccurateTransient_ || tensionParam > 0.001f;
        if (sampleTransient)
        {
            if (drive > previousPeak * 1.08f && drive > .002f) transientEnvelope = 1.0f;
            previousPeak = std::max(drive, previousPeak * transientPeakDecay_);
            transientEnvelope *= transientSampleDecay_;
        }
        tensionEnv += (drive > tensionEnv ? tensionAttack_ : tensionRelease_) * (drive - tensionEnv);
        if (++tensionControlPhase_ == 32)
        {
            tensionControlPhase_ = 0;
            bool refresh = sampleTransient && decayEnvAmount > 0.0f && transientEnvelope > 0.001f;
            if (tensionParam > 0.001f)
            {
                const float shift = std::pow(2.0f, tensionParam * tensionEnv * tensionEnv / 12.0f);
                if (std::abs(shift - modalTensionShift) > 1.0e-6f)
                {
                    modalTensionShift = shift;
                    refresh = true;
                }
            }
            if (refresh) recalculateCoefficients();
        }
        const float dryInputR = dryCh[1][sample];
        const float scaledInputL = chData[0][sample] * inputScale * velocityScale;
        const float scaledInputR = chData[1][sample] * inputScale * velocityScale;

        float oddL = 0.0f, evenL = 0.0f, oddR = 0.0f, evenR = 0.0f;
        for (int i = 0; i < activeModes; ++i)
        {
            // Listen position 平滑（采样率自适应 ~50ms 过渡，消除 click）
            modes[i].smoothedListenGain += listenSmoothCoeff
                * (modes[i].listenGain - modes[i].smoothedListenGain);
            const float gain = modes[i].smoothedListenGain;
            if (i % 2 == 0)
            {
                evenL += processSample(modes[i], 0, scaledInputL) * gain;
                evenR += processSample(modes[i], 1, scaledInputR) * gain;
            }
            else
            {
                oddL += processSample(modes[i], 0, scaledInputL) * gain;
                oddR += processSample(modes[i], 1, scaledInputR) * gain;
            }
        }

        // width=0: L=R=全部模态（历史输出逐位一致）；width=1: L=奇、R=偶
        const float wetL = (oddL + evenL * crossWeight) * outputGain * widthGain;
        const float wetR = (evenR + oddR * crossWeight) * outputGain * widthGain;

        chData[0][sample] = dryInputL * (1.0f - dryWet) + wetL * dryWet;
        if (numChannels > 1)
            chData[1][sample] = dryInputR * (1.0f - dryWet) + wetR * dryWet;
    }
}

// ============================================================================
// 单采样处理（Direct Form II Transposed）
// ============================================================================

float ModalSynth::processSample(Mode& mode, int channel, float input)
{
    const float output = mode.b0 * input + mode.s1[channel];
    mode.s1[channel] = mode.b1 * input - mode.a1 * output + mode.s2[channel];
    mode.s2[channel] = mode.b2 * input - mode.a2 * output;

    return output;
}

// ============================================================================
// 参数设置
// ============================================================================

// ============================================================================
// Grid 子模式：2D FDTD 圆形膜（0.6.1）
// 离散波动方程（Jacobi 双缓冲）：u_next = g·(2u + λ²_eff·(Σnb − 4u)) − g²·u_prev + force
// λ 采用方形网格近似映射，不是圆膜基频校准；λ = 2·N·f1/(sr·√2)，步内上限 0.69，
// 高音高拆 1..4 子步。激励力注入击点，双线性读点 L/R（R 镜像 X）。
// ============================================================================

void ModalSynth::processGrid(juce::AudioBuffer<float>& buffer,
                             int numChannels, int numSamples)
{
    const float sampleRateF = static_cast<float>(std::max(1.0, currentSampleRate));

    float effectiveBaseFreq = baseFrequency;
    if (scaleMode >= 1)
        effectiveBaseFreq = quantizer.quantize(baseFrequency);
    effectiveBaseFreq = std::clamp(effectiveBaseFreq, 20.0f, 4000.0f);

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

void ModalSynth::setMembraneHitY(float y)
{
    membraneHitY = std::isfinite(y) ? std::clamp(y, 0.0f, 1.0f) : 0.5f;
}

void ModalSynth::setFrequency(float freqHz)
{
    freqHz = std::clamp(freqHz, 20.0f, 5000.0f);
    if (baseFrequency != freqHz)
    {
        baseFrequency = freqHz;
        coeffsDirty = true;
    }
}

void ModalSynth::setDecay(float decaySeconds)
{
    decaySeconds = std::clamp(decaySeconds, 0.01f, 10.0f);
    if (globalDecay != decaySeconds)
    {
        globalDecay = decaySeconds;
        coeffsDirty = true;
    }
}

void ModalSynth::setShape(float shape)
{
    shape = std::clamp(shape, 0.0f, (float)(NUM_SHAPES - 1));
    if (std::fabs(shapeParam - shape) > 1e-5f)
    {
        shapeParam = shape;
        coeffsDirty = true;
    }
}

void ModalSynth::setMaterial(float material)
{
    material = std::clamp(material, 0.0f, (float)(NUM_MATERIALS - 1));
    if (std::fabs(materialParam - material) > 1e-5f)
    {
        materialParam = material;
        coeffsDirty = true;
    }
}

void ModalSynth::setBrightness(float b)
{
    b = std::clamp(b, 0.0f, 2.0f);
    if (brightnessParam != b)
    {
        brightnessParam = b;
        coeffsDirty = true;
    }
}

void ModalSynth::setSpread(float s)
{
    s = std::clamp(s, 0.0f, 2.0f);
    if (spreadParam != s)
    {
        spreadParam = s;
        coeffsDirty = true;
    }
}

void ModalSynth::setNumModes(int count)
{
    count = std::clamp(count, 4, MAX_MODES);
    if (activeModes != count)
    {
        int oldActiveModes = activeModes;
        activeModes = count;

        // 清零新增模态的 biquad 状态（避免切换时的噪声爆发）
        if (count > oldActiveModes)
        {
            for (int i = oldActiveModes; i < count && i < static_cast<int>(modes.size()); ++i)
            {
                for (int ch = 0; ch < NUM_CHANNELS; ++ch)
                {
                    modes[i].s1[ch] = 0.0f;
                    modes[i].s2[ch] = 0.0f;
                }
            }
        }

        coeffsDirty = true;
    }
}

void ModalSynth::setDryWet(float mix)
{
    dryWet = std::clamp(mix, 0.0f, 1.0f);
}

void ModalSynth::setDecayEnvelope(float amount)
{
    decayEnvAmount = std::clamp(amount, 0.0f, 1.0f);
}

void ModalSynth::setInharmonicity(float inharm)
{
    inharm = std::clamp(inharm, 0.0f, 1.0f);
    if (inharmonicity != inharm)
    {
        inharmonicity = inharm;
        coeffsDirty = true;
    }
}

void ModalSynth::setTension(float amount)
{
    amount = std::clamp(amount, 0.0f, 1.0f);
    if (tensionParam != amount)
    {
        tensionParam = amount;
        // 偏移由 processModal 的包络路径平滑过渡，这里不动系数。
    }
}

void ModalSynth::setExcitationPosition(float position)
{
    position = std::clamp(position, 0.0f, 1.0f);
    if (excitationPosition != position)
    {
        excitationPosition = position;
        coeffsDirty = true;
    }
}

void ModalSynth::setListeningPosition(float position)
{
    position = std::clamp(position, 0.0f, 1.0f);
    if (listeningPosition != position)
    {
        listeningPosition = position;
        coeffsDirty = true;
    }
}

void ModalSynth::setScaleMode(int mode)
{
    int clamped = std::clamp(mode, 0, 4);  // 0=Free, 1=Scale, 2=Scale All, 3=MIDI, 4=MIDI All
    if (scaleMode != clamped)
    {
        scaleMode = clamped;
        // 离开 MIDI 模式时清除频率记忆
        if (clamped != 3 && clamped != 4)
        {
            midiFreqActive = false;
            midiBaseFreq = 0.0f;
        }
        coeffsDirty = true;
    }
}

void ModalSynth::setScaleRoot(int root)
{
    int old = quantizer.getRoot();
    quantizer.setRoot(root);
    if (quantizer.getRoot() != old)
        coeffsDirty = true;
}

void ModalSynth::setScaleType(int type)
{
    auto clamped = static_cast<ScaleQuantizer::ScaleType>(
        std::clamp(type, 0, ScaleQuantizer::NUM_SCALE_TYPES - 1));
    auto old = quantizer.getScaleType();
    quantizer.setScaleType(clamped);
    if (clamped != old)
        coeffsDirty = true;
}

// ============================================================================
// 预设数据外推（超出 PRESET_MODES 时）
// ============================================================================

float ModalSynth::getFreqRatio(const ShapePreset& shape, int i) const
{
    if (i < PRESET_MODES)
        return shape.freqRatios[i];

    // 线性外推：用最后两个已知比例的增长趋势延伸
    float lastRatio = shape.freqRatios[PRESET_MODES - 1];
    float secondLastRatio = shape.freqRatios[PRESET_MODES - 2];
    float growth = lastRatio - secondLastRatio;
    return lastRatio + growth * static_cast<float>(i - PRESET_MODES + 1);
}

float ModalSynth::getDecayRatio(const MaterialPreset& material, int i) const
{
    if (i < PRESET_MODES)
        return material.decayRatios[i];

    // 渐减外推：从最后一个值按 0.85 的指数递减
    float lastDecay = material.decayRatios[PRESET_MODES - 1];
    int extraSteps = i - PRESET_MODES + 1;
    return lastDecay * std::pow(0.85f, static_cast<float>(extraSteps));
}

float ModalSynth::getPresetAmplitude(const MaterialPreset& material, int i) const
{
    if (i < PRESET_MODES)
        return material.amplitudes[i];

    // 渐减外推：从最后一个值按 0.85 的指数递减
    float lastAmp = material.amplitudes[PRESET_MODES - 1];
    int extraSteps = i - PRESET_MODES + 1;
    return lastAmp * std::pow(0.85f, static_cast<float>(extraSteps));
}

// ============================================================================
// 系数重算
// ============================================================================

void ModalSynth::recalculateCoefficients()
{
    // D3: shape / material 现在是连续浮点；取相邻两个预设按小数部分插值
    int shapeA = std::clamp((int) shapeParam, 0, NUM_SHAPES - 1);
    int shapeB = std::min(shapeA + 1, NUM_SHAPES - 1);
    float shapeFrac = std::clamp(shapeParam - (float) shapeA, 0.0f, 1.0f);

    int matA = std::clamp((int) materialParam, 0, NUM_MATERIALS - 1);
    int matB = std::min(matA + 1, NUM_MATERIALS - 1);
    float matFrac = std::clamp(materialParam - (float) matA, 0.0f, 1.0f);

    const auto& shapePA = shapePresets[shapeA];
    const auto& shapePB = shapePresets[shapeB];
    const auto& materialPA = materialPresets[matA];
    const auto& materialPB = materialPresets[matB];

    // Scale / Scale All 模式下都先吸附基频到音阶
    float effectiveBaseFreq = baseFrequency;
    if (scaleMode >= 1)
        effectiveBaseFreq = quantizer.quantize(baseFrequency);

    const float sampleRateF = static_cast<float>(currentSampleRate);

    // ========================================================================
    // Rings-style 基础 Q 值（指数映射）
    // decay 0.0 → Q=50（短）, decay 0.5 → Q=500（中）, decay 1.0 → Q=5000（长）
    // globalDecay 范围 0.01~10.0，归一化到 0~1 用于指数映射
    // ========================================================================
    const float decayNorm = std::clamp((globalDecay - 0.01f) / 9.99f, 0.0f, 1.0f);
    // Biquad bandpass 的 Q 定义是 centerFreq/bandwidth
    // Q=100 → 窄但可闻的共振峰，Q=2500 → 极窄的铃声共振
    // （Rings 的 SVF 用 1+freq*q 映射到内部反馈量，语义不同，不能直接照搬）
    float baseQ = 100.0f * std::pow(25.0f, decayNorm);

    // ========================================================================
    // Rings-style brightness → Q 衰减率（q_loss）
    // brightness=0 → q_loss≈0.15（Q 急剧下降，只有基频模态可闻）
    // brightness=1 → q_loss≈1.0（Q 几乎不下降，所有模态同等共振）
    // ========================================================================
    // --- Rings-style 校准：structureNorm 和 brightness_attenuation ---
    // 映射 spreadParam (0~2) 到 Rings 的 structure (0~1) 范围
    const float structureNorm = std::clamp(spreadParam / 2.0f, 0.0f, 1.0f);

    // 当 spread 很低时轻微降低 brightness，防止谐波系列高 Q 削波
    // 8 次方使这个衰减只在极端低 spread 时生效
    float brightness_attenuation = 1.0f - structureNorm;
    brightness_attenuation *= brightness_attenuation;  // 2 次方
    brightness_attenuation *= brightness_attenuation;  // 4 次方
    brightness_attenuation *= brightness_attenuation;  // 8 次方
    float effectiveBrightness = brightnessParam * (1.0f - 0.2f * brightness_attenuation);

    // Spec D Issue 4: Velocity → Brightness 偏移
    effectiveBrightness += velocityToBrightness * (currentVelocity - 0.5f) * 0.4f;
    effectiveBrightness = std::clamp(effectiveBrightness, 0.0f, 2.0f);

    float q_loss;
    if (effectiveBrightness <= 1.0f)
    {
        // Rings 系数：0.85 + 0.15（原来是 0.95 + 0.05）
        // 高阶模态最低 q_loss 从 0.05 提升到 0.15，配合 damping_rate 保持存在感
        q_loss = effectiveBrightness * (2.0f - effectiveBrightness) * 0.85f + 0.15f;
    }
    else
    {
        // 1.0~2.0：线性扩展，q_loss 从 1.0 到 1.5
        // q_loss > 1.0 意味着每个后续模态 Q 值递增（反向衰减）
        q_loss = 1.0f + (effectiveBrightness - 1.0f) * 0.5f;
    }

    // 当前 Q 值（在循环中逐级递减）
    float currentQ = baseQ;

    // ========================================================================
    // 0.6.4 高频衰减地板（τ floor）
    // 旧实现里 brightness 的 q_loss 逐级塌缩让高频模态 τ=Q/(πf) 缩到 1-2 ms
    // （f0=220 时 3.4 kHz 处 τ≈1.4 ms），持续听感只剩低频。物理薄板的损耗
    // 约为 τ∝f^-0.5，这里以 τ_0·(f0/f)^0.75 为下限（比物理略陡、远缓于旧律），
    // 并按亮度缩放（0.3~1.0）：暗端仍能暗，但不再允许毫秒级瞬亡。
    // ========================================================================
    const float f0Floor = std::max(effectiveBaseFreq, 20.0f);
    const float normF0Floor = f0Floor / sampleRateF;
    const float tau0 = (normF0Floor < 0.49f)
        ? (baseQ * (1.0f + normF0Floor * 4.0f)) / (juce::MathConstants<float>::pi * f0Floor)
        : 0.0f;
    const float floorScale = 0.3f + 0.7f * std::min(effectiveBrightness, 1.0f);

    // ========================================================================
    // Stiffness（泛音伸展）— 由 inharmonicity 参数控制
    // 与随机微失谐叠加，二次方映射使低值区域更精细
    // ========================================================================
    // Rings lut_stiffness：连续 structure -> 刚度（负=聚拢 / 正=展开），
    // 叠加 inharmonicity 的二次方微伸展项。
    const float tablePos = std::clamp(stretchParam, 0.0f, 1.0f) * 256.0f;
    const int tableIdx = static_cast<int>(tablePos);
    const float tableFrac = tablePos - static_cast<float>(tableIdx);
    float stiffness = kLutStiffness[tableIdx]
        + (kLutStiffness[tableIdx + 1] - kLutStiffness[tableIdx]) * tableFrac;
    stiffness += 0.1f * std::pow(inharmonicity, 2.0f);
    float stretchFactor = 1.0f;

    // Rings-style q_loss 恢复率：spreadParam 越高，高阶模态 Q 衰减越慢
    // 每个模态上 q_loss 被稍微拉回 1.0（最多拉回 10%），
    // 防止经过 15-20 次累乘后 q_loss 趋近于零导致最高模态完全消失
    float q_loss_damping_rate = structureNorm * (2.0f - structureNorm) * 0.1f;

    for (int i = 0; i < activeModes; ++i)
    {
        // ================================================================
        // 1. 频率：材质预设比例 × spread × stiffness 伸展 × 微失谐
        // ================================================================
        // D3: shape 预设之间做线性插值
        const float ratioA = getFreqRatio(shapePA, i);
        const float ratioB = getFreqRatio(shapePB, i);
        const float rawRatio = ratioA + (ratioB - ratioA) * shapeFrac;
        const float adjustedRatio = 1.0f + (rawRatio - 1.0f) * spreadParam;

        // Stiffness 确定性伸展：高阶模态频率逐渐拉开
        float freq = effectiveBaseFreq * adjustedRatio * stretchFactor;

        // 0.6.5 Tension：全体模态块级频率乘子（含简并对一起爬升）
        freq *= modalTensionShift;

        // 微失谐叠加（随机偏移，三次方映射到 0~1200 cents）
        const float maxDetuneCents = 1200.0f * std::pow(inharmonicity, 3.0f);
        const float detuneCents = detuneOffsets[i] * maxDetuneCents;
        const float detuneMultiplier = std::pow(2.0f, detuneCents / 1200.0f);
        freq *= detuneMultiplier;

        // Scale All 模式：每个模态独立吸附到调式内最近的音符
        if ((scaleMode == 2 || scaleMode == 4) && i < experimentalQuantizedModes_)
            freq = quantizer.quantize(freq);

        // 奈奎斯特安全限制（0.49，和 Rings 相同）
        const float normalizedFreq = freq / sampleRateF;
        if (normalizedFreq >= 0.49f)
        {
            modes[i].amplitude = 0.0f;
            modes[i].b0 = 0.0f;
            modes[i].b1 = 0.0f;
            modes[i].b2 = 0.0f;
            modes[i].a1 = 0.0f;
            modes[i].a2 = 0.0f;
            // 仍然更新循环变量
            stretchFactor += stiffness;
            if (stiffness < 0.0f) stiffness *= 0.93f; else stiffness *= 0.98f;
            // Rings-style q_loss 恢复：防止最高模态 Q 值归零
            q_loss += q_loss_damping_rate * (1.0f - q_loss);
            currentQ *= q_loss;
            continue;
        }

        modes[i].frequency = std::max(freq, 20.0f);

        // ================================================================
        // 2. Q 值：Rings-style（Q 和频率成正比 + 逐级衰减）
        //    Q = 1 + normalizedFreq * currentQ
        //    高频模态天然获得更高 Q，补偿频谱掩蔽
        // ================================================================
        // Rings-style：Q 和归一化频率成正比
        // 高频模态获得更高 Q，补偿感知掩蔽
        // frequencyQScale 值 4.0 使得 Nyquist/2 处的模态 Q 约为基频的 2 倍
        const float frequencyQScale = 4.0f;
        float modeQ = currentQ * (1.0f + normalizedFreq * frequencyQScale);

        // 0.6.4 高频衰减地板：τ 不得低于 τ_0·(f0/f)^0.75·floorScale
        if (tau0 > 0.0f)
        {
            const float tauFloor = tau0 * std::pow(f0Floor / modes[i].frequency, 0.75f)
                                   * floorScale;
            modeQ = std::max(modeQ, juce::MathConstants<float>::pi * modes[i].frequency * tauFloor);
        }
        modes[i].q = std::min(modeQ, 5000.0f);
        if (experimentalMaterialLoss_)
        {
            // M-A: independently defined amplitude T60(f); physical-inspired,
            // NOT calibrated material data. Q=pi*f*T60/ln(1000), then measure
            // the actual digital pole decay rather than assuming equality.
            static constexpr float slopes[] {0.35f,1.25f,0.25f,1.3f,0.2f};
            static constexpr float lengths[] {1.0f,0.55f,0.9f,0.3f,1.2f};
            const float slope = slopes[matA] + matFrac * (slopes[matB]-slopes[matA]);
            const float length = lengths[matA] + matFrac * (lengths[matB]-lengths[matA]);
            const float t60 = globalDecay * length * std::pow(f0Floor/modes[i].frequency,slope);
            modes[i].q = std::clamp(juce::MathConstants<float>::pi*modes[i].frequency*t60/std::log(1000.0f),.5f,5000.0f);
        }

        // 低 Q 模态静默：Q < 10 时 biquad 带通变成宽带透传，
        // 会混入不带共振感的原信号。将其振幅置零，等效于关闭该模态。
        // 这替代了 Rings SVF 的自然低 Q 增益衰减行为。
        if (modes[i].q < 10.0f && !experimentalMaterialLoss_)
        {
            modes[i].amplitude = 0.0f;
            modes[i].b0 = 0.0f;
            modes[i].b1 = 0.0f;
            modes[i].b2 = 0.0f;
            modes[i].a1 = 0.0f;
            modes[i].a2 = 0.0f;
            stretchFactor += stiffness;
            if (stiffness < 0.0f) stiffness *= 0.93f; else stiffness *= 0.98f;
            // Rings-style q_loss 恢复：防止最高模态 Q 值归零
            q_loss += q_loss_damping_rate * (1.0f - q_loss);
            currentQ *= q_loss;
            continue;
        }

        // ================================================================
        // 3. 振幅：材质预设 × 激励位置调制
        // ================================================================
        // 激励位置增益（模拟不同敲击位置对各模态的激发强度）
        // 平方函数增加对比度：节点处更接近 0，波腹处保持 1
        float posGain = std::sin(
            juce::MathConstants<float>::pi * excitationPosition * static_cast<float>(i + 1));
        posGain = posGain * posGain;

        // 材质预设振幅（Metal 高阶逐减、Glass 高阶持续、Wood 急速衰落）
        // D3: 两个材质预设之间按 matFrac 插值
        const float ampA = getPresetAmplitude(materialPA, i);
        const float ampB = getPresetAmplitude(materialPB, i);
        const float presetAmp = ampA + (ampB - ampA) * matFrac;

        // 瞬态振幅提升（Rings-style：高阶模态获得更多振幅提升）
        float transientAmpBoost = 1.0f;
        if (decayEnvAmount > 0.0f && transientEnvelope > 0.001f)
        {
            const float modeIndex = (activeModes > 1)
                ? static_cast<float>(i) / static_cast<float>(activeModes - 1)
                : 0.0f;
            transientAmpBoost = 1.0f + transientEnvelope * decayEnvAmount
                                * modeIndex * 10.0f;
        }

        // Q-proportional gain：biquad 带通在高 Q 时通过能量极低，
        // 需要以 sqrt(Q) 为比例补偿（近似 SVF 共振增益特性）
        float qCompensation = std::sqrt(modes[i].q / 100.0f);
        qCompensation = std::min(qCompensation, 8.0f);
        modes[i].amplitude = posGain * presetAmp * transientAmpBoost * qCompensation;
        if (experimentalMaterialLoss_) modes[i].amplitude *= modes[i].q/(modes[i].q+10.0f);

        // 拾音位置增益（独立于激励位置，作用在输出端）
        // 边界处理：position 端点处 sin(0)=0 → 0.001 偏移避免全静音
        float lisGain = std::sin(
            juce::MathConstants<float>::pi
            * (listeningPosition * 0.998f + 0.001f)
            * static_cast<float>(i + 1));
        modes[i].listenGain = lisGain * lisGain;

        // 4. 计算 biquad 系数
        recalculateMode(modes[i]);

        // ================================================================
        // 5. 更新循环变量
        // ================================================================
        stretchFactor += stiffness;
        // Rings stiffness 衰减：防止负 stiffness 导致频率折回
        if (stiffness < 0.0f)
            stiffness *= 0.93f;
        else
            stiffness *= 0.98f;

        // Q 值逐级衰减（brightness 的核心作用点）
        // Rings-style q_loss 恢复：防止最高模态 Q 值归零
        q_loss += q_loss_damping_rate * (1.0f - q_loss);
        currentQ *= q_loss;
    }
}

// ============================================================================
// String 子模式 — DelayLine / DampingFilter / StringVoice 实现
// ============================================================================

float ModalSynth::DelayLine::readHermite(int channel, float delaySamples) const
{
    const int bufSize = static_cast<int>(buffer[channel].size());
    if (bufSize < 4) return 0.0f;

    // 限制延迟范围，留出 Hermite 4 点空间
    if (delaySamples < 1.0f) delaySamples = 1.0f;
    if (delaySamples > static_cast<float>(bufSize - 3))
        delaySamples = static_cast<float>(bufSize - 3);

    const float readPos = static_cast<float>(writeIndex[channel]) - delaySamples;
    int idx0 = static_cast<int>(std::floor(readPos)) - 1;
    float frac = readPos - std::floor(readPos);

    auto wrap = [&](int i) -> int {
        i = i % bufSize;
        return (i < 0) ? i + bufSize : i;
    };

    float xm1 = buffer[channel][wrap(idx0)];
    float x0  = buffer[channel][wrap(idx0 + 1)];
    float x1  = buffer[channel][wrap(idx0 + 2)];
    float x2  = buffer[channel][wrap(idx0 + 3)];

    float c = (x1 - xm1) * 0.5f;
    float v = x0 - x1;
    float w = c + v;
    float a = w + v + (x2 - x0) * 0.5f;
    float b = w + a;

    return ((a * frac - b) * frac + c) * frac + x0;
}

float ModalSynth::DelayLine::read(int channel, float delaySamples) const
{
    const int bufSize = static_cast<int>(buffer[channel].size());
    int readIdx = writeIndex[channel] - static_cast<int>(std::round(delaySamples));
    readIdx = readIdx % bufSize;
    if (readIdx < 0) readIdx += bufSize;
    return buffer[channel][readIdx];
}

float ModalSynth::DampingFilter::process(int channel, float input)
{
    // FIR 部分：一阶低通混合（brightness 控制平均权重）+ 增益衰减
    float firOut = (input + prevInput[channel]) * 0.5f * brightness
                 + input * (1.0f - brightness);
    prevInput[channel] = input;
    firOut *= dampingCoeff;

    // IIR 一阶低通
    iirLP[channel] += iirFreq * (firOut - iirLP[channel]);
    return iirLP[channel];
}

void ModalSynth::DampingFilter::configure(float dampCoeff, float bright, float cutoffNorm)
{
    dampingCoeff = std::clamp(dampCoeff, 0.0f, 0.9999f);
    brightness   = std::clamp(bright,    0.0f, 1.0f);
    iirFreq      = std::clamp(cutoffNorm * 2.0f, 0.0f, 0.999f);
}

void ModalSynth::DampingFilter::reset()
{
    prevInput.fill(0.0f);
    iirLP.fill(0.0f);
}

void ModalSynth::StringVoice::init(int delaySize)
{
    delayLine.init(delaySize);
    damping.reset();
    stretchAP.reset();
    curvedBridge.fill(0.0f);
    dispersionNoise.fill(0.0f);
    dcBlockX.fill(0.0f);
    dcBlockY.fill(0.0f);
    outSample.fill(0.0f);
}

void ModalSynth::StringVoice::reset()
{
    delayLine.reset();
    damping.reset();
    stretchAP.reset();
    curvedBridge.fill(0.0f);
    dispersionNoise.fill(0.0f);
    dcBlockX.fill(0.0f);
    dcBlockY.fill(0.0f);
    outSample.fill(0.0f);
}

// ============================================================================
// R9.1 Issue 1: 谐波饱和（成员函数形式）
// ============================================================================
// 原为 processModal 内部 lambda。现在作为 excitation 链路的一步，
// 在 Excitation Filter 和 resonator/string 子模式之间统一调用。
// 算法未改动：drive=1+harmonicEnhance*7、tanh(wet*drive)/tanh(drive)、
// 按 harmonicEnhance 做 dry/wet 混合。

float ModalSynth::applyHarmonicEnhance(float wet, float drive, float normalisation) const
{
    const float saturated = std::tanh(wet * drive) / normalisation;
    return wet * (1.0f - harmonicEnhance) + saturated * harmonicEnhance;
}

// ============================================================================
// Strings 子模式（0.6.21 合并原 Sympathetic + Inharmonic）
// 一根色散主弦（allpass 色散 + 弯桥 + 色散噪声，inharmonicity 全参数生效）
// 耦合驱动一组共鸣弦（semitone 展开调弦）——一根演奏弦带一套共鸣弦的物理结构。
// ============================================================================

void ModalSynth::processStrings(juce::AudioBuffer<float>& buffer,
                                int numChannels, int numSamples)
{
    // 共鸣弦相对于主弦的半音偏移（围绕基频的八度/五度展开）
    static const float semitoneOffsets[MAX_STRINGS] = {
        0.0f, -12.0f, -7.02f, 7.02f, 12.0f, 5.0f, 19.02f
    };
    activeStrings = MAX_STRINGS;

    float effectiveBaseFreq = baseFrequency;
    if (scaleMode >= 1)
        effectiveBaseFreq = quantizer.quantize(baseFrequency);

    const float sampleRateF = static_cast<float>(currentSampleRate);

    // Rings-style infinite-decay crossfade（主弦与共鸣弦共用）:
    // decay >= 9.5 s 后环增益滑向自持。
    const float toInfinite = std::clamp(20.0f * (globalDecay - 9.5f), 0.0f, 1.0f);

    // ---- 主弦（strings[0]）：色散参数 ----
    strings[0].frequency = std::clamp(effectiveBaseFreq, 20.0f, 10000.0f);
    float baseDelay = sampleRateF / strings[0].frequency;
    baseDelay = std::clamp(baseDelay, 8.0f, static_cast<float>(STRING_DELAY_SIZE - 8));
    strings[0].delay = baseDelay;

    float rt60 = globalDecay * sampleRateF;
    float mainFeedback = std::pow(10.0f, -3.0f * baseDelay / std::max(rt60, 1.0f));
    mainFeedback = std::clamp(mainFeedback, 0.0f, 0.9995f);

    float bright = std::clamp(brightnessParam * 0.5f, 0.0f, 1.0f);
    bright = bright * bright;
    float cutoff = std::min(
        strings[0].frequency * std::pow(2.0f, brightnessParam * 2.0f),
        sampleRateF * 0.499f);
    if (toInfinite > 0.0f)
    {
        mainFeedback += toInfinite * (0.99999f - mainFeedback);
        bright += toInfinite * (1.0f - bright);
        cutoff += toInfinite * (sampleRateF * 0.499f - cutoff);
    }
    strings[0].damping.configure(mainFeedback, bright, cutoff / sampleRateF);

    // Dispersion 参数（inharmonicity 0~1 映射到 -1~+1）
    float dispersion = inharmonicity * 2.0f - 1.0f;
    float stretchPoint = (dispersion > 0.0f)
        ? dispersion * (2.0f - dispersion) * 0.475f
        : 0.0f;
    float noiseAmount = (dispersion > 0.75f) ? 4.0f * (dispersion - 0.75f) : 0.0f;
    noiseAmount = noiseAmount * noiseAmount * 0.025f;
    float bridgeCurving = (dispersion < 0.0f) ? -dispersion : 0.0f;
    bridgeCurving = bridgeCurving * bridgeCurving * 0.01f;
    float apGain = stretchPoint / (1.0f - stretchPoint + 1.0e-6f);

    // 色散噪声调制带宽（随亮度收窄，与原 Inharmonic 弦一致）
    float noiseFilter = std::pow(2.0f, (brightnessParam - 1.0f) * 4.0f);
    noiseFilter = std::clamp(noiseFilter, 0.001f, 1.0f);

    // ---- 共鸣弦组（strings[1..]）----
    const float couplingGain = 0.2f / static_cast<float>(activeStrings);
    for (int s = 1; s < activeStrings; ++s)
    {
        float offset = semitoneOffsets[s] * spreadParam;
        float freq = effectiveBaseFreq * std::pow(2.0f, offset / 12.0f);
        if (scaleMode >= 1)
            freq = quantizer.quantize(freq);
        strings[s].frequency = std::clamp(freq, 20.0f, 10000.0f);

        float delay = sampleRateF / strings[s].frequency;
        delay = std::clamp(delay, 4.0f, static_cast<float>(STRING_DELAY_SIZE - 4));
        strings[s].delay = delay;

        float feedbackCoeff = std::pow(10.0f, -3.0f * delay / std::max(rt60, 1.0f));
        feedbackCoeff = std::clamp(feedbackCoeff, 0.0f, 0.9995f);

        float sympBright = std::clamp(brightnessParam * 0.5f, 0.0f, 1.0f);
        sympBright = sympBright * sympBright;
        float sympCutoff = std::min(
            strings[s].frequency * std::pow(2.0f, brightnessParam * 2.0f),
            sampleRateF * 0.499f);
        if (toInfinite > 0.0f)
        {
            feedbackCoeff += toInfinite * (0.99999f - feedbackCoeff);
            sympBright += toInfinite * (1.0f - sympBright);
            sympCutoff += toInfinite * (sampleRateF * 0.499f - sympCutoff);
        }
        strings[s].damping.configure(feedbackCoeff, sympBright, sympCutoff / sampleRateF);

        float sympatheticDamping = std::clamp(0.7f + globalDecay * 0.027f, 0.0f, 0.9999f);
        strings[s].damping.dampingCoeff *= sympatheticDamping;
    }

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* channelData = buffer.getWritePointer(ch);
        const auto* dryData = (ch < dryBuffer.getNumChannels())
                              ? dryBuffer.getReadPointer(ch) : channelData;

        for (int sample = 0; sample < numSamples; ++sample)
        {
            const float filteredInput = channelData[sample];
            const float dryInput = dryData[sample];
            float exciteIn = filteredInput * (0.2f + 0.8f * currentVelocity);

            // ---- 主弦：色散弦机制 + 外部激励 ----
            float currentDelay = strings[0].delay;

            // 色散噪声调制
            float noise = 2.0f * inharmonicRng[(size_t) ch].nextFloat() - 1.0f;
            noise *= 1.0f / (0.2f + noiseFilter);
            strings[0].dispersionNoise[(size_t) ch] += noiseFilter
                * (noise - strings[0].dispersionNoise[(size_t) ch]);

            float delayFM = 1.0f;
            delayFM += strings[0].dispersionNoise[(size_t) ch] * noiseAmount;
            delayFM -= strings[0].curvedBridge[(size_t) ch] * bridgeCurving;
            currentDelay *= delayFM;
            currentDelay = std::clamp(currentDelay, 8.0f,
                                      static_cast<float>(STRING_DELAY_SIZE - 8));

            float apDelay = currentDelay * stretchPoint;
            float mainDelay = currentDelay - apDelay;

            float mainS;
            if (apDelay >= 4.0f && mainDelay >= 4.0f)
            {
                mainS = strings[0].delayLine.readHermite(ch, mainDelay);
                mainS = strings[0].stretchAP.process(ch, mainS, apGain);
            }
            else
            {
                mainS = strings[0].delayLine.readHermite(ch, currentDelay);
            }

            // DC blocker（负色散时混入）
            float sAC = mainS;
            float dcY = sAC - strings[0].dcBlockX[ch]
                       + 0.995f * strings[0].dcBlockY[ch];
            strings[0].dcBlockX[ch] = sAC;
            strings[0].dcBlockY[ch] = dcY;
            float acBlockAmount = (dispersion < 0.0f) ? -dispersion : 0.0f;
            mainS += acBlockAmount * (dcY - mainS);

            // 弯桥状态更新
            float value = std::fabs(mainS) - 0.025f;
            float sign = (mainS > 0.0f) ? 1.0f : -1.5f;
            strings[0].curvedBridge[(size_t) ch] = (std::fabs(value) + value) * sign;

            mainS += exciteIn;
            mainS = strings[0].damping.process(ch, mainS);
            if (pipeMode) mainS = -mainS;
            strings[0].delayLine.write(ch, mainS);
            strings[0].outSample[ch] = mainS;

            // ---- 共鸣弦组：仅接收主弦耦合 ----
            float coupling = strings[0].outSample[ch] * couplingGain;
            float sympatheticSum = 0.0f;
            for (int st = 1; st < activeStrings; ++st)
            {
                float s = strings[st].delayLine.readHermite(ch, strings[st].delay);
                s += coupling;
                s = strings[st].damping.process(ch, s);
                if (pipeMode) s = -s;
                strings[st].delayLine.write(ch, s);
                sympatheticSum += s;
            }

            const float wetOut = (mainS * 0.5f + sympatheticSum * 0.08f) * outputGain;
            channelData[sample] = dryInput * (1.0f - dryWet) + wetOut * dryWet;
        }
    }
}


// SubMode 设置
// ============================================================================

void ModalSynth::setSubMode(int mode)
{
    auto newMode = static_cast<SubMode>(std::clamp(mode, 0, NUM_SUB_MODES - 1));
    if (currentSubMode != newMode)
    {
        currentSubMode = newMode;
        coeffsDirty = true;
        reset();
    }
}

void ModalSynth::setPipeMode(bool enabled)
{
    pipeMode = enabled;
}

void ModalSynth::setStretch(float stretch)
{
    stretch = std::clamp(stretch, 0.0f, 1.0f);
    if (stretchParam != stretch)
    {
        stretchParam = stretch;
        coeffsDirty = true;
    }
}

void ModalSynth::setStereoWidth(float width)
{
    stereoWidth = std::isfinite(width) ? std::clamp(width, 0.0f, 1.0f) : 0.0f;
}

int ModalSynth::getPublishedResonanceCount() const noexcept
{
    if (currentSubMode == SubMode::Modal)
        return std::min(activeModes, static_cast<int>(modes.size()));

    if (currentSubMode == SubMode::GridMembrane)
        return 1;

    return std::min(activeStrings, MAX_STRINGS);
}

float ModalSynth::getPublishedResonanceFrequencyHz(int index) const noexcept
{
    const int count = getPublishedResonanceCount();
    if (index < 0 || index >= count)
        return 0.0f;

    if (currentSubMode == SubMode::Modal)
    {
        const auto& mode = modes[static_cast<size_t>(index)];
        // Above-Nyquist or otherwise inactive modes have zero coefficients.
        // Do not make the informed suppressor notch a stale/default frequency
        // for a resonance that is not present in the audible output.
        return mode.amplitude > 0.0f ? mode.frequency : 0.0f;
    }

    if (currentSubMode == SubMode::GridMembrane)
        return index == 0 ? std::max(20.0f, gridF1) : 0.0f;

    return strings[static_cast<size_t>(index)].frequency;
}

// ============================================================================
// Spec D Round 5 setters
// ============================================================================

void ModalSynth::setVelocityToBrightness(float amount)
{
    amount = std::clamp(amount, 0.0f, 1.0f);
    if (velocityToBrightness != amount)
    {
        velocityToBrightness = amount;
        coeffsDirty = true;
    }
}

void ModalSynth::setExciterEnabled(bool enabled)
{
    exciterEnabled = enabled;
}

void ModalSynth::setExciterMidiPitch(bool enabled)
{
    exciterMidiPitch = enabled;
}

void ModalSynth::setHarmonicEnhance(float amount)
{
    harmonicEnhance = std::clamp(amount, 0.0f, 1.0f);
}

void ModalSynth::setExcitationFilterMode(int mode)
{
    excitationFilterMode = std::clamp(mode, 0, 6);
}

void ModalSynth::setExcitationFilterCutoff(float cutoffHz)
{
    excitationFilterCutoff = std::clamp(cutoffHz, 20.0f, 20000.0f);
}

void ModalSynth::setExcShelfGain(float gainDB)
{
    excShelfGainDB = std::clamp(gainDB, 0.0f, 36.0f);
}

void ModalSynth::setHammer(float blend)
{
    hammerBlend = std::isfinite(blend) ? std::clamp(blend, 0.0f, 1.0f) : 0.0f;
}

void ModalSynth::setHammerHardness(float hardness)
{
    hammerHardness = std::isfinite(hardness) ? std::clamp(hardness, 0.0f, 1.0f) : 0.5f;
}

void ModalSynth::setFreeze(bool freeze)
{
    frozen = freeze;
}

void ModalSynth::recalculateMode(Mode& mode)
{
    const float w0 = 2.0f * juce::MathConstants<float>::pi * mode.frequency
                     / static_cast<float>(currentSampleRate);
    const float sinW0 = std::sin(w0);
    const float cosW0 = std::cos(w0);
    const float alpha = sinW0 / (2.0f * mode.q);
    const float a0 = 1.0f + alpha;

    mode.b0 = (alpha * mode.amplitude) / a0;
    mode.b1 = 0.0f;
    mode.b2 = -(alpha * mode.amplitude) / a0;
    mode.a1 = (-2.0f * cosW0) / a0;
    mode.a2 = (1.0f - alpha) / a0;
}
