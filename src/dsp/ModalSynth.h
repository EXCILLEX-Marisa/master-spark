#pragma once

#include "EffectProcessor.h"
#include "ScaleQuantizer.h"
#include <array>
#include <vector>

/**
 * ModalSynth -- Modal Synthesis 效果模式
 *
 * 灵感来源：Mutable Instruments Rings 的 modal resonator 模型。
 * 使用一组并联的二阶带通谐振器（biquad bandpass filter）来模拟物理物体
 * 的振动模态，产生金属、玻璃、木材、膜等不同材质的共振质感。
 *
 * 与 Resochord 的核心区别：
 *   Resochord: feedback comb filter, 等间距谐波, 3 组 → 和弦共鸣
 *   ModalSynth: biquad bandpass, 任意频率比, 4-512 个 → 材质音色
 *
 * 单个模态的 DSP：
 *   标准二阶 IIR 带通滤波器（Direct Form II Transposed）
 *   H(z) = (b0 + b1*z^-1 + b2*z^-2) / (1 + a1*z^-1 + a2*z^-2)
 *
 *   差分方程：
 *     y[n] = b0*x[n] + s1
 *     s1   = b1*x[n] - a1*y[n] + s2
 *     s2   = b2*x[n] - a2*y[n]
 *
 *   系数（Audio EQ Cookbook, Bristow-Johnson）：
 *     w0 = 2*pi*F / sampleRate
 *     alpha = sin(w0) / (2*Q)
 *     a0 = 1 + alpha
 *     b0 = (alpha * A) / a0
 *     b1 = 0
 *     b2 = -(alpha * A) / a0
 *     a1 = (-2 * cos(w0)) / a0
 *     a2 = (1 - alpha) / a0
 *
 * 多模态并联：
 *   output = sum( mode_i.process(input) )  for i = 0..N-1
 *   纯并联，模态之间无反馈/耦合。
 */
class ModalSynth : public EffectProcessor
{
public:
    // 形状预设枚举（控制频率比分布）
    enum class Shape
    {
        Plate = 0,
        Beam,
        MembraneShape,
        BellShape,
        GlassShape,
        Pipe,
        Tube,
        Cantilever,
        NumShapes
    };

    static constexpr int NUM_SHAPES = static_cast<int>(Shape::NumShapes);

    static constexpr const char* shapeNames[] = {
        "Plate", "Beam", "Membrane", "Bell", "Glass", "Pipe", "Tube", "Cantilever"
    };

    // 材质预设枚举（控制衰减/振幅特性）
    enum class Material
    {
        Metal = 0,
        Wood,
        Glass,
        Damped,
        Sustained,
        NumMaterials
    };

    static constexpr int NUM_MATERIALS = static_cast<int>(Material::NumMaterials);

    static constexpr const char* materialNames[] = {
        "Metal", "Wood", "Glass", "Damped", "Sustained"
    };

    // 子模式枚举（对应 Rings 的共振模型）
    enum class SubMode
    {
        Modal = 0,          // 并联 biquad 带通（现有）
        Strings,            // 0.6.21 合并：色散主弦（inharmonic）+ 共鸣弦组（sympathetic）
        GridMembrane,       // Discrete masked-grid membrane, not calibrated instrument measurements.
        NumSubModes
    };

    static constexpr int NUM_SUB_MODES = static_cast<int>(SubMode::NumSubModes);

    static constexpr const char* subModeNames[] = {
        "Modal", "Strings", "Grid"
    };

    ModalSynth();
    ~ModalSynth() override = default;

    void prepare(double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process(juce::AudioBuffer<float>& buffer,
                 juce::MidiBuffer& midiMessages,
                 const juce::AudioBuffer<float>* sidechainBuffer = nullptr) override;
    int getLatencySamples() const override { return 0; }

    // ========================================================================
    // 参数设置（由 PluginProcessor 在 processBlock 开头调用）
    // ========================================================================

    /** 设置基频（Hz）。所有模态的共振频率以此为锚点。 */
    void setFrequency(float freqHz);

    /** 设置全局衰减时间（秒）。各模态按 decay_ratio 缩放。 */
    void setDecay(float decaySeconds);

    /** 设置形状（0.0 ~ NUM_SHAPES-1，D3 起连续：两个预设间按小数部分插值） */
    void setShape(float shape);

    /** 设置材质（0.0 ~ NUM_MATERIALS-1，D3 起连续：两个预设间按小数部分插值） */
    void setMaterial(float material);

    /**
     * 设置明亮度（0.0 ~ 1.0）— Rings-style Q 衰减率控制。
     * 控制 Q 值的逐级衰减率（q_loss），而非直接控制振幅：
     *   q_loss = brightness * (2 - brightness) * 0.95 + 0.05
     * brightness = 0 → q_loss ≈ 0.05（每个后续模态 Q 急剧下降，只有基频可闻）
     * brightness = 1 → q_loss ≈ 1.0（Q 几乎不衰减，所有模态同等共振）
     */
    void setBrightness(float brightness);

    /**
     * 设置频率比间距缩放（0.0 ~ 2.0）。
     *   adjusted_ratio[i] = 1.0 + (preset_ratio[i] - 1.0) * spread
     * spread = 1.0 → 原始预设
     * spread = 0.0 → 所有模态坍缩到基频
     * spread = 2.0 → 模态拉开（更不和谐）
     */
    void setSpread(float spread);

    /** 设置激活的模态数量（4 ~ 512，按档位选择） */
    void setNumModes(int count);

    /** 设置干湿比（0.0 = 全干，1.0 = 全湿） */
    void setDryWet(float mix);

    /**
     * 设置衰减包络量（0.0 ~ 1.0）。
     * 瞬态检测 + 高频模态 Q 值动态提升，使打击瞬间高频更亮、随后暗下来。
     * 0.0 = 无动态，0.3 = 自然，高值 = 明显的瞬态"闪光"。
     */
    void setDecayEnvelope(float amount);

    /**
     * 设置非谐性/微失谐（0.0 ~ 1.0）。
     * 为每个模态施加随机的微小频率偏移，使声音更厚实、更有机。
     * 三次方映射到 0~1200 cents 的最大偏移范围。
     */
    void setInharmonicity(float inharm);

    /** Input-driven stylized tension (0..1): 30/300 ms sample-domain envelope,
     *  at most one semitone, coefficients updated on a 32-sample control clock. */
    void setTension(float amount);
    // Corrected feedforward body uses a host-independent transient clock;
    // legacy Parallel keeps its original envelope for frozen compatibility.
    void setSampleAccurateTransient(bool enabled) noexcept { sampleAccurateTransient_ = enabled; }
    // Offline candidates, intentionally not exposed through product APVTS.
    void setExperimentalMaterialLoss(bool enabled) noexcept { experimentalMaterialLoss_ = enabled; coeffsDirty = true; }
    void setExperimentalQuantizedModes(int count) noexcept { experimentalQuantizedModes_ = std::max(0,count); coeffsDirty = true; }

    /**
     * Rings-style structure/stretch (0.0 ~ 1.0), Modal 子模式生效。
     * 查 lut_stiffness 表得到连续的逐模态频率伸展增量：
     *   0.0~0.25 负刚度——泛音向基频聚拢成非谐波簇；
     *   0.25     刚度为零——精确谐波级数（默认，与历史声音一致）；
     *   0.25~1.0 正刚度——泛音逐渐展开、高阶越拉越远。
     * 与 Inharmonicity（随机微失谐）正交叠加。
     */
    void setStretch(float stretch);

    /**
     * 奇偶模态立体声分离（0.0 ~ 1.0），Modal 子模式生效。
     * 0 = 两声道相同的经典输出；1 = 奇数模态全左、偶数模态全右
     * （Rings 的主/辅输出拓扑），中间为线性混合并做能量补偿。
     */
    void setStereoWidth(float width);

    /**
     * 设置激励位置（0.0 ~ 1.0）。
     * 模拟在物体不同位置敲击，不同位置激发不同模态的强度。
     * 第 i 个模态的增益调制：|sin(pi * position * (i+1))|
     * position = 0.5 时，奇数模态最强、偶数模态被抑制。
     */
    void setExcitationPosition(float position);

    /** 设置拾音位置（0.0~1.0）。模拟麦克风在共振体表面的不同位置。 */
    void setListeningPosition(float position);

    /** Grid 膜的激励点 Y（0..1）；X 复用 Excitation Pos。仅 Grid 子模式。 */
    void setMembraneHitY(float y);

    // 音阶集成（复用 ScaleQuantizer）
    // 0=Free, 1=Scale（只锁定基频），2=Scale All（每个模态独立吸附）
    void setScaleMode(int mode);
    void setScaleRoot(int root);
    void setScaleType(int type);

    /** 设置子模式（0=Modal, 1=Sympathetic, 2=Inharmonic） */
    void setSubMode(int mode);

    /** 设置 Pipe 模式（极性反转，封闭管共振，仅 String 子模式有效） */
    void setPipeMode(bool enabled);

    /**
     * 将当前实际共鸣频率发布给知情抑制器。这里只暴露只读状态，
     * 不改变旧 ModalSynth 的声音结构，也不在音频线程分配内存。
     */
    SubMode getSubMode() const noexcept { return currentSubMode; }
    int getPublishedResonanceCount() const noexcept;
    float getPublishedResonanceFrequencyHz(int index) const noexcept;

    // ========================================================================
    // Spec D Round 5 增强接口
    // ========================================================================

    /** Issue 4: 设置 velocity → brightness 映射量（0~1） */
    void setVelocityToBrightness(float amount);

    /** Issue 5: 设置内置激励器开关 */
    void setExciterEnabled(bool enabled);

    /** 设置 exciter MIDI 音高跟踪 */
    void setExciterMidiPitch(bool enabled);

    /** Issue 8: 设置谐波增强量（0~1） */
    void setHarmonicEnhance(float amount);

    /** Issue 9: 设置激励滤波器模式（0=Off, 1=LP, 2=BP, 3=HP） */
    void setExcitationFilterMode(int mode);
    /** Issue 9: 设置激励滤波器截止频率（Hz） */
    void setExcitationFilterCutoff(float cutoffHz);
    /** Round 7 Issue 5: 设置 high shelf gain（dB，仅 mode=HighShelf 生效） */
    void setExcShelfGain(float gainDB);

    /** Issue 10: 设置 Freeze 状态 */
    void setFreeze(bool freeze);

    /**
     * Hertz 物理锤混合（0 = 旧纯脉冲，1 = 纯物理锤接触力）。
     * note-on 发射质量块（力度→初速），接触力 = K·compression^1.3，
     * 分离后激励结束——自然的力度→亮度映射（硬锤短促亮、软锤长推暗）。
     */
    void setHammer(float blend);
    /** 锤硬度（0..1 → Hertz 刚度 K） */
    void setHammerHardness(float hardness);

    /** Clear held MIDI pitch and the internal exciter on host/preset reset.
        Filter/delay history is still cleared separately by reset(). */
    void resetMidiState() noexcept;

private:
    static constexpr int MAX_MODES = 32;      // 绝对上限，用于预分配（0.6.4 起 Modes 参数上限同步 32，省 CPU）
    static constexpr int PRESET_MODES = 32;    // 预设数据中定义的模态数量（0.6.4 起解析延拓到 32 项）
    static constexpr int NUM_CHANNELS = 2;

    // ========================================================================
    // 单个模态的内部状态
    // ========================================================================
    struct Mode
    {
        // 参数值——线程安全说明：与 Resochord::CombFilter 相同。
        // 所有读写都在音频线程的 processBlock() 内顺序执行。
        float frequency = 440.0f;  // 实际共振频率 Hz
        float q = 100.0f;          // 品质因数
        float amplitude = 1.0f;    // 输出增益（线性）

        // Biquad 系数（归一化后，即已除以 a0）
        float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;

        // Direct Form II Transposed 状态变量（每通道独立）
        std::array<float, NUM_CHANNELS> s1 = {0.0f, 0.0f};
        std::array<float, NUM_CHANNELS> s2 = {0.0f, 0.0f};

        // 拾音位置增益（输出端，独立于 amplitude 输入端）
        float listenGain = 1.0f;
        // Spec G Issue 5: 平滑后的拾音增益（per-sample 指数平滑，消除 click）
        float smoothedListenGain = 1.0f;
    };

    // ========================================================================
    // String 子模式的内部 DSP 结构（Sympathetic / Inharmonic 共用核心）
    // ========================================================================

    static constexpr int MAX_STRINGS = 7;
    static constexpr int STRING_DELAY_SIZE = 4096;

    /** 延迟线（带 Hermite 4 点插值） */
    struct DelayLine
    {
        std::array<std::vector<float>, NUM_CHANNELS> buffer;
        std::array<int, NUM_CHANNELS> writeIndex = {0, 0};

        void init(int size)
        {
            for (int ch = 0; ch < NUM_CHANNELS; ++ch)
            {
                buffer[ch].assign(size, 0.0f);
                writeIndex[ch] = 0;
            }
        }

        void reset()
        {
            for (int ch = 0; ch < NUM_CHANNELS; ++ch)
            {
                std::fill(buffer[ch].begin(), buffer[ch].end(), 0.0f);
                writeIndex[ch] = 0;
            }
        }

        void write(int channel, float sample)
        {
            const int sz = static_cast<int>(buffer[channel].size());
            buffer[channel][writeIndex[channel]] = sample;
            writeIndex[channel] = (writeIndex[channel] + 1) % sz;
        }

        float readHermite(int channel, float delaySamples) const;
        float read(int channel, float delaySamples) const;
    };

    /** Allpass 滤波器（用于色散） */
    struct AllpassFilter
    {
        std::array<float, NUM_CHANNELS> state = {0.0f, 0.0f};

        float process(int channel, float input, float gain)
        {
            float output = -gain * input + state[channel];
            state[channel] = input + gain * output;
            return output;
        }

        void reset() { state.fill(0.0f); }
    };

    /** FIR + IIR 混合阻尼滤波器 */
    struct DampingFilter
    {
        float dampingCoeff = 0.5f;
        float brightness = 0.5f;
        std::array<float, NUM_CHANNELS> prevInput = {0.0f, 0.0f};

        float iirFreq = 0.25f;
        std::array<float, NUM_CHANNELS> iirLP = {0.0f, 0.0f};

        float process(int channel, float input);
        void configure(float dampCoeff, float bright, float cutoffNorm);
        void reset();
    };

    /** 单根弦的完整状态 */
    struct StringVoice
    {
        DelayLine delayLine;
        DampingFilter damping;
        AllpassFilter stretchAP;
        float frequency = 220.0f;
        float delay = 100.0f;
        std::array<float, NUM_CHANNELS> curvedBridge {};
        std::array<float, NUM_CHANNELS> dispersionNoise {};
        std::array<float, NUM_CHANNELS> dcBlockX = {0.0f, 0.0f};
        std::array<float, NUM_CHANNELS> dcBlockY = {0.0f, 0.0f};
        std::array<float, NUM_CHANNELS> outSample = {0.0f, 0.0f};

        void init(int delaySize);
        void reset();
    };

    std::array<StringVoice, MAX_STRINGS> strings;
    int activeStrings = 1;

    // ========================================================================
    // 形状预设数据结构（频率比分布）
    // ========================================================================
    struct ShapePreset
    {
        const char* name;
        std::array<float, PRESET_MODES> freqRatios;    // 频率比（相对于基频）
    };

    static const std::array<ShapePreset, NUM_SHAPES> shapePresets;

    // ========================================================================
    // 材质预设数据结构（衰减/振幅特性）
    // ========================================================================
    struct MaterialPreset
    {
        const char* name;
        std::array<float, PRESET_MODES> decayRatios;    // 衰减比（相对于全局 decay）
        std::array<float, PRESET_MODES> amplitudes;     // 振幅（线性增益）
    };

    static const std::array<MaterialPreset, NUM_MATERIALS> materialPresets;

    // ========================================================================
    // 当前状态
    // ========================================================================
    std::vector<Mode> modes;                 // 动态大小，prepare() 中预分配到 MAX_MODES
    int activeModes = 16;
    // D3: 连续 shape / material 参数（0.0 ~ NUM_*-1，DSP 内在相邻预设间插值）
    float shapeParam = 0.0f;
    float materialParam = 0.0f;
    float baseFrequency = 220.0f;
    float globalDecay = 1.0f;
    float brightnessParam = 0.7f;
    float spreadParam = 1.0f;
    float dryWet = 0.5f;
    // Biquad 高 Q 带通的有效增益远低于 SVF，需要更高的输出增益补偿。
    // Rings 的 1.4 是为 SVF 校准的。8.0 是基于增益链路推算的初始值，
    // 可能需要根据听感微调（limiter 防止过载，所以偏高比偏低安全）。
    float outputGain = 12.0f;
    float excitationPosition = 0.5f;  // 激励位置（0.0~1.0）
    float listeningPosition = 0.5f;   // 拾音位置（0.0~1.0）
    float inharmonicity = 0.0f;      // 微失谐量（0.0~1.0），三次方映射到 0~1200 cents
    float tensionParam = 0.0f;       // 0.6.5 模态域非线性：包络→全体模态频率上移量（0~1）
    float tensionEnv = 0.0f;         // Input-drive envelope, per sample, not internal modal energy.
    float tensionAttack_ = 0.0f, tensionRelease_ = 0.0f;
    int tensionControlPhase_ = 0;
    bool sampleAccurateTransient_ = false;
    bool experimentalMaterialLoss_ = false;
    int experimentalQuantizedModes_ = 512;
    float transientSampleDecay_ = 1.0f, transientPeakDecay_ = 1.0f;
    float modalTensionShift = 1.0f;  // 当前块级频率乘子（1.0 = 无偏移）
    float stretchParam = 0.25f;      // Rings structure（0.25 = lut_stiffness 零点 = 谐波级数）
    float stereoWidth = 0.0f;        // 奇偶模态分离（0 = mono）
    float decayEnvAmount = 0.3f;     // 衰减包络量（0.0~1.0）
    float previousPeak = 0.0f;       // 瞬态检测：上一块峰值记忆
    float transientEnvelope = 0.0f;  // 瞬态包络值（0.0~1.0）
    float transientDecayRate = 0.95f;// 包络衰减速率（每块）
    std::vector<float> detuneOffsets; // 每个模态的随机偏移量（-1.0~+1.0）
    // Per-instance deterministic noise source.  A function-static Random is
    // mutable shared state and races when multiple plug-in instances process
    // on different host audio threads.
    std::array<juce::Random, NUM_CHANNELS> inharmonicRng {{juce::Random(123),juce::Random(456)}};
    int scaleMode = 0;  // 0=Free, 1=Scale, 2=Scale All, 3=MIDI
    SubMode currentSubMode = SubMode::Modal;
    bool pipeMode = false;  // 极性反转（仅 String 子模式）

    // MIDI 模式频率记忆
    float midiBaseFreq = 0.0f;   // 最后一个 MIDI 音符的频率
    bool midiFreqActive = false;  // 是否已接收到 MIDI 音符
    int midiRoot_ = 0;

    // ========================================================================
    // Spec D Round 5 状态变量
    // ========================================================================
    // Issue 4: Velocity
    float currentVelocity = 1.0f;
    float velocityToBrightness = 0.0f;

    // Issue 5: Internal Exciter（Spec G Issue 3: 改为纯脉冲激励）
    bool exciterEnabled = false;
    bool exciterMidiPitch = false;
    float exciterPhase = 0.0f;
    float exciterAmplitude = 0.0f;
    float exciterDecayRate = 0.999f;
    float exciterSinePhase = 0.0f;

    // Issue 8: Harmonic Enhancer
    float harmonicEnhance = 0.0f;

    // Issue 9: Excitation Filter（多类型 SVF）
    int excitationFilterMode = 0;  // 0=Off, 1=LP, 2=HP, 3=BP, 4=Comb, 5=Formant
    float excitationFilterCutoff = 5000.0f;

    // Round 7 Issue 5: High Shelf 独立 gain（仅 mode=6 时生效）
    float excShelfGainDB = 0.0f;  // 0~36 dB

    // SVF 状态（LP/HP/BP 共用）
    struct SVFState { float ic1eq = 0.0f; float ic2eq = 0.0f; };
    std::array<SVFState, NUM_CHANNELS> excSVF;

    // Comb Filter 状态
    static constexpr int EXC_COMB_SIZE = 2048;
    std::array<std::vector<float>, NUM_CHANNELS> excCombBuffer;
    std::array<int, NUM_CHANNELS> excCombWritePos = {0, 0};
    float excCombFeedback = 0.8f;

    // Formant Filter 状态（两个 SVF 串联）
    std::array<SVFState, NUM_CHANNELS> excFormantSVF1;
    std::array<SVFState, NUM_CHANNELS> excFormantSVF2;

    // Issue 10: Freeze
    bool frozen = false;

    // 0.6.0: Hertz 物理锤状态（单激励器，无 per-voice 分配）
    float hammerBlend = 0.0f;
    float hammerHardness = 0.5f;
    float hammerX = 0.0f;
    float hammerV = 0.0f;
    bool hammerContact = false;

    // Round 7 Issue 4: 保存激励滤波器处理前的原始输入，供 dry/wet 混合使用
    // 否则 dryWet=0 时 dry 信号也会被 exc filter 染色
    juce::AudioBuffer<float> dryBuffer;

    // ========================================================================
    // 0.6.1: 2D FDTD 圆形膜（Grid 子模式）
    // 离散波动方程：u_next = g·(2u − u_prev + λ²·Σneighbors − 4λ²·u)
    // Nominal frequency uses the historical square-grid approximation; actual
    // masked-circle eigenfrequencies are measured against the discrete operator.
    // High notes use 1..4 substeps; nonlinear Jacobian enters the CFL budget.
    // ========================================================================
    static constexpr int kGridN = 20;
    static constexpr int kGridCells = kGridN * kGridN;
    static constexpr int kGridZeroSlot = kGridCells;  // 恒 0 哨兵（Dirichlet 边界）
    std::array<float, kGridCells + 1> gridU {};
    std::array<float, kGridCells + 1> gridUp {};
    // The two arrays own storage; only their current/previous roles alternate.
    // An index avoids self-referential pointers when the engine is constructed
    // or moved. Tests inspect the semantic field through these accessors.
    bool gridCurrentIsU = true;
    auto& gridDisplacement() noexcept { return gridCurrentIsU ? gridU : gridUp; }
    auto& gridPrevious() noexcept { return gridCurrentIsU ? gridUp : gridU; }
    std::array<uint8_t, kGridCells> gridMask {};
    // Prepared once in ascending cell order. Inactive storage stays zero in
    // both banks, so audio work visits the same 300 physical nodes directly.
    std::array<int, kGridCells> gridActiveCells {};
    int gridActiveCount = 0;
    std::array<std::array<int, 4>, kGridCells> gridNeighbors {};
    std::array<uint8_t, kGridCells> gridNeighborCount {};
    float gridF1 = 233.0f;            // 当前发布基频（供抑制器）
    float membraneHitY = 0.5f;
    float gridTensionEnv = 0.0f;      // 平滑的网格能量（非线性张力调制源）

    ScaleQuantizer quantizer;

    // Listen position 平滑系数（采样率自适应，~50ms 过渡）
    float listenSmoothCoeff = 0.001f;

    // 标记是否需要重新计算系数
    bool coeffsDirty = true;

    // ========================================================================
    // 内部方法
    // ========================================================================

    /** Modal 子模式处理（原有逻辑） */
    void processModal(juce::AudioBuffer<float>& buffer, int numChannels, int numSamples);
    /** Strings 子模式处理（0.6.21：色散主弦 + 共鸣弦组合并） */
    void processStrings(juce::AudioBuffer<float>& buffer, int numChannels, int numSamples);
    /** 0.6.1: Grid 子模式——2D FDTD 圆形膜 */
    void processGrid(juce::AudioBuffer<float>& buffer, int numChannels, int numSamples);
    void initialiseGrid();

    /** R9.1 Issue 1: 谐波饱和提升为成员函数，让三个子模式共享同一实装。 */
    float applyHarmonicEnhance(float wet, float drive, float normalisation) const;

    /** 重新计算所有激活模态的频率/Q/系数 */
    void recalculateCoefficients();

    /** 重新计算单个模态的 biquad 系数 */
    void recalculateMode(Mode& mode);

    /** 处理单个采样点通过单个模态（DFII-T） */
    float processSample(Mode& mode, int channel, float input);

    /** 获取第 i 个模态的频率比（来自 ShapePreset，超出 PRESET_MODES 时线性外推） */
    float getFreqRatio(const ShapePreset& shape, int i) const;

    /** 获取第 i 个模态的衰减比（来自 MaterialPreset，超出时渐减外推） */
    float getDecayRatio(const MaterialPreset& material, int i) const;

    /** 获取第 i 个模态的预设振幅（来自 MaterialPreset，超出时渐减外推） */
    float getPresetAmplitude(const MaterialPreset& material, int i) const;
    friend struct ResonatorMaturityAccess;
};
