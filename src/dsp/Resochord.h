#pragma once

#include "EffectProcessor.h"
#include "ScaleQuantizer.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

/**
 * Resochord — 可变数量（1~6组）并联 feedback comb filter 共振器
 *
 * 核心公式：
 *   y[n] = x[n] + g * LPF( y[n - D] )
 *   D = sampleRate / frequency
 *   g = feedback (0.0 ~ 0.99)
 *   LPF = 一阶 IIR 低通（阻尼滤波器）
 *
 * 支持交叉反馈、MIDI 驱动、音阶量化/和弦构建。
 */
class Resochord : public EffectProcessor
{
public:
    enum class CombMode
    {
        Harmonic = 0,
        Negative,
        Dispersion,
        NumModes
    };

    enum class ScaleMode
    {
        Free = 0,
        Scale,
        Chord,
        MIDI,      // 多音符独立分配 + 音阶量化
        MIDIAll    // Resochord 中行为同 MIDI（保留扩展）
    };

    static constexpr int MAX_COMBS = 6;
    static constexpr int DEFAULT_COMBS = 3;

    Resochord();
    ~Resochord() override = default;

    void prepare(double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process(juce::AudioBuffer<float>& buffer,
                 juce::MidiBuffer& midiMessages,
                 const juce::AudioBuffer<float>* sidechainBuffer = nullptr) override;
    void processInput(juce::AudioBuffer<float>&, const juce::MidiBuffer&, int midiOffset,
                      bool useLegacyMidiRetuning);
    int getLatencySamples() const override { return 0; }
    /**
     * Nominal tail length for host bounce sizing: the loudest calibrated T60
     * among enabled strings, with headroom for the Shimmer bloom, bounded at
     * 120 s so offline renders stay finite. 0 when no string is enabled.
     */
    float getTailTimeSeconds() const noexcept;

    // ========================================================================
    // 参数设置接口
    // ========================================================================
    void setCombFrequency(int combIndex, float freqHz);
    void setCombFeedback(int combIndex, float feedback);
    /**
     * Set an explicit -60 dB decay time for one comb.
     *
     * The legacy setCombFeedback() API remains available for APVTS/preset
     * compatibility.  Its 0..0.99 coefficient is converted to an equivalent
     * T60 at the pitch where that value is first applied; subsequent pitch
     * changes then keep that decay time instead of changing the decay in
     * cycles.
     */
    void setCombDecayTime(int combIndex, float t60Seconds);
    void setCombDamping(int combIndex, float dampingHz);
    void setCombLevel(int combIndex, float level);
    void setCrossFeedback(float amount);
    /**
     * Softness — Plasmonic-style soft voice, derived from RHI-RE-001
     * SPEC-01. The excitation blends toward the damping-linked High-Shelf
     * (2.4576 kHz, 3+12·sqrt(d) dB) and its input compensation
     * (1−0.99·sqrt(d))^0.3·0.8+0.2; the loop deposit and output saturation
     * relax toward linear; the Buzz nonlinear saturation excess is removed
     * while its linear moving-pickup sidebands are preserved; and the even-tail
     * normalisation deepens toward Plasmonic's always-on 2/(1+L). Every
     * stage crossfades, so 0 is the bit-exact legacy voice.
     */
    void setSoftness(float amount) noexcept;
    void setOutputPosition(float position) noexcept;
    // Optional string detail. Zero/off preserves the existing comb topology.
    // Air acts on external excitation; Buzz colours only the feedback pickup.
    void setExciteAir(float amount) noexcept;
    void setStringLoop(bool enabled) noexcept;
    void setBuzz(float amount) noexcept;
    // Output-side per-string level normalisation (Plasmonic "always even"
    // chorus): a 5/150 ms follower on each string's loop level raises its
    // output gain up to 2/(1+|loop|) (+6 dB for decayed strings). Amount
    // blends that gain in; 0 is the exact legacy output.
    void setEvenLevel(float amount) noexcept;
    // Shimmer — beyond-Plasmonic HF character bundle: an extra sparkle shelf
    // above the Air band (damping-linked, like the Air shelf but higher),
    // stereo-decorrelated Buzz sidebands (right-channel pickup phase offset,
    // strengthened in 0.6.24), and a stronger level-linked feedback Swell.
    // 0 is the exact legacy output.
    void setShimmer(float amount) noexcept;
    // Chord voicing tables decoded from the Plasmonic Sympathetic design
    // (RHI-RE-001): 19 fixed voicings with baked micro-detune (0.001–0.026
    // semitone offsets, stretched harmonics). Index 0 keeps the legacy
    // chord-interval steps; 1..19 select a table. Effective in Chord mode.
    void setChordTable(int tableIndex) noexcept;
    // Structured per-string detune: depth 0..1 scaled by the decoded
    // per-string sensitivity array (0, -0.618, -0.236, +0.855, +0.473,
    // -0.910 semitones) so strings move in opposite directions — the beating
    // "alive chord" substrate. Applies in every tuning mode.
    void setStringDetuneSensitivity(float depth) noexcept;
    // Output Guard: soft-knee limiter on the summed wet path. Unity below
    // -1 dBFS, tanh knee above — Strike/Buzz transients never exceed full
    // scale. Off (default) is bit-exact legacy; engage for dense chords.
    void setOutputGuard(bool enabled) noexcept;
    // Bow follows external input and softly sustains the filtered string read.
    // Its independent release stops adding energy without muting the natural
    // string decay. Pressure smoothly changes friction drive and force ceiling;
    // no fixed-velocity autonomous source or hard stick/slip switch is used.
    void setBow(float amount) noexcept;
    void setBowPressure(float pressure) noexcept;
    void setDryWet(float mix);
    void setCombMode(CombMode mode) noexcept;
    void setModelPosition(float position, bool classicDispersion = false, bool coupledStrings = false) noexcept;
    void skipModelMorph(int samples) noexcept;
    // Negative feedback resonates at half the loop frequency. The new product
    // doubles that frequency after quantisation; legacy DSP clients opt out.
    void setNegativePitchCompensation(bool enabled) noexcept { negativePitchCompensation = enabled; }
    // Offline candidate only: no parameter, preset or default-path admission.
    void setExperimentalPickupLimit(bool enabled) noexcept { experimentalPickupLimit_ = enabled; }
    CombMode getCombMode() const noexcept { return combMode; }

    /**
     * Convert the former six-choice state layout to the product three-choice
     * layout. Use once while migrating APVTS state:
     * old 0/1/2/3/4/5 -> new 0/1/0/2/2/2.
     */
    static CombMode migrateLegacyCombModeIndex(int legacyIndex) noexcept;
    void setStrike(float amount) { strikeAmount = std::isfinite(amount) ? std::clamp(amount, 0.0f, 1.0f) : 0.0f; }
    void setChordFollowsStringFrequency(bool enabled) noexcept { chordFollowsStringFrequency = enabled; }

    /** 设置活跃 comb 数量（1~6） */
    void setActiveCombCount(int count);

    /** 设置某组 comb 的开关 */
    void setCombEnabled(int combIndex, bool enabled);
    float getCombFrequencyHz(int combIndex) const noexcept;
    bool isCombEnabled(int combIndex) const noexcept;
    int getActiveCombCount() const noexcept { return activeCombCount; }
    /** Audio thread only: peak |loop read| of a string since the previous call (UI energy meter). */
    float takeCombPeak(int combIndex) noexcept
    {
        if (combIndex < 0 || combIndex >= MAX_COMBS) return 0.0f;
        const float peak = combs[static_cast<size_t>(combIndex)].uiPeak;
        combs[static_cast<size_t>(combIndex)].uiPeak = 0.0f;
        return peak;
    }

    // ========================================================================
    // 音阶/调式系统
    // ========================================================================
    void setScaleMode(ScaleMode mode);
    void setScaleRoot(int rootNote);
    void setScaleType(ScaleQuantizer::ScaleType type);
    void setChordInterval(int combIndex, int steps);
    void setDetune(int combIndex, float cents);
    void setBaseOctave(int octave);

    /** 设置 Link 开关（仅覆盖 feedback/damping，各弦 level 保持独立） */
    void setLinkEnabled(bool enabled);

    /** 设置反馈路径频谱倾斜（-1.0 暗 ~ 0.0 平坦 ~ +1.0 亮） */
    void setFeedbackTilt(float tilt);
    void setCombSpread(float spread);

    /** 重置 MIDI 模式状态（切换 ScaleMode 时调用） */
    void resetMidiState();

    // 保持旧接口兼容
    void setChordInterval2(int steps) { setChordInterval(1, steps); }
    void setChordInterval3(int steps) { setChordInterval(2, steps); }

    // ========================================================================
    // MIDI 音高控制
    // ========================================================================
    void handleMidiNote(int noteNumber, int combIndex);

private:
    static constexpr int NUM_CHANNELS = 2;
    static constexpr float MIN_SUPPORTED_FREQUENCY_HZ = 20.0f;
    // Lagrange3 reads i-1 through i+2.  Four guard samples keep the longest
    // requested delay away from the write head at every supported sample rate.
    static constexpr int INTERPOLATION_MARGIN_SAMPLES = 4;
    static constexpr float SMALL_PITCH_CHANGE_SEMITONES = 0.75f;
    static constexpr float PITCH_SMOOTHING_SECONDS = 0.010f;
    static constexpr float PITCH_CROSSFADE_SECONDS = 0.012f;
    static constexpr float MAX_FEEDBACK_GAIN = 0.9995f;
    // Plasmonic's Sympathetic defaults its sliding-pickup sine 12 semitones
    // above the string fundamental (per-string state +176 = 12.0), i.e. the
    // LFO runs at 2*f0 and the correlated sidebands land an octave apart.
    static constexpr double kBuzzTransposition = 2.0;

    struct CombFilter
    {
        // baseFrequency is the persistent user/MIDI value.  It is never
        // overwritten by scale quantisation or detune.  effectiveFrequency is
        // rebuilt from the base value at block boundaries.
        float baseFrequency = 440.0f;
        float effectiveFrequency = 440.0f;

        // Compatibility control plus its calibrated, pitch-independent decay
        // target.  feedbackGain is the per-round-trip coefficient calculated
        // from the current delay and targetT60Seconds.
        float feedbackControl = 0.8f;
        float targetT60Seconds = 0.0f;
        float feedbackGain = 0.8f;
        bool feedbackCalibrationValid = false;
        bool usesExplicitT60 = false;
        float dampingFreq = 8000.0f;
        float level = 1.0f;
        bool enabled = true;

        std::array<std::vector<float>, NUM_CHANNELS> delayBuffer;
        // The loop buffer is softly bounded for stability, while the pickup
        // history retains the pre-output-stage signal.  Keeping the two views
        // separate makes position 0 reproduce the legacy output exactly.
        std::array<std::vector<float>, NUM_CHANNELS> pickupBuffer;
        std::array<std::vector<float>, NUM_CHANNELS> companionBuffer;
        std::array<int, NUM_CHANNELS> companionHistory {};
        std::array<float, NUM_CHANNELS> companionDamping {};
        std::uint64_t companionGeneration = 0;
        std::array<int, NUM_CHANNELS> writeIndex = {0, 0};
        std::array<int, NUM_CHANNELS> pickupWriteIndex {};
        std::array<float, NUM_CHANNELS> lpfState = {0.0f, 0.0f};
        std::array<float, NUM_CHANNELS> dispersionState = {0.0f, 0.0f};
        std::array<std::vector<float>, NUM_CHANNELS> resonanceHistory;
        std::array<float, NUM_CHANNELS> crossFeedbackOutput {};
        std::array<std::array<float, NUM_CHANNELS>, 2> buzzSourceLowpass {}, buzzColourLowpass {}, buzzCarrierLowpass {};
        struct AllpassTap
        {
            int integerDelay = 4;
            float coefficient = 0.0f;
            std::array<float, NUM_CHANNELS> previousInput {};
            std::array<float, NUM_CHANNELS> previousOutput {};
        };
        // Independent histories for the two pitch-crossfade heads.
        std::array<AllpassTap, 2> stringTap;
        std::array<float, NUM_CHANNELS> stringLowpassState {};
        std::array<float, NUM_CHANNELS> stringDcState {};
        std::array<float, NUM_CHANNELS> airState {};
        std::array<float, NUM_CHANNELS> buzzEnvelope {};
        // Follower of the raw |loop read| for Even Level (2/(1+L) output gain).
        std::array<float, NUM_CHANNELS> evenState {};
        // UI metering only: peak |loop read| since the last takeCombPeak(). Never read by DSP.
        float uiPeak = 0.0f;
        // Shimmer sparkle shelf (per-channel TPT state) and its smoothed gain;
        // the right-channel Buzz pickup phase offset decorrelates the sidebands.
        std::array<float, NUM_CHANNELS> sparkleState {};
        float sparkleGain = 1.0f, targetSparkleGain = 1.0f;
        double buzzPhaseOffset = 0.0f;
        std::array<std::array<float, NUM_CHANNELS>, 2> bowFrictionLowpass {};
        float stringLowpassG = 0.0f;
        float airGain = 1.0f, targetAirGain = 1.0f;
        float airCompensation = 1.0f, targetAirCompensation = 1.0f;
        float radiance = 0.0f;
        float outputDrive = 1.0f, outputNormalisation = std::tanh(1.0f);
        // Cached per-sample hot-path constants (rebuilt by coefficient updates).
        float loopDrive = 0.8f;
        double buzzPhaseIncrement = 0.0;
        float cachedIncrementDelay = -1.0f;
        float cachedFeedbackPeriod = -1.0f;
        float cachedFeedbackT60 = -1.0f;
        float cachedDampingFrequency = -1.0f;
        float morphPeriod = 0.0f;
        float morphDispersion = -1.0f;
        float morphClassicMix = 0.0f;
        float morphCoupledMix = 0.0f;
        float morphCoefficient = 0.0f;
        float morphRotation = 1.0f;
        float morphDelayAdvance = 0.0f;
        float morphDelayStep = 0.0f;
        float morphDelayTarget = 0.0f;
        float morphLossCorrection = 1.0f;
        float morphLossStep = 0.0f;
        float morphLossTarget = 1.0f;
        bool secondTapPrimed = false;
        // Both channels share one Buzz sine evaluation per sample when their
        // phases agree (Shimmer off): channel 0 fills, channel 1 reuses.
        float motionCache = 0.0f;
        double motionCachePhase = -1.0;
        bool motionCacheValid = false;
        bool stringCoefficientsValid = false;
        float cachedDamping = 0.0f, cachedRate = 0.0f, cachedAir = 0.0f,
            cachedShimmer = 0.0f, cachedPeriod = 0.0f, cachedSoftness = 0.0f;
        // Extra loop gain that repays the TPT lowpass + DC blocker loss at the
        // fundamental, so the calibrated T60 holds with String Loop engaged.
        // Blended by the loop mix in processCombSample and clamped there.
        float loopGainBoost = 0.0f;
        double buzzPhase = 0.0;

        // Pitch transition state.  Small moves glide in log-frequency; large
        // note changes read two already-allocated taps and crossfade them.
        float delaySamples = 100.0f;
        float smoothedLogFrequency = 0.0f;
        float targetLogFrequency = 0.0f;
        float crossfadeFromDelaySamples = 100.0f;
        float crossfadeToDelaySamples = 100.0f;
        float pitchCrossfadeMix = 1.0f;
        bool pitchCrossfadeActive = false;
        bool pitchStateInitialised = false;
        bool pitchMoving = false;
        bool pitchSmoothingCacheValid = false;

        float outputPosition = 0.0f;
        float targetOutputPosition = 0.0f;

        // Round 8 Issue 3: tilt 已搬到输出路径，反馈回路不再有 tilt 状态
    };

    std::array<CombFilter, MAX_COMBS> combs;
    int activeCombCount = DEFAULT_COMBS;

    // 全局参数
    float crossFeedback = 0.0f;
    float dryWet = 0.5f;
    float feedbackTilt = 0.0f;           // -1 暗 ~ 0 平坦 ~ +1 亮
    float combSpread = 0.0f;             // 0–1 comb 立体声分布宽度
    float exciteAir = 0.0f, buzz = 0.0f;
    float evenLevel = 0.0f;
    float shimmer = 0.0f;
    float softness = 0.0f;
    float bow = 0.0f, bowPressure = 0.5f;
    bool stringLoop = false;
    bool outputGuard = false;
    juce::SmoothedValue<float> stringLoopMix {0.0f}, buzzMix {0.0f}, evenMix {0.0f},
        shimmerMix {0.0f}, guardMix {0.0f}, bowMix {0.0f}, bowPressureMix {0.5f},
        strikeMix {0.0f}, softnessMix {0.0f};
    float currentStringLoopMix = 0.0f, currentBuzz = 0.0f, currentEvenLevel = 0.0f,
        currentShimmer = 0.0f, currentGuardMix = 0.0f, currentBow = 0.0f;
    // Per-sample Softness crossfade: currentSoftMix is the knob (0=legacy
    // voice), 1−currentSoftMix weights every retained saturation stage.
    float currentSoftMix = 0.0f;
    // Even-tail blend hoisted once per sample (currentEvenLevel deepened by
    // Softness toward Plasmonic's always-on normaliser).
    float currentEvenMixValue = 0.0f;
    bool strikeActive = false;
    float currentBowPressure = 0.5f;
    float airShelfG = 0.0f, stringDcG = 0.0f;
    float sparkleShelfG = 0.0f;
    float detailSmoothingCoeff = 1.0f, buzzAttackCoeff = 1.0f, buzzReleaseCoeff = 1.0f;
    float buzzHighpassG = 0.0f;
    float bowInputEnvelope = 0.0f, bowActivity = 0.0f;
    float bowInputAttackCoeff = 1.0f, bowInputReleaseCoeff = 1.0f;
    float bowRiseCoeff = 1.0f, bowFadeCoeff = 1.0f, bowFrictionG = 0.0f;

    CombMode combMode = CombMode::Harmonic;
    bool continuousModel = false;
    juce::SmoothedValue<float> modelPosition { 0.0f };
    juce::SmoothedValue<float> classicDispersionMix { 0.0f };
    juce::SmoothedValue<float> coupledStringsMix { 0.0f };
    std::uint64_t coupledGeneration = 0;
    float coupledAmount = 0.0f, bridgeThrough = 1.0f, bridgeAcross = 0.0f;
    float companionLowpassG = 0.0f, companionDampingDelay = 0.0f;
    float negativeAmount = 0.0f;
    float dispersionAmount = 0.0f;
    int modelControlPhase = 0;
    bool modelCoefficientsMoving = false;
    bool negativePitchCompensation = false;
    bool experimentalPickupLimit_ = false;
    float strikeAmount = 0.0f;
    bool chordFollowsStringFrequency = false;
    float currentStrike = 0.0f, strikeFastCoeff = 1.0f, strikeSlowCoeff = 1.0f, strikePeakDecay = 1.0f;
    float strikeHighpassG = 0.0f, strikeLowpassG = 0.0f;
    int strikeBurstSamples = 2, strikeRetriggerSamples = 1;
    std::array<std::array<float, NUM_CHANNELS>, 2> strikeFastEnergy {}, strikeNoiseHighpass {}, strikeNoiseLowpass {};
    std::array<float, NUM_CHANNELS> strikeSlowEnergy {}, strikeValleyEnergy {}, strikeInputPeak {}, strikeBurstPeak {};
    std::array<int, NUM_CHANNELS> strikeBurstRemaining {}, strikeCooldown {};
    std::array<bool, NUM_CHANNELS> strikeArmed {true, true};
    juce::Random strikeRng {123};

    struct PanCoeffs { float left = 1.0f; float right = 1.0f; };
    std::array<PanCoeffs, MAX_COMBS> combPan;
    bool combPanValid = false;
    void updateCombPanCoeffs();

    // 交叉反馈：每通道每组 comb 的上一个采样输出值
    std::array<std::array<float, MAX_COMBS>, NUM_CHANNELS> lastCombOutput = {};

    // 交叉反馈 DC blocker 状态 (per channel, per comb)
    std::array<std::array<float, MAX_COMBS>, NUM_CHANNELS> xfeedDCState = {};
    std::array<std::array<float, MAX_COMBS>, NUM_CHANNELS> xfeedDCPrev = {};

    // 内部处理方法
    template <bool fullStringLoop, bool linearSoftness>
    float processCombSample(CombFilter& comb, int combIdx, int channel,
                            float inputSample, float strikeExcitation, float dampCoeff,
                            float externalExcitation, float shapedExcitation);
    static float tptLowpass(float input, float coefficient, float& state) noexcept;
    float shapeExcitation(CombFilter& comb, int channel, float input) noexcept;
    void updateStringCoefficients(int combIndex);
    void advanceModelMorph(bool snap = false) noexcept;
    void updateStringDelay(CombFilter& comb);
    float readStringDelay(CombFilter& comb, int channel) noexcept;
    float readDelayLagrange3(const std::vector<float>& buffer, float readPos) const;
    float readCombDelay(const CombFilter& comb, int channel, float delayRatio = 1.0f) const;
    float getPitchTransitionDelay(const CombFilter& comb) const;
    float clampDelaySamples(const CombFilter& comb, float delaySamples) const;
    float clampEffectiveFrequency(float frequencyHz) const;
    void setEffectiveFrequencyTarget(CombFilter& comb, float frequencyHz);
    bool advancePitchState(CombFilter& comb);
    void advancePositionState(CombFilter& comb) noexcept;
    void initialisePitchState(CombFilter& comb);
    void calibrateLegacyFeedback(CombFilter& comb);
    void updateFeedbackGain(CombFilter& comb);
    void updateDampingCoefficient(int combIdx);
    void updateDelayLength(CombFilter& comb);

    float pitchSmoothingCoeff = 1.0f;
    float pitchCrossfadeIncrement = 1.0f;
    float positionSmoothingCoeff = 1.0f;
    int allocatedDelaySamples = 0;

    // 阻尼滤波器系数缓存
    std::array<float, MAX_COMBS> dampingCoeff = {};

    // Round 8 Issue 3: 输出路径 Tilt EQ —— 一对反向 shelving
    // low shelf (500Hz) 和 high shelf (2000Hz) 串联，只作用于 wet 信号
    // tilt=0  -> 两个 shelf 都是 0dB 直通
    // tilt=+1 -> 低频 -6dB，高频 +6dB（输出更亮）
    // tilt=-1 -> 低频 +6dB，高频 -6dB（输出更暗）
    struct TiltEQState
    {
        std::array<float, NUM_CHANNELS> lowShelfY1  = {0.0f, 0.0f};  // low-shelf 内部一阶 LP 状态
        std::array<float, NUM_CHANNELS> highShelfY1 = {0.0f, 0.0f};  // high-shelf 内部一阶 LP 状态

        // per-block 预计算
        float lowShelfGain  = 1.0f;   // 线性增益（dB -> linear）
        float highShelfGain = 1.0f;
        float lowShelfCoeff  = 0.0f;  // exp(-2π·500 /sr)
        float highShelfCoeff = 0.0f;  // exp(-2π·2000/sr)
    };
    TiltEQState tiltEQ;

    // 音阶/调式系统
    ScaleQuantizer quantizer;
    ScaleMode scaleMode = ScaleMode::Free;
    // chordIntervals[i] = comb(i+1) 相对 comb0 的音程上行步数
    std::array<int, MAX_COMBS - 1> chordIntervals = {2, 4, 5, 6, 0};
    std::array<float, MAX_COMBS> detuneCents = {};
    // Structured detune from the decoded per-string sensitivities (cents),
    // rebuilt by setStringDetuneSensitivity(); summed onto detuneCents.
    std::array<float, MAX_COMBS> sensitivityCents = {};
    float detuneSensitivity = 0.0f;
    int chordTable = 0;
    int baseOctave = 3;
    bool linkEnabled = false;

    // MIDI 模式状态
    std::array<float, MAX_COMBS> midiFreqs = {};    // 各 comb 的 MIDI 频率记忆
    std::array<bool, MAX_COMBS> midiActive = {};    // 各 comb 是否已被 MIDI 激活
    int midiNextComb = 0;                            // round-robin 分配指针

    // MIDI ALL note-on order.  The fixed array retains every held key (not
    // only the six currently voiced keys), so note-off can correctly fall
    // back to an older held note without allocating on the audio thread.
    std::array<int, 128> heldMidiNoteOrder = {};
    int heldMidiNoteCount = 0;

    void applyScaleQuantization();

    // Keeps production state private while allowing the standalone smoke test
    // to verify capacity and non-accumulating pitch semantics exactly.
    friend struct ResochordTestAccess;
};
