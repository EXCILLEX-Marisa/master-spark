#include "Resochord.h"
#include "ResochordModel.h"
#include <cmath>

// ============================================================================
// 和弦声部表（RHI-RE-001 解码，Plasmonic sub_1803A13E0 的 19 个预设）
// 每项 = 各弦相对根音的半音值（float，小数部分即烘焙微失谐）。
// Unison/Octaves/Fifths 内置 0.001–0.026 半音固定偏移（慢拍音"活底色"）；
// MajorTriad 弦3 = 15.92（三度+八度压 80 音分）；Harmonic1/2 = 拉伸泛音列。
// ============================================================================
namespace
{
// Normal delay reads/writes are at most one ring behind the write head.
// Avoid an integer division for this common path, retaining the modulo
// fallback for arbitrary indices. Every returned index is identical to %.
int wrapDelayIndex(int index, int size) noexcept
{
    const int candidate = index < 0 ? index + size : index;
    if (static_cast<unsigned>(candidate) < static_cast<unsigned>(size)) return candidate;
    int wrapped = index % size;
    return wrapped < 0 ? wrapped + size : wrapped;
}

struct ChordTableEntry
{
    const char* name;
    std::array<float, Resochord::MAX_COMBS> semitones;
};

constexpr std::array<ChordTableEntry, 19> kChordTables {{
    {"Unison",          {{0.0f, 0.001f, 0.001f, 0.026f, 0.003f, 0.006f}}},
    {"Fifths",          {{0.0f, 7.001f, 0.001f, 7.026f, 0.003f, 7.006f}}},
    {"Octaves",         {{0.0f, 0.001f, 12.001f, 12.026f, 12.003f, 12.006f}}},
    {"Lydian 13th",     {{0.0f, 4.0f, 7.0f, 11.0f, 14.0f, 18.0f}}},
    {"Major Scale",     {{0.0f, 2.0f, 4.0f, 5.0f, 7.0f, 11.0f}}},
    {"Pentatonic",      {{0.0f, 2.0f, 4.0f, 7.0f, 9.0f, 12.0f}}},
    {"Major Triad",     {{0.0f, 0.0f, 4.0f, 15.92f, 7.0f, 7.0f}}},
    {"Minor Triad",     {{0.0f, 0.0f, 3.0f, 15.0f, 7.0f, 7.0f}}},
    {"Minor 9 6",       {{0.0f, 3.0f, 0.0f, 7.0f, 14.0f, 9.0f}}},
    {"Dominant 13",     {{0.0f, 3.98f, 7.0f, 10.0f, 14.0f, 21.0f}}},
    {"Dominant b9 #11", {{0.0f, 7.0f, 10.0f, 13.0f, 16.0f, 18.0f}}},
    {"Fourth Stack",    {{0.0f, 5.0f, 10.0f, 15.0f, 20.0f, 25.0f}}},
    {"Fifth Stack",     {{0.0f, 7.0f, 14.0f, 21.0f, 16.0f, 23.0f}}},
    {"Tritones",        {{0.0f, 6.0f, 12.0f, 18.0f, 24.0f, 30.0f}}},
    {"Diminished 7",    {{0.0f, 3.0f, 6.0f, 9.0f, 12.0f, 15.0f}}},
    {"Cluster",         {{0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f}}},
    {"Harmonic 1",      {{0.0f, 7.020f, 9.688f, 14.039f, 15.863f, 17.513f}}},
    {"Harmonic 2",      {{7.020f, 8.405f, 9.688f, 10.883f, 12.000f, 13.050f}}},
    {"Guitar",          {{0.0f, 5.0f, 10.0f, 15.0f, 19.0f, 24.0f}}},
}};

// 解码的每弦失谐灵敏度（半音，Plasmonic ctor 默认）：结构化失谐深度，
// 正负交错——有些弦升有些弦降，避免"齐刷刷"的死同度。
constexpr std::array<float, Resochord::MAX_COMBS> kDetuneSensitivities {
    0.0f, -0.618f, -0.236f, 0.855f, 0.473f, -0.910f
};
} // namespace

// ============================================================================
// 鏋勯€犱笌鍒濆鍖?
// ============================================================================

Resochord::Resochord()
{
    // 榛樿 6 缁?comb 棰戠巼锛圕4, E4, G4, B4, D5, F5锛?
    const std::array<float, MAX_COMBS> defaultFrequencies {
        261.63f, 329.63f, 392.00f, 493.88f, 587.33f, 698.46f
    };

    for (int i = 0; i < MAX_COMBS; ++i)
    {
        combs[i].baseFrequency = defaultFrequencies[(size_t) i];
        combs[i].effectiveFrequency = defaultFrequencies[(size_t) i];
        combs[i].enabled = i < DEFAULT_COMBS;
    }
}

namespace
{
// Construct once when the module is loaded, before any audio callback.
const auto saturationTable = []
{
    std::array<float, 4097> values {};
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = std::tanh(static_cast<float>(i) / 512.0f);
    constexpr float boundary = 0.25f;
    constexpr float square = boundary * boundary;
    values[128] = boundary * (1.0f + square * (-1.0f / 3.0f + square * (2.0f / 15.0f)));
    return values;
}();

inline float tableTanh(float value) noexcept
{
    // For small signals the odd Taylor polynomial avoids a dependent table
    // read. Its derivative stays between zero and one on this interval.
    if (std::abs(value) < 0.25f)
    {
        const float square = value * value;
        return value * (1.0f + square * (-1.0f / 3.0f + square * (2.0f / 15.0f)));
    }
    const float position = std::min(4096.0f, std::abs(value) * 512.0f);
    const int index = std::min(static_cast<int>(position), 4095);
    const float y = saturationTable[static_cast<std::size_t>(index)];
    const float slope = saturationTable[static_cast<std::size_t>(index + 1)] - y;
    const float saturated = y + slope * (position - static_cast<float>(index));
    return value < 0.0f ? -saturated : saturated;
}

inline float readCubic(const std::vector<float>& buffer, int relative, float fraction) noexcept
{
    const int size = static_cast<int>(buffer.size());
    const int centre = relative < 0 ? relative + size : relative;
    const float* samples = buffer.data();
    const float x0 = samples[centre];
    if (fraction == 0.0f)
        return x0;

    float xm1, x1, x2;
    // The moving Buzz tap normally reads four contiguous samples. Resolve
    // ring neighbours only for the three centres that touch the boundary.
    if (centre > 0 && centre < size - 2)
    {
        xm1 = samples[centre - 1];
        x1 = samples[centre + 1];
        x2 = samples[centre + 2];
    }
    else
    {
        const int previous = centre > 0 ? centre - 1 : size - 1;
        const int next = centre + 1 < size ? centre + 1 : 0;
        const int nextAgain = next + 1 < size ? next + 1 : 0;
        xm1 = samples[previous];
        x1 = samples[next];
        x2 = samples[nextAgain];
    }
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * fraction + c2) * fraction + c1) * fraction + x0;
}

// Read behind an integer write head without floor() or a large floating
// coordinate. Both heads advance at sample rate, independently of wrapping.
inline float readCubicOffset(const std::vector<float>& buffer, int write, float offset) noexcept
{
    const int whole = static_cast<int>(offset);
    const int ceilOffset = whole + (offset > static_cast<float>(whole) ? 1 : 0);
    return readCubic(buffer, write - ceilOffset, static_cast<float>(ceilOffset) - offset);
}

float smoothModelAmount(float x) noexcept
{
    return x * x * (3.0f - 2.0f * x);
}
}

void Resochord::setModelPosition(float position) noexcept
{
    continuousModel = true;
    modelPosition.setTargetValue(std::isfinite(position) ? std::clamp(position, 0.0f, ms::resochord::lastModel) : 0.0f);
}

void Resochord::skipModelMorph(int samples) noexcept
{
    if (modelPosition.skip(samples) <= 3.0f) coupledAmount = 0.0f;
    modelControlPhase = 0;
}

void Resochord::advanceModelMorph(bool snap) noexcept
{
    const float position = modelPosition.getNextValue();
    const float nextCoupledAmount = smoothModelAmount(std::max(0.0f, position - 3.0f));
    if (nextCoupledAmount != coupledAmount)
    {
        if (coupledAmount == 0.0f) ++coupledGeneration;
        coupledAmount = nextCoupledAmount;
        bridgeAcross = 0.23f * coupledAmount;
        bridgeThrough = std::sqrt(1.0f - bridgeAcross * bridgeAcross);
    }
    negativeAmount = smoothModelAmount(std::max(0.0f, 1.0f - std::abs(position - 1.0f)));
    dispersionAmount = smoothModelAmount(std::max(0.0f, 1.0f - std::abs(position - 2.0f)));
    preparedAmount = smoothModelAmount(std::max(0.0f, 1.0f - std::abs(position - 3.0f)));
    if (modelControlPhase == 0)
    {
        modelCoefficientsMoving = false;
        for (int i = 0; i < activeCombCount; ++i)
        {
            auto& comb = combs[static_cast<std::size_t>(i)];
            comb.morphDelayAdvance = comb.morphDelayTarget;
            comb.morphLossCorrection = comb.morphLossTarget;
            if (dispersionAmount == 0.0f && comb.morphDispersion == 0.0f)
            {
                comb.morphDelayStep = 0.0f;
                comb.morphLossStep = 0.0f;
                continue;
            }
            const float period = getPitchTransitionDelay(comb);
            const float a = std::clamp(0.18f + comb.radiance * 0.45f + feedbackTilt * 0.12f,
                                       0.05f, 0.72f);
            if (comb.morphPeriod == period && comb.morphDispersion == dispersionAmount && comb.morphCoefficient == a)
            {
                comb.morphDelayStep = 0.0f;
                comb.morphLossStep = 0.0f;
                continue;
            }

            comb.morphPeriod = period;
            comb.morphDispersion = dispersionAmount;
            comb.morphCoefficient = a;
            comb.morphRotation = std::sqrt(1.0f - a * a);
            comb.morphDelayTarget = 0.0f;
            comb.morphLossTarget = 1.0f;
            if (dispersionAmount > 0.0f && dispersionAmount < 1.0f)
            {
                // A(z) = (z^-1 - a)/(1 - a*z^-1). Keep the legacy endpoint's
                // phase delay and correct the curvature of the intermediate mix.
                const double omega = juce::MathConstants<double>::twoPi / period;
                const double c = std::cos(omega);
                const double sine = std::sin(omega);
                const double denominator = 1.0 + a * a - 2.0 * a * c;
                const double real = ((1.0 + a * a) * c - 2.0 * a) / denominator;
                const double imag = -(1.0 - a * a) * sine / denominator;
                const double blendReal = 1.0 + dispersionAmount * (real - 1.0);
                const double blendImag = dispersionAmount * imag;
                comb.morphDelayTarget = static_cast<float>(
                    (dispersionAmount * std::atan2(imag, real) - std::atan2(blendImag, blendReal)) / omega);
                const double magnitude = std::hypot(blendReal, blendImag);
                comb.morphLossTarget = static_cast<float>(1.0 / std::max(0.95, magnitude));
            }
            if (snap)
            {
                comb.morphDelayAdvance = comb.morphDelayTarget;
                comb.morphLossCorrection = comb.morphLossTarget;
            }
            comb.morphDelayStep = (comb.morphDelayTarget - comb.morphDelayAdvance) / 16.0f;
            comb.morphLossStep = (comb.morphLossTarget - comb.morphLossCorrection) / 16.0f;
            modelCoefficientsMoving |= comb.morphDelayStep != 0.0f || comb.morphLossStep != 0.0f;
        }
    }
    else if (modelCoefficientsMoving)
    {
        for (int i = 0; i < activeCombCount; ++i)
        {
            auto& comb = combs[static_cast<std::size_t>(i)];
            comb.morphDelayAdvance += comb.morphDelayStep;
            comb.morphLossCorrection += comb.morphLossStep;
        }
    }
    modelControlPhase = (modelControlPhase + 1) & 15;
}

void Resochord::prepare(double sampleRate, int maxBlockSize)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    currentBlockSize = std::max(1, maxBlockSize);
    modelPosition.reset(currentSampleRate, 0.020);

    // 20 Hz must remain representable even at 192 kHz.  Allocation happens
    // only here, never from process() or a parameter setter.
    allocatedDelaySamples = static_cast<int>(std::ceil(
        currentSampleRate / static_cast<double>(MIN_SUPPORTED_FREQUENCY_HZ)))
        + INTERPOLATION_MARGIN_SAMPLES;

    pitchSmoothingCoeff = 1.0f - std::exp(
        -1.0f / (static_cast<float>(currentSampleRate) * PITCH_SMOOTHING_SECONDS));
    const int pitchCrossfadeSamples = std::max(1, static_cast<int>(std::round(
        currentSampleRate * static_cast<double>(PITCH_CROSSFADE_SECONDS))));
    pitchCrossfadeIncrement = 1.0f / static_cast<float>(pitchCrossfadeSamples);
    positionSmoothingCoeff = 1.0f - std::exp(
        -1.0f / (static_cast<float>(currentSampleRate) * 0.010f));
    detailSmoothingCoeff = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * 0.020f));
    buzzAttackCoeff = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * 0.005f));
    buzzReleaseCoeff = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * 0.150f));
    bowInputAttackCoeff = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * .005f));
    bowInputReleaseCoeff = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * .060f));
    bowRiseCoeff = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * .050f));
    bowFadeCoeff = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * .180f));
    strikeFastCoeff = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * .006f));
    strikeSlowCoeff = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * .060f));
    strikePeakDecay = std::exp(-1.0f / (static_cast<float>(currentSampleRate) * .030f));
    strikeBurstSamples = std::max(2, static_cast<int>(std::ceil(currentSampleRate * .008)));
    strikeRetriggerSamples = std::max(1, static_cast<int>(std::ceil(currentSampleRate * .025)));
    auto tptCoefficient = [this](float hz)
    {
        const float g = std::tan(juce::MathConstants<float>::pi * hz / static_cast<float>(currentSampleRate));
        return g / (1.0f + g);
    };
    airShelfG = tptCoefficient(std::min(2457.6f, static_cast<float>(currentSampleRate) * 0.45f));
    sparkleShelfG = tptCoefficient(std::min(6800.0f, static_cast<float>(currentSampleRate) * 0.45f));
    stringDcG = tptCoefficient(std::min(2.0f, static_cast<float>(currentSampleRate) * 0.01f));
    companionLowpassG = tptCoefficient(std::min(5400.0f, static_cast<float>(currentSampleRate) * 0.35f));
    companionDampingDelay = 0.5f * (1.0f / companionLowpassG - 1.0f);
    preparedLowpassG = tptCoefficient(std::min(1800.0f, static_cast<float>(currentSampleRate) * 0.25f));
    buzzHighpassG = tptCoefficient(std::min(350.0f, static_cast<float>(currentSampleRate) * .2f));
    bowFrictionG = tptCoefficient(std::min(6000.0f, static_cast<float>(currentSampleRate) * .4f));
    strikeHighpassG = tptCoefficient(std::min(400.0f, static_cast<float>(currentSampleRate) * .2f));
    strikeLowpassG = tptCoefficient(std::min(7000.0f, static_cast<float>(currentSampleRate) * .4f));
    stringLoopMix.reset(currentSampleRate, 0.020);
    buzzMix.reset(currentSampleRate, 0.020);
    evenMix.reset(currentSampleRate, 0.020);
    shimmerMix.reset(currentSampleRate, 0.020);
    guardMix.reset(currentSampleRate, 0.020);
    bowMix.reset(currentSampleRate, 0.020);
    bowPressureMix.reset(currentSampleRate, 0.020);
    strikeMix.reset(currentSampleRate, 0.020);
    softnessMix.reset(currentSampleRate, 0.020);

    for (int combIndex = 0; combIndex < MAX_COMBS; ++combIndex)
    {
        auto& comb = combs[(size_t) combIndex];
        comb.stringCoefficientsValid = false;
        comb.cachedDampingFrequency = -1.0f;
        comb.cachedFeedbackPeriod = -1.0f;
        comb.effectiveFrequency = clampEffectiveFrequency(
            comb.baseFrequency * std::pow(2.0f, detuneCents[(size_t) combIndex] / 1200.0f)
            * (negativePitchCompensation && combMode == CombMode::Negative ? 2.0f : 1.0f));

        for (int ch = 0; ch < NUM_CHANNELS; ++ch)
        {
            comb.delayBuffer[ch].assign((size_t) allocatedDelaySamples, 0.0f);
            comb.companionBuffer[ch].assign(static_cast<std::size_t>(allocatedDelaySamples), 0.0f);
            // The positioned pickup plus the Negative half-period tap can
            // read up to 1.5 periods back. Both use this one pickup history.
            const int pickupCapacity = allocatedDelaySamples
                + (continuousModel ? (allocatedDelaySamples + 1) / 2 : 0);
            comb.pickupBuffer[ch].assign(static_cast<std::size_t>(pickupCapacity), 0.0f);
            comb.resonanceHistory[ch].assign((size_t) allocatedDelaySamples, 0.0f);
            comb.writeIndex[ch] = 0;
            comb.pickupWriteIndex[ch] = 0;
        }

        // Loading a preset before prepare() must start at its requested
        // topology.  Subsequent automation is smoothed sample by sample.
        comb.outputPosition = comb.targetOutputPosition;

        initialisePitchState(comb);
        comb.companionHistory.fill(0);
        comb.companionDamping.fill(0.0f);
        comb.preparedDamping.fill(0.0f);
        comb.companionGeneration = coupledGeneration;
        if (!comb.feedbackCalibrationValid)
            calibrateLegacyFeedback(comb);
        updateFeedbackGain(comb);
    }

    for (int i = 0; i < MAX_COMBS; ++i)
        updateDampingCoefficient(i);

    reset();
}

void Resochord::reset()
{
    strikeRng.setSeed(123);
    for (auto& comb : combs)
    {
        for (int ch = 0; ch < NUM_CHANNELS; ++ch)
        {
            std::fill(comb.delayBuffer[ch].begin(), comb.delayBuffer[ch].end(), 0.0f);
            std::fill(comb.pickupBuffer[ch].begin(), comb.pickupBuffer[ch].end(), 0.0f);
            std::fill(comb.resonanceHistory[ch].begin(), comb.resonanceHistory[ch].end(), 0.0f);
            comb.crossFeedbackOutput[ch] = 0.0f;
            for (auto& stage : comb.buzzSourceLowpass) stage[ch] = 0.0f;
            for (auto& stage : comb.buzzColourLowpass) stage[ch] = 0.0f;
            for (auto& stage : comb.buzzCarrierLowpass) stage[ch] = 0.0f;
            comb.writeIndex[ch] = 0;
            comb.pickupWriteIndex[ch] = 0;
            comb.lpfState[ch] = 0.0f;
            comb.dispersionState[ch] = 0.0f;
            comb.stringLowpassState[ch] = 0.0f;
            comb.stringDcState[ch] = 0.0f;
            comb.airState[ch] = 0.0f;
            comb.buzzEnvelope[ch] = 0.0f;
            comb.evenState[ch] = 0.0f;
            comb.sparkleState[ch] = 0.0f;
            for (auto& stage : comb.bowFrictionLowpass) stage[ch] = 0.0f;
            for (auto& tap : comb.stringTap)
            {
                tap.previousInput[ch] = 0.0f;
                tap.previousOutput[ch] = 0.0f;
            }
        }

        initialisePitchState(comb);
        comb.outputPosition = comb.targetOutputPosition;
        updateFeedbackGain(comb);
        comb.airGain = comb.targetAirGain;
        comb.airCompensation = comb.targetAirCompensation;
        comb.buzzPhase = 0.0;
        comb.motionCacheValid = false;
        comb.morphDispersion = -1.0f;
        comb.morphDelayAdvance = comb.morphDelayTarget = 0.0f;
        comb.morphLossCorrection = comb.morphLossTarget = 1.0f;
        comb.secondTapPrimed = false;
        updateStringDelay(comb);
    }
    modelPosition.setCurrentAndTargetValue(modelPosition.getTargetValue());
    modelControlPhase = 0;
    if (continuousModel)
    {
        advanceModelMorph(true);
        modelControlPhase = 0;
    }
    strikeActive = false;
    for (auto& stage : strikeFastEnergy) stage.fill(0.0f);
    for (auto& stage : strikeNoiseHighpass) stage.fill(0.0f);
    for (auto& stage : strikeNoiseLowpass) stage.fill(0.0f);
    strikeSlowEnergy.fill(0.0f); strikeValleyEnergy.fill(0.0f); strikeInputPeak.fill(0.0f); strikeBurstPeak.fill(0.0f);
    strikeBurstRemaining.fill(0); strikeCooldown.fill(0); strikeArmed.fill(true);
    bowInputEnvelope = bowActivity = 0.0f;
    currentStringLoopMix = stringLoop ? 1.0f : 0.0f;
    currentBuzz = buzz;
    currentEvenLevel = evenLevel;
    currentShimmer = shimmer;
    currentSoftMix = softness;
    currentGuardMix = outputGuard ? 1.0f : 0.0f;
    currentBow = bow;
    currentBowPressure = bowPressure;
    currentStrike = strikeAmount;
    stringLoopMix.setCurrentAndTargetValue(currentStringLoopMix);
    buzzMix.setCurrentAndTargetValue(currentBuzz);
    evenMix.setCurrentAndTargetValue(currentEvenLevel);
    shimmerMix.setCurrentAndTargetValue(currentShimmer);
    guardMix.setCurrentAndTargetValue(currentGuardMix);
    bowMix.setCurrentAndTargetValue(currentBow);
    bowPressureMix.setCurrentAndTargetValue(currentBowPressure);
    strikeMix.setCurrentAndTargetValue(currentStrike);
    softnessMix.setCurrentAndTargetValue(currentSoftMix);
    for (auto& chArr : lastCombOutput)
        chArr.fill(0.0f);
    for (auto& chArr : xfeedDCState)
        chArr.fill(0.0f);
    for (auto& chArr : xfeedDCPrev)
        chArr.fill(0.0f);

    // Round 8 Issue 3: 娓呴浂杈撳嚭璺緞 Tilt EQ 鐘舵€?
    for (int ch = 0; ch < NUM_CHANNELS; ++ch)
    {
        tiltEQ.lowShelfY1[ch]  = 0.0f;
        tiltEQ.highShelfY1[ch] = 0.0f;
    }
}
// ============================================================================
// 闊抽澶勭悊鏍稿績
// ============================================================================

void Resochord::process(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages,
                        const juce::AudioBuffer<float>* /*sidechainBuffer*/)
{
    processInput(buffer, midiMessages, 0, true);
}

void Resochord::processInput(juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midiMessages,
                            int midiOffset, bool useLegacyMidiRetuning)
{
    const int numChannels = std::min(buffer.getNumChannels(), NUM_CHANNELS);
    const int numSamples = buffer.getNumSamples();

    // Restore persistent MIDI pitch memories before consuming this block.  The
    // actual events are applied inside the sample loop at metadata.samplePosition.
    if (scaleMode == ScaleMode::MIDI || scaleMode == ScaleMode::MIDIAll)
    {
        for (int i = 0; i < activeCombCount; ++i)
            if (midiActive[(size_t) i])
                combs[(size_t) i].baseFrequency = midiFreqs[(size_t) i];
    }

    auto remapHeldMidiNotes = [this]() noexcept
    {
        const int firstSelected = std::max(0, heldMidiNoteCount - activeCombCount);
        int combIndex = 0;
        for (int orderIndex = firstSelected;
             orderIndex < heldMidiNoteCount && combIndex < activeCombCount;
             ++orderIndex)
        {
            const int note = heldMidiNoteOrder[(size_t) orderIndex];
            const float frequency = ScaleQuantizer::midiToFreq((float) note);
            midiFreqs[(size_t) combIndex] = frequency;
            midiActive[(size_t) combIndex] = true;
            combs[(size_t) combIndex].baseFrequency = frequency;
            ++combIndex;
        }

        // Unassigned combs keep their most recent MIDI frequency.  This is the
        // established release-tail behaviour and avoids discontinuously
        // snapping a resonating delay back to its GUI frequency on note-off.
        for (int i = combIndex; i < activeCombCount; ++i)
            if (midiActive[(size_t) i])
                combs[(size_t) i].baseFrequency = midiFreqs[(size_t) i];
    };

    if (scaleMode == ScaleMode::MIDIAll)
        remapHeldMidiNotes();

    auto midi = midiMessages.findNextSamplePosition(midiOffset);
    const auto midiEnd = midiMessages.cend();
    int nextTransientComb = 0;
    applyScaleQuantization();

    // Link shares feedback/damping only; independent levels preserve the mix.
    if (linkEnabled)
    {
        for (int i = 1; i < activeCombCount; ++i)
        {
            if (!combs[i].enabled) continue;
            combs[i].feedbackControl = combs[0].feedbackControl;
            combs[i].targetT60Seconds = combs[0].targetT60Seconds;
            combs[i].feedbackCalibrationValid = combs[0].feedbackCalibrationValid;
            combs[i].usesExplicitT60 = combs[0].usesExplicitT60;
            updateFeedbackGain(combs[i]);
            combs[i].dampingFreq = combs[0].dampingFreq;
            updateDampingCoefficient(i);
        }
    }

    // Round 8 Issue 3: Tilt 鎼埌杈撳嚭璺緞锛屽弽棣堝洖璺笉鍐嶅彈 tilt 褰卞搷
    // 鍙嶉鍥炶矾姘歌繙鐢?comb 鑷繁鐨?dampingFreq锛屽熀棰戝叡鎸笉鍐嶈鐮村潖銆?
    std::array<float, MAX_COMBS> effectiveDampCoeff;
    for (int i = 0; i < activeCombCount; ++i)
    {
        effectiveDampCoeff[i] = dampingCoeff[i];
        updateStringCoefficients(i);
    }
    // All strings receive the same external audio and Strike bus. When
    // their gains and filter histories agree, advance that feed-forward
    // filter once per channel and keep each string's state ready for unlinking.
    CombFilter* sharedExciter = nullptr;
    if (continuousModel)
    {
        for (int i = 0; i < activeCombCount; ++i)
        {
            auto& comb = combs[static_cast<std::size_t>(i)];
            if (!comb.enabled)
                continue;
            if (sharedExciter == nullptr)
            {
                sharedExciter = &comb;
                continue;
            }
            const auto& first = *sharedExciter;
            if (comb.airGain != first.airGain || comb.targetAirGain != first.targetAirGain
                || comb.airCompensation != first.airCompensation
                || comb.targetAirCompensation != first.targetAirCompensation
                || comb.sparkleGain != first.sparkleGain || comb.targetSparkleGain != first.targetSparkleGain
                || comb.airState != first.airState || comb.sparkleState != first.sparkleState)
            {
                sharedExciter = nullptr;
                break;
            }
        }
    }
    stringLoopMix.setTargetValue(stringLoop ? 1.0f : 0.0f);
    buzzMix.setTargetValue(buzz);
    evenMix.setTargetValue(evenLevel);
    shimmerMix.setTargetValue(shimmer);
    guardMix.setTargetValue(outputGuard ? 1.0f : 0.0f);
    bowMix.setTargetValue(bow);
    bowPressureMix.setTargetValue(bowPressure);
    strikeMix.setTargetValue(strikeAmount);
    softnessMix.setTargetValue(softness);

    // 棰勮绠楄緭鍑鸿矾寰?Tilt EQ锛堜竴瀵瑰弽鍚?shelving锛屄? dB 鑼冨洿锛?
    //   tilt=0  -> 涓や釜 shelf 閮芥槸 0dB 鐩撮€?
    //   tilt=+1 -> 500Hz -6 dB, 2kHz +6 dB -> wet 鏇翠寒
    //   tilt=-1 -> 500Hz +6 dB, 2kHz -6 dB -> wet 鏇存殫
    const float tiltDB = feedbackTilt * 6.0f;
    tiltEQ.lowShelfGain  = std::pow(10.0f, -tiltDB / 20.0f);
    tiltEQ.highShelfGain = std::pow(10.0f,  tiltDB / 20.0f);
    const float twoPi = 2.0f * juce::MathConstants<float>::pi;
    tiltEQ.lowShelfCoeff  = std::exp(-twoPi *  500.0f / static_cast<float>(currentSampleRate));
    tiltEQ.highShelfCoeff = std::exp(-twoPi * 2000.0f / static_cast<float>(currentSampleRate));
    const bool tiltActive = std::fabs(feedbackTilt) > 0.001f;

    int enabledCombCount = 0;
    for (int i = 0; i < activeCombCount; ++i)
        enabledCombCount += combs[i].enabled ? 1 : 0;

    // Uncorrelated combs sum in energy, so 1/sqrt(N) keeps the wet RMS stable.
    // Cross-feedback is a coherent all-to-all matrix: 1/(N-1) bounds its
    // largest row sum and is deliberately more conservative than RMS scaling.
    const float wetEnergyNormalisation = enabledCombCount > 0
        ? 1.0f / std::sqrt(static_cast<float>(enabledCombCount))
        : 1.0f;
    // Bound the row sum of the coupled feedback matrix below unity.  Each row
    // contains one self-feedback term plus the requested cross-feedback total.
    // Without this headroom, max decay plus cross feedback could form a loop
    // whose spectral radius exceeded one even though every individual knob was
    // in range.  A small margin also covers interpolation/filter round-off.
    constexpr float maxFeedbackRowSum = 0.985f;

    // Sample-major traversal advances shared pitch state exactly once per
    // sample.  Channel-major traversal would make stereo channels glide at
    // different rates or advance the same state twice.
    for (int sample = 0; sample < numSamples; ++sample)
    {
        if (continuousModel)
            advanceModelMorph();
        currentStringLoopMix = stringLoopMix.getNextValue();
        currentBuzz = buzzMix.getNextValue();
        currentEvenLevel = evenMix.getNextValue();
        currentShimmer = shimmerMix.getNextValue();
        currentSoftMix = softnessMix.getNextValue();
        // Even-tail blend is comb-independent: hoisted out of the hot loop.
        currentEvenMixValue = juce::jlimit(0.0f, 1.0f,
            currentEvenLevel + currentSoftMix * (1.0f - currentEvenLevel));
        currentGuardMix = guardMix.getNextValue();
        currentBow = bowMix.getNextValue();
        currentBowPressure = bowPressureMix.getNextValue();
        currentStrike = strikeMix.getNextValue();
        const auto processString = continuousModel && currentStringLoopMix == 1.0f
            ? (currentSoftMix == 1.0f ? &Resochord::processCombSample<true, true>
                                     : &Resochord::processCombSample<true, false>)
            : &Resochord::processCombSample<false, false>;
        // Only external audio opens the bow, never its own loop or crossfeed.
        // A linked 5/60ms follower drives a 50/180ms rise/release; the quiet
        // floor and finite release prevent perpetual energy injection.
        float bowInputPeak = 0.0f;
        for (int channel = 0; channel < numChannels; ++channel)
            bowInputPeak = std::max(bowInputPeak, std::abs(buffer.getSample(channel, sample)));
        bowInputEnvelope += (bowInputPeak > bowInputEnvelope ? bowInputAttackCoeff : bowInputReleaseCoeff)
            * (bowInputPeak - bowInputEnvelope);
        const float bowTarget = std::clamp((bowInputEnvelope - .0005f) * 25.0f, 0.0f, 1.0f);
        bowActivity += (bowTarget > bowActivity ? bowRiseCoeff : bowFadeCoeff) * (bowTarget - bowActivity);
        if (bowTarget == 0.0f && bowActivity < 1.0e-5f) bowActivity = 0.0f;
        bool pitchAssignmentChanged = false;
        while (midi != midiEnd && (*midi).samplePosition <= midiOffset + sample)
        {
            const auto message = (*midi).getMessage();
            if (scaleMode == ScaleMode::MIDIAll
                && (message.isNoteOn() || message.isNoteOff()))
            {
                const int note = message.getNoteNumber();
                if (note >= 0 && note < 128)
                {
                    int existingIndex = -1;
                    for (int i = 0; i < heldMidiNoteCount; ++i)
                    {
                        if (heldMidiNoteOrder[(size_t) i] == note)
                        {
                            existingIndex = i;
                            break;
                        }
                    }

                    // A repeated note-on is a new priority event: remove the
                    // old occurrence, then append it as the latest held note.
                    if (existingIndex >= 0)
                    {
                        for (int i = existingIndex; i + 1 < heldMidiNoteCount; ++i)
                            heldMidiNoteOrder[(size_t) i]
                                = heldMidiNoteOrder[(size_t) (i + 1)];
                        --heldMidiNoteCount;
                    }

                    if (message.isNoteOn() && heldMidiNoteCount < 128)
                        heldMidiNoteOrder[(size_t) heldMidiNoteCount++] = note;

                    remapHeldMidiNotes();
                    pitchAssignmentChanged = true;
                }
            }
            else if (scaleMode == ScaleMode::MIDI && message.isNoteOn())
            {
                if (midiNextComb >= activeCombCount)
                    midiNextComb = 0;

                const float frequency = ScaleQuantizer::midiToFreq(
                    (float) message.getNoteNumber());
                midiFreqs[(size_t) midiNextComb] = frequency;
                midiActive[(size_t) midiNextComb] = true;
                combs[(size_t) midiNextComb].baseFrequency = frequency;
                midiNextComb = (midiNextComb + 1) % activeCombCount;
                pitchAssignmentChanged = true;
            }
            else if (useLegacyMidiRetuning && scaleMode != ScaleMode::MIDI
                     && scaleMode != ScaleMode::MIDIAll
                     && message.isNoteOn()
                     && nextTransientComb < activeCombCount)
            {
                handleMidiNote(message.getNoteNumber(), nextTransientComb++);
                pitchAssignmentChanged = true;
            }
            ++midi;
        }

        if (pitchAssignmentChanged)
            applyScaleQuantization();

        // Re-evaluate nonzero matrix headroom every sample because a MIDI pitch glide
        // updates the T60-derived self-feedback gain during the block. The
        // String Loop f0-loss boost raises the effective gain, so the headroom
        // must see the boosted value.
        // With no cross-feedback the reduction is stateless and its result is
        // multiplied by zero. Skip that arithmetic, never the comb state/tail.
        float crossFeedbackPerSource = 0.0f;
        if (crossFeedback != 0.0f && enabledCombCount > 1)
        {
            float maxSelfFeedback = 0.0f;
            for (int i = 0; i < activeCombCount; ++i)
                if (combs[(size_t) i].enabled)
                {
                    const auto& comb = combs[(size_t) i];
                    const float baseLoop = comb.feedbackGain
                        * (1.0f + currentStringLoopMix * comb.loopGainBoost);
                    const float shimmerRoom = std::max(0.0f, 0.995f - baseLoop);
                    const float shimmerWorst = baseLoop * currentShimmer * 0.25f;
                    const float boosted = std::min(
                        baseLoop + std::min(shimmerWorst, shimmerRoom),
                        MAX_FEEDBACK_GAIN);
                    maxSelfFeedback = std::max(maxSelfFeedback, std::fabs(boosted));
                }
            const float safeCrossFeedbackTotal = std::min(
                crossFeedback, std::max(0.0f, maxFeedbackRowSum - maxSelfFeedback));
            crossFeedbackPerSource = safeCrossFeedbackTotal / static_cast<float>(enabledCombCount - 1);
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* channelData = buffer.getWritePointer(ch);
            const float inputSample = channelData[sample];

            // Two 6ms energy poles reject individual bass-wave crests. Compare
            // with a 60ms reference, then re-arm below 1.15x after a 25ms hold.
            // A 2.4x rise from the armed valley also catches quieter repeat hits
            // without requiring them to exceed the previous loud hit's average.
            // Each onset makes one 8ms Hann-windowed, band-limited noise burst;
            // it never changes the dry sample or listens to loop/crossfeed.
            // The whole detector is skipped while Strike is silent — its output
            // is exactly zero there either way. Leaving the active state clears
            // the detector once, so re-enabling restarts freshly armed.
            float strikeExcitation = 0.0f;
            if (currentStrike > 0.0f)
            {
                strikeActive = true;
                float fastEnergy = inputSample * inputSample;
                for (auto& stage : strikeFastEnergy) {
                    stage[ch] += strikeFastCoeff * (fastEnergy - stage[ch]);
                    fastEnergy = stage[ch];
                }
                strikeSlowEnergy[ch] += strikeSlowCoeff * (fastEnergy - strikeSlowEnergy[ch]);
                strikeInputPeak[ch] = std::max(std::abs(inputSample), strikeInputPeak[ch] * strikePeakDecay);
                if (strikeCooldown[ch] > 0) --strikeCooldown[ch];
                if (!strikeArmed[ch] && strikeCooldown[ch] == 0 && fastEnergy < strikeSlowEnergy[ch] * 1.15f + 1.0e-10f) {
                    strikeArmed[ch] = true;
                    strikeValleyEnergy[ch] = fastEnergy;
                }
                if (strikeArmed[ch]) strikeValleyEnergy[ch] = std::min(strikeValleyEnergy[ch], fastEnergy);
                const bool energyOnset = fastEnergy > strikeSlowEnergy[ch] * 1.8f + 1.0e-10f;
                const bool valleyOnset = fastEnergy > strikeValleyEnergy[ch] * 2.4f + 1.0e-10f
                    && fastEnergy > strikeSlowEnergy[ch] * .35f + 1.0e-10f;
                if (strikeArmed[ch] && strikeCooldown[ch] == 0 && strikeInputPeak[ch] > .0005f
                    && (energyOnset || valleyOnset)) {
                    strikeArmed[ch] = false;
                    strikeCooldown[ch] = strikeRetriggerSamples;
                    strikeBurstRemaining[ch] = strikeBurstSamples;
                    strikeBurstPeak[ch] = strikeInputPeak[ch];
                }
                float strikeNoise = strikeRng.nextFloat() * 2.0f - 1.0f;
                if (strikeBurstRemaining[ch] > 0) {
                    if (strikeBurstRemaining[ch] > strikeBurstSamples / 2)
                        strikeBurstPeak[ch] = std::max(strikeBurstPeak[ch], strikeInputPeak[ch]);
                    for (auto& stage : strikeNoiseHighpass)
                        strikeNoise -= tptLowpass(strikeNoise, strikeHighpassG, stage[ch]);
                    for (auto& stage : strikeNoiseLowpass)
                        strikeNoise = tptLowpass(strikeNoise, strikeLowpassG, stage[ch]);
                    const float phase = static_cast<float>(strikeBurstSamples - strikeBurstRemaining[ch])
                        / static_cast<float>(strikeBurstSamples - 1);
                    const float window = std::sin(juce::MathConstants<float>::pi * phase);
                    const float strikeDrive = currentStrike * (1.0f + 5.0f * currentStrike * currentStrike);
                    strikeExcitation = strikeNoise * window * window * std::min(.35f, .30f * strikeBurstPeak[ch] * strikeDrive);
                    --strikeBurstRemaining[ch];
                }
                else {
                    for (auto& stage : strikeNoiseHighpass) stage[ch] = 0.0f;
                    for (auto& stage : strikeNoiseLowpass) stage[ch] = 0.0f;
                }
            }
            else if (strikeActive)
            {
                strikeActive = false;
                strikeArmed.fill(true);
                strikeCooldown.fill(0);
                strikeBurstRemaining.fill(0);
                strikeBurstPeak.fill(0.0f);
                strikeInputPeak.fill(0.0f);
                strikeSlowEnergy.fill(0.0f);
                strikeValleyEnergy.fill(0.0f);
                for (auto& stage : strikeFastEnergy) stage.fill(0.0f);
                for (auto& stage : strikeNoiseHighpass) stage.fill(0.0f);
                for (auto& stage : strikeNoiseLowpass) stage.fill(0.0f);
            }

            std::array<float, MAX_COMBS> blockedCrossSources {};
            if (crossFeedbackPerSource > 0.0f)
            {
                // Filter each source once.  The previous code updated the same
                // DC-blocker state N-1 times while visiting destination combs.
                for (int j = 0; j < activeCombCount; ++j)
                {
                    if (!combs[j].enabled)
                        continue;

                    const float raw = lastCombOutput[ch][j];
                    const float blocked = raw - xfeedDCState[ch][j]
                        + 0.995f * xfeedDCPrev[ch][j];
                    xfeedDCState[ch][j] = raw;
                    xfeedDCPrev[ch][j] = blocked;
                    blockedCrossSources[(size_t) j] = blocked;
                }
            }

            const float externalExcitation = inputSample + strikeExcitation;
            const float sharedExcitation = sharedExciter != nullptr
                ? shapeExcitation(*sharedExciter, ch, externalExcitation) : 0.0f;
            float wetSample = 0.0f;
            for (int i = 0; i < activeCombCount; ++i)
            {
                if (!combs[i].enabled)
                    continue;

                float combInput = inputSample;
                if (crossFeedbackPerSource > 0.0f)
                {
                    float crossSum = 0.0f;
                    for (int j = 0; j < activeCombCount; ++j)
                    {
                        if (j != i && combs[j].enabled)
                            crossSum += blockedCrossSources[(size_t) j];
                    }
                    combInput += crossSum * crossFeedbackPerSource;
                }

                const float shaped = sharedExciter != nullptr
                    ? sharedExcitation : shapeExcitation(combs[i], ch, externalExcitation);
                const float combOut = (this->*processString)(
                    combs[i], i, ch, combInput, strikeExcitation, effectiveDampCoeff[i],
                    externalExcitation, shaped);
                lastCombOutput[ch][i] = combs[i].crossFeedbackOutput[ch];

                float panGain = 1.0f;
                if (combSpread > 0.001f)
                {
                    panGain = (ch == 0) ? combPan[i].left : combPan[i].right;
                    panGain *= 1.414f;  // sqrt(2) 琛ュ伩
                }
                wetSample += combOut * combs[i].level * panGain;
            }
            wetSample *= wetEnergyNormalisation;

            // Round 8 Issue 3: 杈撳嚭璺緞 Tilt EQ 鈥斺€?鍙綔鐢ㄤ簬 wet 淇″彿锛屼笉褰卞搷 dry
            // 涓€闃?shelf 鏍囧噯鏁欑涔﹀啓娉曪紙Bristow-Johnson Audio EQ Cookbook 杩戜技锛夛細
            //   low shelf:  y = x + (g - 1) * LP(x)
            //   high shelf: y = x + (g - 1) * HP(x)锛孒P(x) = x - LP(x)
            if (tiltActive)
            {
                const float lowLP = tiltEQ.lowShelfCoeff * tiltEQ.lowShelfY1[ch]
                    + (1.0f - tiltEQ.lowShelfCoeff) * wetSample;
                tiltEQ.lowShelfY1[ch] = lowLP;
                wetSample += (tiltEQ.lowShelfGain - 1.0f) * lowLP;

                const float highLP = tiltEQ.highShelfCoeff * tiltEQ.highShelfY1[ch]
                    + (1.0f - tiltEQ.highShelfCoeff) * wetSample;
                tiltEQ.highShelfY1[ch] = highLP;
                wetSample += (tiltEQ.highShelfGain - 1.0f) * (wetSample - highLP);
            }

            if (currentGuardMix > 0.0f)
            {
                // Output Guard soft knee: unity slope below the -1 dBFS knee,
                // tanh above, so the summed chord asymptotes at full scale
                // instead of clipping the host. Blended by the 20 ms guard
                // mix; Off is bit-exact legacy.
                static constexpr float guardKnee = 0.891f;  // -1 dBFS
                const float preGuard = wetSample;
                const float magnitude = std::fabs(preGuard);
                if (magnitude > guardKnee)
                {
                    const float sign = preGuard < 0.0f ? -1.0f : 1.0f;
                    wetSample = sign * (guardKnee + (1.0f - guardKnee)
                        * std::tanh((magnitude - guardKnee) / (1.0f - guardKnee)));
                }
                wetSample = currentGuardMix * wetSample
                    + (1.0f - currentGuardMix) * preGuard;
            }

            static constexpr float resoOutputGain = 0.5f;  // -6dB 闅愯棌澧炵泭琛ュ伩
            channelData[sample] = inputSample * (1.0f - dryWet)
                + wetSample * dryWet * resoOutputGain;
        }

        for (int i = 0; i < activeCombCount; ++i)
        {
            auto& comb = combs[i];
            if (comb.pitchMoving)
                advancePitchState(comb);
            if (comb.outputPosition != comb.targetOutputPosition)
                advancePositionState(comb);
            comb.airGain += detailSmoothingCoeff * (comb.targetAirGain - comb.airGain);
            comb.airCompensation += detailSmoothingCoeff * (comb.targetAirCompensation - comb.airCompensation);
            comb.sparkleGain += detailSmoothingCoeff * (comb.targetSparkleGain - comb.sparkleGain);
            // Plasmonic runs the sliding-pickup sine 12 semitones above the
            // string fundamental (2*f0): sidebands land an octave apart and the
            // shimmer reads twice as dense as an f0-locked LFO. The increment
            // divides only when the transition delay actually moves.
            const float transitionDelay = comb.pitchCrossfadeActive
                ? getPitchTransitionDelay(comb) : comb.delaySamples;
            if (transitionDelay != comb.cachedIncrementDelay)
            {
                comb.cachedIncrementDelay = transitionDelay;
                comb.buzzPhaseIncrement = kBuzzTransposition
                    / static_cast<double>(transitionDelay);
            }
            comb.buzzPhase += comb.buzzPhaseIncrement;
            if (comb.buzzPhase >= 1.0)
                comb.buzzPhase -= 1.0;
        }
    }
    if (sharedExciter != nullptr)
    {
        for (int i = 0; i < activeCombCount; ++i)
        {
            auto& comb = combs[static_cast<std::size_t>(i)];
            if (comb.enabled && &comb != sharedExciter)
            {
                comb.airState = sharedExciter->airState;
                comb.sparkleState = sharedExciter->sparkleState;
            }
        }
    }
}

// ============================================================================
// 鍗曠粍 Comb Filter 鐨勫崟閲囨牱澶勭悊
// ============================================================================

namespace
{
    // Immutable 4096-point table for the moving pickup, initialized off
    // the audio thread and shared by all strings and channels.
    const auto buzzSineTable = []
    {
        std::array<float, 4097> values {};
        for (int i = 0; i <= 4096; ++i)
            values[static_cast<std::size_t>(i)] = std::sin(
                static_cast<float>(i) * (juce::MathConstants<float>::twoPi / 4096.0f));
        return values;
    }();

    float buzzSine(double phase)
    {
        const float position = static_cast<float>(phase
            * 4096.0);   // phase is already wrapped to [0, 1)
        const int index = static_cast<int>(position) & 4095;
        const float fraction = position - static_cast<float>(index);
        return buzzSineTable[static_cast<std::size_t>(index)]
            + (buzzSineTable[static_cast<std::size_t>(index + 1)]
                - buzzSineTable[static_cast<std::size_t>(index)]) * fraction;
    }
}

template <bool fullStringLoop, bool linearSoftness>
float Resochord::processCombSample(CombFilter& comb, int combIdx, int channel,
                                    float inputSample, float strikeExcitation, float dampCoeff,
                                    float externalExcitation, float shapedExcitation)
{
    juce::ignoreUnused(combIdx);
    auto& buf = comb.delayBuffer[channel];
    auto& pickup = comb.pickupBuffer[channel];
    const int bufSize = static_cast<int>(buf.size());

    const float stringDelayed = readStringDelay(comb, channel);
    float filtered = stringDelayed;
    if (!fullStringLoop)
    {
        const float delayedSample = readCombDelay(comb, channel);
        filtered = (1.0f - dampCoeff) * delayedSample + dampCoeff * comb.lpfState[channel];
    }
    comb.lpfState[channel] = filtered;
    if (currentStringLoopMix > 0.0f)
    {
        const float stringLowpass = tptLowpass(stringDelayed, comb.stringLowpassG, comb.stringLowpassState[channel]);
        const float stringFiltered = stringLowpass - tptLowpass(stringLowpass, stringDcG, comb.stringDcState[channel]);
        filtered = fullStringLoop ? stringFiltered
            : filtered + currentStringLoopMix * (stringFiltered - filtered);
    }

    const float radiance = comb.radiance;

    const float writePosition = static_cast<float>(comb.writeIndex[channel]);
    // Keep the legacy excitation addition order with Buzz off.
    // The compensation delta contains ONLY external excitation: cross feedback
    // is never passed through the high shelf, which could destabilise the loop.
    float bowForce = 0.0f;
    if (currentBow > 0.001f && bowActivity > 0.0f)
    {
        // Continuous soft friction: F = activity*amount*LP(level*tanh(drive*y)).
        // The filtered, pitch-calibrated string read y supplies the waveform;
        // zero string motion gives zero force, with no DC drift/noise source.
        const float frictionDrive = 1.5f + 4.5f * currentBowPressure;
        const float frictionLevel = .012f + .028f * currentBowPressure;
        float friction = frictionLevel * std::tanh(filtered * frictionDrive);
        for (auto& stage : comb.bowFrictionLowpass)
            friction = tptLowpass(friction, bowFrictionG, stage[channel]);
        bowForce = std::isfinite(friction) ? currentBow * bowActivity * friction : 0.0f;
    }
    else
        for (auto& stage : comb.bowFrictionLowpass) stage[channel] = 0.0f;

    // RHI-RE-001 SPEC-01 S1: Plasmonic scales the per-string excitation by
    // (1 − 0.8·dampString). Softness blends that scale in; Strike/Bow remain
    // outside the exciter bus so their behaviour is unchanged at S=0.
    const float softInputScale = 1.0f - currentSoftMix
        * 0.8f * (1.0f - comb.radiance);
    const float inputWithStrike = (inputSample
        + (shapedExcitation - externalExcitation)) * softInputScale
        + strikeExcitation + bowForce;

    float feedbackSignal = filtered;
    if (continuousModel && dispersionAmount > 0.0f)
    {
        const float previous = comb.dispersionState[channel];
        const float y = -comb.morphCoefficient * filtered + comb.morphRotation * previous;
        comb.dispersionState[channel] = comb.morphRotation * filtered + comb.morphCoefficient * previous;
        feedbackSignal += dispersionAmount * (y - filtered);
    }
    else if (combMode == CombMode::Dispersion)
    {
        const float a = juce::jlimit(0.05f, 0.72f, 0.18f + radiance * 0.45f + feedbackTilt * 0.12f);
        const float y = -a * feedbackSignal + comb.dispersionState[channel];
        comb.dispersionState[channel] = feedbackSignal + a * y;
        feedbackSignal = y;
    }

    float preparedContact = 0.0f;
    if (preparedAmount > 0.0f)
    {
        // A lossy contact absorbs the circulating string energy. Its fast
        // component is heard at the pickup as a short, separate knock.
        const float damped = tptLowpass(feedbackSignal, preparedLowpassG, comb.preparedDamping[channel]);
        preparedContact = feedbackSignal - damped;
        feedbackSignal = std::lerp(feedbackSignal, 0.74f * damped, preparedAmount);
    }
    else
        comb.preparedDamping[channel] = 0.0f;

    // String Loop f0-loss compensation (see updateStringCoefficients): repay
    // the TPT lowpass + DC blocker attenuation at the fundamental so the
    // calibrated T60 holds. Blended by the loop mix and clamped to the
    // contractive ceiling; at String Loop Off this is the exact legacy gain.
    // Shimmer Swell (original semantic, stronger depth): a +5% base plus up
    // to +20% with ring level, capped so it cannot collapse onto the absolute
    // stability clamp. 0.995 is ~5 s T60 at 261 Hz and ~21 s at 65 Hz:
    // clearly longer, still musical.
    const float baseLoop = comb.feedbackGain
        * (1.0f + currentStringLoopMix * comb.loopGainBoost);
    const float shimmerRoom = std::max(0.0f, 0.995f - baseLoop);
    const float shimmerDesired = baseLoop * currentShimmer
        * (0.05f + 0.20f * comb.buzzEnvelope[channel]);
    const float loopGain = std::min(
        baseLoop + std::min(shimmerDesired, shimmerRoom),
        MAX_FEEDBACK_GAIN);
    float roundTripGain = loopGain;
    if (continuousModel)
    {
        if (negativeAmount > 0.0f)
            roundTripGain *= 1.0f - negativeAmount * (1.0f - roundTripGain);
        if (dispersionAmount > 0.0f)
            roundTripGain = std::min(MAX_FEEDBACK_GAIN, roundTripGain * comb.morphLossCorrection);
    }
    float loopFeedback = roundTripGain * feedbackSignal;
    switch (combMode)
    {
        case CombMode::Negative:
            loopFeedback = -loopFeedback;
            break;
        case CombMode::Dispersion:
        case CombMode::Harmonic:
        case CombMode::NumModes:
        default:
            break;
    }

    const float period = getPitchTransitionDelay(comb);
    float companionPickup = 0.0f;
    if (coupledAmount > 0.0f)
    {
        if (comb.companionGeneration != coupledGeneration)
        {
            comb.companionGeneration = coupledGeneration;
            comb.companionHistory.fill(0);
            comb.companionDamping.fill(0.0f);
        }

        // Tune just under a fifth and repay the damping filter's low-frequency
        // delay. Read only samples written during this engagement of the model.
        auto& companion = comb.companionBuffer[channel];
        auto& history = comb.companionHistory[channel];
        const int write = comb.writeIndex[channel];
        const float delay = std::max(2.0f, period * 0.6678f - companionDampingDelay);
        const int whole = static_cast<int>(delay);
        const float nearSample = history >= whole ? companion[wrapDelayIndex(write - whole, bufSize)] : 0.0f;
        const float farSample = history > whole ? companion[wrapDelayIndex(write - whole - 1, bufSize)] : 0.0f;
        companionPickup = tptLowpass(std::lerp(nearSample, farSample, delay - static_cast<float>(whole)),
                                     companionLowpassG, comb.companionDamping[channel]);

        // Rotate the two attenuated returns at the bridge. The rotation
        // transfers energy in both directions without increasing its norm.
        const float mainReturn = std::isfinite(loopFeedback) ? loopFeedback : 0.0f;
        const float companionGain = std::min(0.997f, loopGain * (1.35f - 0.35f * loopGain));
        const float companionReturn = companionGain * companionPickup;
        const float bridgeExcitation = std::isfinite(inputWithStrike)
            ? 0.39f * coupledAmount * inputWithStrike : 0.0f;
        loopFeedback = bridgeThrough * mainReturn - bridgeAcross * companionReturn;
        companion[write] = std::clamp(bridgeAcross * mainReturn + bridgeThrough * companionReturn + bridgeExcitation,
                                      -64.0f, 64.0f);
        history = std::min(history + 1, bufSize);
    }

    // Bound the value stored inside the loop, not only the returned output.
    // Saturating after the delay write allowed hidden state to grow to Inf and
    // then collapse abruptly to zero.  The loop saturator is deliberately a
    // little softer than the output stage so repeated feedback remains smooth.
    // Divide by drive, not tanh(drive): tanh(drive*x)/tanh(drive) has a
    // small-signal slope drive/tanh(drive) > 1 and can turn a nominally
    // contractive feedback matrix into a self-oscillator.  This form has
    // unity slope at zero and strictly compresses larger magnitudes.
    const float finiteLoopFeedback = std::isfinite(loopFeedback)
        ? loopFeedback : 0.0f;
    // Only circulating feedback enters the moving pickup: no new input,
    // Strike, Bow or excitation echo is added by Buzz itself.
    // Two HP poles before the moving tap keep bass from becoming upper
    // modulation sidebands. A second HP pair after the tap rejects LF colour.
    // This tap-history chain always advances: the Buzz output-only contract
    // pins the history bit-exact against a never-buzzed engine.
    float colourSource = finiteLoopFeedback;
    for (auto& stage : comb.buzzSourceLowpass)
        colourSource -= tptLowpass(colourSource, buzzHighpassG, stage[channel]);
    comb.resonanceHistory[channel][static_cast<size_t>(comb.writeIndex[channel])] = colourSource;
    const auto writeIndex = static_cast<std::size_t>(comb.writeIndex[channel]);
    float deposited = finiteLoopFeedback;
    float linearDeposit = finiteLoopFeedback;
    const auto saturate = [](float sample) noexcept
    {
        return fullStringLoop ? tableTanh(sample) : std::tanh(sample);
    };

    // A normalised position spans the usable part of the current comb period.
    // D-1 keeps position 1 immediately before the junction: writing exactly
    // D samples behind after that location was read would postpone the event
    // by the full allocation length rather than one acoustic round trip.
    const float positionSpan = std::max(0.0f, period - 1.0f);

    // Write-head excitation deposit (the former Input position control was
    // retired for Softness; its 0 setting was the legacy topology). Softness
    // crossfades the loop junction from the legacy saturator to its linear
    // equivalent; the pickup history stores the linear sum in both cases.
    // At the crossfade endpoints only one path is evaluated: the S=0 branch is
    // pinned by the frozen fixtures, and the S=1 branch is the Plasmonic-like
    // saturator-free loop.
    if (std::isfinite(inputWithStrike))
    {
        const bool silent = inputWithStrike == 0.0f;
        const float depositSum = finiteLoopFeedback + inputWithStrike;
        linearDeposit = silent
            ? finiteLoopFeedback
            : juce::jlimit(-64.0f, 64.0f, depositSum);
        deposited = linearDeposit;
        if (!linearSoftness && currentSoftMix < 0.999f)
        {
            const float legacyDeposit = silent
                ? saturate(finiteLoopFeedback * comb.loopDrive) / comb.loopDrive
                : saturate(depositSum * comb.loopDrive) / comb.loopDrive;
            deposited = currentSoftMix <= 0.001f
                ? legacyDeposit
                : legacyDeposit + currentSoftMix * (linearDeposit - legacyDeposit);
        }
    }
    const int pickupWrite = comb.pickupWriteIndex[channel];
    pickup[static_cast<std::size_t>(pickupWrite)] = linearDeposit;
    buf[writeIndex] = deposited;

    const float pickupOffset = comb.outputPosition * positionSpan;
    float positionedOutput = linearDeposit;
    if (pickupOffset != 0.0f)
    {
        if (fullStringLoop)
            positionedOutput = readCubicOffset(pickup, pickupWrite, pickupOffset);
        else
        {
            // Compute the legacy fraction on the original coordinate so the
            // larger pickup history does not alter the frozen neutral render.
            const float readPosition = writePosition - pickupOffset;
            const int whole = static_cast<int>(std::floor(readPosition));
            positionedOutput = readCubic(pickup, pickupWrite + whole - static_cast<int>(writeIndex),
                                         readPosition - static_cast<float>(whole));
        }
    }
    if (negativeAmount > 0.0f)
    {
        const float halfPeriod = 0.5f * period;
        const float halfPeriodOutput = readCubicOffset(pickup, pickupWrite, pickupOffset + halfPeriod);
        positionedOutput -= negativeAmount * loopGain * halfPeriodOutput;
    }
    if (coupledAmount > 0.0f)
        positionedOutput = std::lerp(positionedOutput, 0.75f * positionedOutput + 1.8f * companionPickup, coupledAmount);
    if (preparedAmount > 0.0f)
    {
        const float reflected = readCubicOffset(buf, static_cast<int>(writeIndex), std::max(2.0f, 0.37f * positionSpan));
        positionedOutput += preparedAmount * (0.65f * preparedContact - 0.55f * reflected);
    }
    float buzzColour = 0.0f;
    const float magnitude = std::min(1.0f, std::fabs(stringDelayed) * 4.0f);
    auto& envelope = comb.buzzEnvelope[channel];
    envelope += (magnitude > envelope ? buzzAttackCoeff : buzzReleaseCoeff) * (magnitude - envelope);
    if (currentBuzz > 0.0f)
    {
        // Output-only phase extraction: subtract a moving read of feedback
        // history, never the fresh excitation. tap = |0.5 − (0.5+sin)·amp| of a
        // period, instead of a scaled second delayed tap — the spectral notches
        // compare against the positioned pickup at full depth at any Buzz
        // setting. |·| and the clamp keep the fractional read inside the
        // buffer. Output-only: it never modulates the main delay or the T60.
        const float amp = 0.10f + 0.35f * envelope;
        // Shimmer decorrelation: the right channel's pickup runs at a fixed
        // comb-specific phase offset (0.25+0.047·k cycles), so the f0-locked
        // sidebands notch at different instants per side — twice the spatial
        // shimmer width of Plasmonic, whose L/R strings share one phase.
        const double phase = comb.buzzPhase
            + (channel == 1 ? currentShimmer * comb.buzzPhaseOffset : 0.0);
        // Only the coincident phases with Shimmer off need a shared lookup.
        // The decorrelated taps never consume each other's cached value.
        float motion;
        if (currentShimmer != 0.0f)
        {
            motion = buzzSine(phase);
        }
        else
        {
            if (channel == 0 || !comb.motionCacheValid || comb.motionCachePhase != phase)
            {
                comb.motionCache = buzzSine(phase);
                comb.motionCachePhase = phase;
                comb.motionCacheValid = channel == 0;
            }
            motion = comb.motionCache;
        }
        float tapFrac = std::fabs(0.5f - (0.5f + motion) * amp);
        if (currentSoftMix > 0.0f)
        {
            // Approach the shallower, ring-level-driven pickup documented in
            // RHI-RE-001. Keep the pickup centre and Shimmer phase unchanged.
            const float softDepth = 0.10f * (1.0f - 0.8f * loopGain) * envelope;
            const float depth = std::lerp(amp, softDepth, currentSoftMix);
            tapFrac = std::fabs(0.5f - 0.5f * amp - motion * depth);
        }
        else if (experimentalPickupLimit_)
        {
            // R-A: reduce output-tap velocity and avoid the full-depth cusp.
            // Feedback, loop delay and static pickup centre remain unchanged.
            const float relative = comb.effectiveFrequency / 1000.0f;
            const float depth = std::min(0.12f, amp / (1.0f + relative * relative));
            tapFrac = std::fabs(0.5f - 0.5f * amp - motion * depth);
        }
        const float readOffset = juce::jlimit(2.0f,
            static_cast<float>(bufSize - INTERPOLATION_MARGIN_SAMPLES),
            tapFrac * positionSpan);
        buzzColour = fullStringLoop
            ? -readCubicOffset(comb.resonanceHistory[channel], static_cast<int>(writeIndex), readOffset)
            : -readDelayLagrange3(comb.resonanceHistory[channel], writePosition - readOffset);
    }

    // UI energy meter (observational; never feeds back into the loop or output).
    comb.uiPeak = std::max(comb.uiPeak, std::fabs(stringDelayed));
    if (currentEvenMixValue > 0.0f)
    {
        // Plasmonic-style per-string level follower: gain = 2/(1+|loop read|),
        // up to +6 dB for decayed strings, so the chord tail stays even.
        // Output-side only, before the saturator; it never re-enters the loop.
        // Softness deepens the blend toward Plasmonic's always-on normaliser.
        auto& levelFollower = comb.evenState[channel];
        const float rawLevel = std::fabs(stringDelayed);
        levelFollower += (rawLevel > levelFollower ? buzzAttackCoeff : buzzReleaseCoeff)
            * (rawLevel - levelFollower);
        const float normGain = 2.0f / (1.0f + levelFollower);
        const float gain = 1.0f + currentEvenMixValue * (normGain - 1.0f);
        positionedOutput *= gain;
        buzzColour *= gain;
    }
    // Softness relaxes the output stage toward the linear read — Plasmonic's
    // sympathetic path has no waveshaper, and saturating a dense partial
    // cluster is a direct intermodulation roughness source. At the crossfade
    // endpoints only one path is evaluated.
    const float linearOutput = std::isfinite(positionedOutput) ? positionedOutput : 0.0f;
    float output = linearOutput;
    if (!linearSoftness && currentSoftMix < 0.999f)
    {
        const float saturatedOutput = saturate(linearOutput * comb.outputDrive)
            / comb.outputNormalisation;
        output = currentSoftMix <= 0.001f
            ? saturatedOutput
            : saturatedOutput + currentSoftMix * (linearOutput - saturatedOutput);
    }
    comb.crossFeedbackOutput[channel] = output;
    // Recover the old nonlinear pickup interaction only above the crossover:
    // delta = S(HP(pickup) + Buzz*HP(movingTap)) - S(HP(pickup)).
    // HP(delta) is added to the unchanged main output, never to the loop.
    // Bass cannot drive this nonlinear branch; upper attacks are not ducked.
    // The carrier/colour HP pairs sit after the Buzz depth and are skipped
    // while Buzz is silent: their states are not part of the pinned loop
    // state, the output is exactly zero there either way, and the 20 ms mix
    // ramp masks the stale states when Buzz comes back.
    float colourDifference = 0.0f;
    if (currentBuzz > 0.0f)
    {
        const float linearDifference = currentBuzz * buzzColour;
        colourDifference = linearDifference;
        if (!linearSoftness && currentSoftMix < 1.0f)
        {
            float upperCarrier = positionedOutput;
            for (auto& stage : comb.buzzCarrierLowpass)
                upperCarrier -= tptLowpass(upperCarrier, buzzHighpassG, stage[channel]);
            const float saturatedDifference = (saturate((upperCarrier + linearDifference) * comb.outputDrive)
                - saturate(upperCarrier * comb.outputDrive)) / comb.outputNormalisation;
            // Fade the nonlinear excess while retaining the moving-pickup sidebands.
            colourDifference = currentSoftMix <= 0.001f
                ? saturatedDifference
                : saturatedDifference + currentSoftMix * (linearDifference - saturatedDifference);
        }
        for (auto& stage : comb.buzzColourLowpass)
            colourDifference -= tptLowpass(colourDifference, buzzHighpassG, stage[channel]);
    }
    const float colouredOutput = currentBuzz > 0.0f
        ? output + colourDifference : output;

    if (++comb.writeIndex[channel] == bufSize) comb.writeIndex[channel] = 0;
    const int nextPickup = pickupWrite + 1;
    comb.pickupWriteIndex[channel] = nextPickup == static_cast<int>(pickup.size()) ? 0 : nextPickup;

    return std::isfinite(colouredOutput) ? colouredOutput : 0.0f;
}

void Resochord::setCombMode(CombMode mode) noexcept
{
    const int index = static_cast<int>(mode);
    if (index == static_cast<int>(CombMode::Harmonic)
        || index == static_cast<int>(CombMode::Negative)
        || index == static_cast<int>(CombMode::Dispersion))
    {
        combMode = mode;
        return;
    }

    // Defensive bridge for a host/editor that has not yet migrated the former
    // six-choice parameter: stale coloration choices always land on a
    // sustained pitched mode rather than reviving a removed algorithm.
    combMode = index >= 3 ? CombMode::Dispersion : CombMode::Harmonic;
}

Resochord::CombMode Resochord::migrateLegacyCombModeIndex(
    int legacyIndex) noexcept
{
    switch (legacyIndex)
    {
        case 1: return CombMode::Negative;
        case 3:
        case 4:
        case 5: return CombMode::Dispersion;
        case 0:
        case 2:
        default: return CombMode::Harmonic;
    }
}

float Resochord::readDelayLagrange3(const std::vector<float>& buffer, float readPos) const
{
    const int size = (int) buffer.size();
    if (size <= 0)
        return 0.0f;

    const int i0 = (int) std::floor(readPos);
    const float frac = readPos - (float) i0;
    const int center = wrapDelayIndex(i0, size);
    const int previous = center > 0 ? center - 1 : size - 1;
    const int next = center + 1 < size ? center + 1 : 0;
    const int secondNext = next + 1 < size ? next + 1 : 0;
    const float xm1 = buffer[(size_t) previous];
    const float x0  = buffer[(size_t) center];
    const float x1  = buffer[(size_t) next];
    const float x2  = buffer[(size_t) secondNext];
    const float c0 = x0;
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

float Resochord::readCombDelay(const CombFilter& comb, int channel, float delayRatio) const
{
    const auto& buffer = comb.delayBuffer[(size_t) channel];
    if (buffer.empty())
        return 0.0f;

    const float safeRatio = std::max(1.0f, delayRatio);
    const float advance = comb.morphDelayAdvance;
    const float writePosition = static_cast<float>(comb.writeIndex[(size_t) channel]);

    if (comb.pitchCrossfadeActive)
    {
        const float mix = juce::jlimit(0.0f, 1.0f, comb.pitchCrossfadeMix);
        const float smoothMix = mix * mix * (3.0f - 2.0f * mix);
        const float fromDelay = clampDelaySamples(
            comb, comb.crossfadeFromDelaySamples / safeRatio - advance);
        const float toDelay = clampDelaySamples(
            comb, comb.crossfadeToDelaySamples / safeRatio - advance);
        const float fromSample = readDelayLagrange3(buffer, writePosition - fromDelay);
        const float toSample = readDelayLagrange3(buffer, writePosition - toDelay);
        return fromSample + (toSample - fromSample) * smoothMix;
    }

    const float delay = clampDelaySamples(comb, comb.delaySamples / safeRatio - advance);
    return readDelayLagrange3(buffer, writePosition - delay);
}

float Resochord::getPitchTransitionDelay(const CombFilter& comb) const
{
    if (!comb.pitchCrossfadeActive)
        return comb.delaySamples;

    const float mix = juce::jlimit(0.0f, 1.0f, comb.pitchCrossfadeMix);
    const float smoothMix = mix * mix * (3.0f - 2.0f * mix);
    return comb.crossfadeFromDelaySamples
        + (comb.crossfadeToDelaySamples - comb.crossfadeFromDelaySamples) * smoothMix;
}
// ============================================================================
// 鍙傛暟鏇存柊
// ============================================================================

void Resochord::setCombFrequency(int combIndex, float freqHz)
{
    if (combIndex >= 0 && combIndex < MAX_COMBS)
    {
        // Keep the persistent base value independent of the *current* sample
        // rate.  effectiveFrequency is sample-rate-clamped later, so a future
        // prepare() at a higher rate can recover the original requested pitch.
        const float safeFrequency = std::isfinite(freqHz)
            ? freqHz
            : MIN_SUPPORTED_FREQUENCY_HZ;
        combs[combIndex].baseFrequency = juce::jlimit(
            MIN_SUPPORTED_FREQUENCY_HZ, 100000.0f, safeFrequency);
    }
}

void Resochord::setCombFeedback(int combIndex, float feedback)
{
    if (combIndex >= 0 && combIndex < MAX_COMBS)
    {
        auto& comb = combs[(size_t) combIndex];
        const float newControl = std::clamp(feedback, 0.0f, 0.99f);
        const bool valueChanged = std::fabs(newControl - comb.feedbackControl) > 1.0e-6f;
        comb.feedbackControl = newControl;

        // Repeated APVTS synchronisation with the same value must not keep
        // recalibrating T60 after a pitch change.  A genuinely changed legacy
        // value intentionally returns this comb to compatibility mode.
        if (valueChanged || !comb.feedbackCalibrationValid)
        {
            comb.usesExplicitT60 = false;
            // Defer calibration until applyScaleQuantization() has rebuilt the
            // effective pitch for this block.  This preserves the legacy gain
            // at the loaded/automated pitch even though PluginProcessor writes
            // Frequency and Feedback before Scale/Detune.
            comb.feedbackCalibrationValid = false;
        }
        updateFeedbackGain(comb);
    }
}

void Resochord::setCombDecayTime(int combIndex, float t60Seconds)
{
    if (combIndex >= 0 && combIndex < MAX_COMBS)
    {
        auto& comb = combs[(size_t) combIndex];
        comb.targetT60Seconds = std::clamp(t60Seconds, 0.01f, 60.0f);
        comb.feedbackCalibrationValid = true;
        comb.usesExplicitT60 = true;
        updateFeedbackGain(comb);
    }
}

void Resochord::setCombDamping(int combIndex, float dampingHz)
{
    if (combIndex >= 0 && combIndex < MAX_COMBS)
    {
        combs[combIndex].dampingFreq = dampingHz;
        updateDampingCoefficient(combIndex);
    }
}

void Resochord::setCombLevel(int combIndex, float level)
{
    if (combIndex >= 0 && combIndex < MAX_COMBS)
        combs[combIndex].level = std::clamp(level, 0.0f, 1.0f);
}

void Resochord::setCrossFeedback(float amount)
{
    crossFeedback = std::clamp(amount, 0.0f, 0.10f);
}

void Resochord::setSoftness(float amount) noexcept
{
    softness = std::isfinite(amount) ? juce::jlimit(0.0f, 1.0f, amount) : 0.0f;
}

void Resochord::setOutputPosition(float position) noexcept
{
    const float target = std::isfinite(position)
        ? juce::jlimit(0.0f, 1.0f, position)
        : 0.0f;
    for (auto& comb : combs)
        comb.targetOutputPosition = target;
}

void Resochord::setDryWet(float mix)
{
    dryWet = std::clamp(mix, 0.0f, 1.0f);
}

void Resochord::setActiveCombCount(int count)
{
    activeCombCount = std::clamp(count, 1, MAX_COMBS);
}

void Resochord::setCombEnabled(int combIndex, bool enabled)
{
    if (combIndex >= 0 && combIndex < MAX_COMBS)
        combs[combIndex].enabled = enabled;
}

// ============================================================================
// 闊抽樁/璋冨紡绯荤粺
// ============================================================================

void Resochord::setLinkEnabled(bool enabled) { linkEnabled = enabled; }

void Resochord::setFeedbackTilt(float tilt)
{
    feedbackTilt = std::clamp(tilt, -1.0f, 1.0f);
}

void Resochord::setCombSpread(float spread)
{
    const float next = std::clamp(spread, 0.0f, 1.0f);
    // Pan is stateless and sample-rate independent. Keep the first update,
    // then avoid 12 identical trig evaluations at every APVTS sync.
    if (combPanValid && next == combSpread) return;
    combSpread = next;
    updateCombPanCoeffs();
    combPanValid = true;
}

void Resochord::updateCombPanCoeffs()
{
    for (int i = 0; i < MAX_COMBS; ++i)
    {
        float normIdx = (MAX_COMBS > 1)
            ? (float) i / (float) (MAX_COMBS - 1) : 0.5f;
        float pan = 0.5f + combSpread * (normIdx - 0.5f);
        pan = juce::jlimit(0.0f, 1.0f, pan);
        combPan[i].left  = std::cos(pan * juce::MathConstants<float>::halfPi);
        combPan[i].right = std::sin(pan * juce::MathConstants<float>::halfPi);
    }
}

void Resochord::resetMidiState()
{
    midiFreqs.fill(0.0f);
    midiActive.fill(false);
    midiNextComb = 0;
    heldMidiNoteOrder.fill(0);
    heldMidiNoteCount = 0;
}

void Resochord::setScaleMode(ScaleMode mode)
{
    if (scaleMode != mode)
    {
        scaleMode = mode;
        if (mode != ScaleMode::MIDI && mode != ScaleMode::MIDIAll)
            resetMidiState();  // 绂诲紑 MIDI 妯″紡鏃舵竻闄よ蹇?
    }
}
void Resochord::setScaleRoot(int rootNote) { quantizer.setRoot(rootNote); }
void Resochord::setScaleType(ScaleQuantizer::ScaleType type) { quantizer.setScaleType(type); }

void Resochord::setChordInterval(int combIndex, int steps)
{
    // combIndex is 1-based in terms of intervals: comb1->interval[0], comb2->interval[1], etc.
    if (combIndex >= 1 && combIndex < MAX_COMBS)
        chordIntervals[combIndex - 1] = std::clamp(steps, 0, 12);
}

void Resochord::setDetune(int combIndex, float cents)
{
    if (combIndex >= 0 && combIndex < MAX_COMBS)
        detuneCents[combIndex] = std::clamp(cents, -200.0f, 200.0f);
}

void Resochord::setBaseOctave(int octave)
{
    baseOctave = std::clamp(octave, 1, 7);
}

void Resochord::applyScaleQuantization()
{
    if (scaleMode == ScaleMode::Free)
    {
        for (int i = 0; i < activeCombCount; ++i)
        {
            const float detuneMultiplier = std::pow(2.0f,
                (detuneCents[i] + sensitivityCents[i]) / 1200.0f);
            setEffectiveFrequencyTarget(combs[i], combs[i].baseFrequency * detuneMultiplier);
        }
    }
    else if (scaleMode == ScaleMode::Scale)
    {
        for (int i = 0; i < activeCombCount; ++i)
        {
            const float quantizedFreq = quantizer.quantize(combs[i].baseFrequency);
            const float detuneMultiplier = std::pow(2.0f,
                (detuneCents[i] + sensitivityCents[i]) / 1200.0f);
            setEffectiveFrequencyTarget(combs[i], quantizedFreq * detuneMultiplier);
        }
    }
    else if (scaleMode == ScaleMode::Chord)
    {
        // comb0 量化到音阶（约束到目标八度）
        const float comb1MidiFloat = ScaleQuantizer::freqToMidi(combs[0].baseFrequency);
        int comb1MidiRaw = static_cast<int>(std::round(comb1MidiFloat));

        const int octaveFloor = baseOctave * 12;
        const int octaveCeiling = octaveFloor + 11;
        if (!chordFollowsStringFrequency)
        {
            while (comb1MidiRaw < octaveFloor) comb1MidiRaw += 12;
            while (comb1MidiRaw > octaveCeiling) comb1MidiRaw -= 12;
        }

        const int comb1Quantized = quantizer.quantizeNote(comb1MidiRaw);

        const float detune0 = std::pow(2.0f,
            (detuneCents[0] + sensitivityCents[0]) / 1200.0f);
        setEffectiveFrequencyTarget(combs[0],
            ScaleQuantizer::midiToFreq(static_cast<float>(comb1Quantized)) * detune0);

        if (chordTable > 0)
        {
            // Fixed voicing table: each string sits at root + table[k]
            // semitones. The table values are float — their fractional part
            // IS the baked micro-detune (slow beating substrate).
            const auto& table = kChordTables[(size_t) std::clamp(chordTable, 1,
                static_cast<int>(kChordTables.size())) - 1].semitones;
            for (int i = 1; i < activeCombCount; ++i)
            {
                const float voicedNote = static_cast<float>(comb1Quantized)
                    + table[(size_t) i];
                const float detune = std::pow(2.0f,
                    (detuneCents[i] + sensitivityCents[i]) / 1200.0f);
                setEffectiveFrequencyTarget(combs[i],
                    ScaleQuantizer::midiToFreq(voicedNote) * detune);
            }
        }
        else
        {
            // comb1~5: 从 comb0 出发，在音阶内上行 chordIntervals[i-1] 步
            for (int i = 1; i < activeCombCount; ++i)
            {
                const int note = quantizer.stepUp(comb1Quantized, chordIntervals[i - 1]);
                const float detune = std::pow(2.0f,
                    (detuneCents[i] + sensitivityCents[i]) / 1200.0f);
                setEffectiveFrequencyTarget(combs[i],
                    ScaleQuantizer::midiToFreq(static_cast<float>(note)) * detune);
            }
        }
    }
    else if (scaleMode == ScaleMode::MIDI || scaleMode == ScaleMode::MIDIAll)
    {
        // MIDI 模式的量化：每个 comb 独立量化到音阶 + 应用 detune
        for (int i = 0; i < activeCombCount; ++i)
        {
            const float quantizedFreq = quantizer.quantize(combs[i].baseFrequency);
            const float detuneMultiplier = std::pow(2.0f,
                (detuneCents[i] + sensitivityCents[i]) / 1200.0f);
            setEffectiveFrequencyTarget(combs[i], quantizedFreq * detuneMultiplier);
        }
    }
}

float Resochord::getCombFrequencyHz(int combIndex) const noexcept
{
    if (combIndex < 0 || combIndex >= MAX_COMBS)
        return 0.0f;
    const float frequency = combs[(size_t) combIndex].effectiveFrequency;
    return std::isfinite(frequency) ? frequency : 0.0f;
}

float Resochord::getTailTimeSeconds() const noexcept
{
    // Hosts size offline bounces from this. Derive each enabled string's
    // ACTUAL T60 from its current loop gain and period, so both the legacy
    // feedback knob and the explicit-T60 path report truthfully at runtime;
    // the Shimmer bloom can add up to 25% loop gain (plus the String Loop
    // compensation), so compute the effective gain and clamp it; 120 s keeps
    // bounces finite at extreme settings.
    const double rate = std::max(1.0, currentSampleRate);
    double maxT60 = 0.0;
    for (int i = 0; i < activeCombCount; ++i)
    {
        const auto& comb = combs[(size_t) i];
        if (!comb.enabled)
            continue;
        const double baseGain = (double) comb.feedbackGain
            * (1.0 + (double) currentStringLoopMix * (double) comb.loopGainBoost);
        const double shimmerRoom = std::max(0.0, 0.995 - baseGain);
        const double effectiveGain = baseGain
            + std::min(baseGain * (double) currentShimmer * 0.25, shimmerRoom);
        const double gain = std::min((double) MAX_FEEDBACK_GAIN,
            std::max(1.0e-6, effectiveGain));
        const double period = std::max(1.0, (double) getPitchTransitionDelay(comb)) / rate;
        const double t60 = std::log(0.001) * period / std::log(gain);
        if (t60 > maxT60)
            maxT60 = t60;
    }
    return (float) juce::jlimit(0.0, 120.0, maxT60 * 1.3);
}

bool Resochord::isCombEnabled(int combIndex) const noexcept
{
    return combIndex >= 0 && combIndex < MAX_COMBS
        && combs[(size_t) combIndex].enabled;
}

// ============================================================================
// MIDI 闊抽珮鎺у埗
// ============================================================================

void Resochord::handleMidiNote(int noteNumber, int combIndex)
{
    if (combIndex >= 0 && combIndex < MAX_COMBS)
    {
        const float freq = 440.0f * std::pow(2.0f, (noteNumber - 69) / 12.0f);
        setCombFrequency(combIndex, freq);
    }
}

// ============================================================================
// 鍐呴儴宸ュ叿鏂规硶
// ============================================================================

void Resochord::updateDelayLength(CombFilter& comb)
{
    comb.delaySamples = clampDelaySamples(comb,
        static_cast<float>(currentSampleRate) / clampEffectiveFrequency(comb.effectiveFrequency));
    updateFeedbackGain(comb);
}

float Resochord::clampDelaySamples(const CombFilter& comb, float delaySamples) const
{
    const int bufferSize = static_cast<int>(comb.delayBuffer[0].size());
    const float maximumDelay = bufferSize > INTERPOLATION_MARGIN_SAMPLES
        ? static_cast<float>(bufferSize - INTERPOLATION_MARGIN_SAMPLES)
        : static_cast<float>(INTERPOLATION_MARGIN_SAMPLES);
    return juce::jlimit(static_cast<float>(INTERPOLATION_MARGIN_SAMPLES),
                        maximumDelay,
                        std::isfinite(delaySamples) ? delaySamples : maximumDelay);
}

float Resochord::clampEffectiveFrequency(float frequencyHz) const
{
    const float sampleRate = static_cast<float>(std::max(1.0, currentSampleRate));
    const float maximumFrequency = std::max(
        MIN_SUPPORTED_FREQUENCY_HZ,
        sampleRate / static_cast<float>(INTERPOLATION_MARGIN_SAMPLES));
    const float safeFrequency = std::isfinite(frequencyHz)
        ? frequencyHz
        : MIN_SUPPORTED_FREQUENCY_HZ;
    return juce::jlimit(MIN_SUPPORTED_FREQUENCY_HZ, maximumFrequency, safeFrequency);
}

void Resochord::initialisePitchState(CombFilter& comb)
{
    comb.effectiveFrequency = clampEffectiveFrequency(comb.effectiveFrequency);
    comb.smoothedLogFrequency = std::log(comb.effectiveFrequency);
    comb.targetLogFrequency = comb.smoothedLogFrequency;
    comb.delaySamples = clampDelaySamples(comb,
        static_cast<float>(currentSampleRate) / comb.effectiveFrequency);
    comb.crossfadeFromDelaySamples = comb.delaySamples;
    comb.crossfadeToDelaySamples = comb.delaySamples;
    comb.pitchCrossfadeMix = 1.0f;
    comb.pitchCrossfadeActive = false;
    comb.pitchStateInitialised = !comb.delayBuffer[0].empty();
    comb.pitchMoving = false;
    comb.pitchSmoothingCacheValid = false;
    updateStringDelay(comb);
}

void Resochord::setEffectiveFrequencyTarget(CombFilter& comb, float frequencyHz)
{
    const float newFrequency = clampEffectiveFrequency(frequencyHz
        * (negativePitchCompensation && combMode == CombMode::Negative ? 2.0f : 1.0f));
    const float newTargetLog = std::log(newFrequency);
    comb.effectiveFrequency = newFrequency;

    if (!comb.feedbackCalibrationValid && !comb.usesExplicitT60)
        calibrateLegacyFeedback(comb);

    if (!comb.pitchStateInitialised)
    {
        comb.targetLogFrequency = newTargetLog;
        return;
    }

    if (std::fabs(newTargetLog - comb.targetLogFrequency) < 1.0e-7f)
        return;
    comb.pitchSmoothingCacheValid = false;
    comb.pitchMoving = true;

    const float semitonesPerNaturalLog = 12.0f / std::log(2.0f);

    if (comb.pitchCrossfadeActive)
    {
        const float targetMoveSemitones = std::fabs(
            newTargetLog - comb.targetLogFrequency) * semitonesPerNaturalLog;
        if (targetMoveSemitones < SMALL_PITCH_CHANGE_SEMITONES)
        {
            comb.targetLogFrequency = newTargetLog;
            comb.crossfadeToDelaySamples = clampDelaySamples(
                comb, static_cast<float>(currentSampleRate) / newFrequency);
            return;
        }
    }

    const float currentDelay = clampDelaySamples(comb, getPitchTransitionDelay(comb));
    const float currentFrequency = static_cast<float>(currentSampleRate) / currentDelay;
    const float jumpSemitones = std::fabs(
        newTargetLog - std::log(currentFrequency)) * semitonesPerNaturalLog;
    comb.targetLogFrequency = newTargetLog;

    if (jumpSemitones >= SMALL_PITCH_CHANGE_SEMITONES)
    {
        comb.stringTap[1].previousInput = comb.stringTap[0].previousInput;
        comb.stringTap[1].previousOutput = comb.stringTap[0].previousOutput;
        comb.crossfadeFromDelaySamples = currentDelay;
        comb.crossfadeToDelaySamples = clampDelaySamples(
            comb, static_cast<float>(currentSampleRate) / newFrequency);
        comb.pitchCrossfadeMix = 0.0f;
        comb.secondTapPrimed = false;
        comb.pitchCrossfadeActive = true;
        comb.delaySamples = currentDelay;
        comb.smoothedLogFrequency = std::log(currentFrequency);
    }
    updateStringDelay(comb);
    // Small moves are picked up by advancePitchState()'s one-pole smoother.
}

bool Resochord::advancePitchState(CombFilter& comb)
{
    if (!comb.pitchStateInitialised)
        return false;

    bool delayChanged = false;
    if (comb.pitchCrossfadeActive)
    {
        comb.secondTapPrimed = true;
        comb.pitchSmoothingCacheValid = false;
        comb.pitchCrossfadeMix = std::min(
            1.0f, comb.pitchCrossfadeMix + pitchCrossfadeIncrement);
        comb.delaySamples = clampDelaySamples(comb, getPitchTransitionDelay(comb));
        delayChanged = true;

        if (comb.pitchCrossfadeMix >= 1.0f)
        {
            comb.stringTap[0].previousInput = comb.stringTap[1].previousInput;
            comb.stringTap[0].previousOutput = comb.stringTap[1].previousOutput;
            comb.pitchCrossfadeActive = false;
            comb.delaySamples = clampDelaySamples(comb, comb.crossfadeToDelaySamples);
            comb.smoothedLogFrequency = comb.targetLogFrequency;
            comb.pitchMoving = false;
        }
    }
    else
    {
        const float logError = comb.targetLogFrequency - comb.smoothedLogFrequency;
        if (std::fabs(logError) < 1.0e-7f)
        {
            comb.smoothedLogFrequency = comb.targetLogFrequency;
            comb.pitchMoving = false;
        }
        else
        {
            const float previousLogFrequency = comb.smoothedLogFrequency;
            comb.smoothedLogFrequency += pitchSmoothingCoeff * logError;
            // A float smoother can stall before the residual reaches 1e-7.
            // Preserve that exact pitch; do not rebuild identical exp/tan coefficients forever.
            if (!comb.pitchSmoothingCacheValid || comb.smoothedLogFrequency != previousLogFrequency)
            {
                const float smoothedFrequency = std::exp(comb.smoothedLogFrequency);
                comb.delaySamples = clampDelaySamples(comb,
                    static_cast<float>(currentSampleRate) / smoothedFrequency);
                delayChanged = true;
                comb.pitchSmoothingCacheValid = true;
            }
            else
            {
                comb.pitchMoving = false;
            }
        }
    }

    if (delayChanged)
    {
        updateFeedbackGain(comb);
        updateStringDelay(comb);
    }
    return delayChanged;
}

void Resochord::advancePositionState(CombFilter& comb) noexcept
{
    auto smooth = [this](float current, float target) noexcept
    {
        const float error = target - current;
        if (std::fabs(error) < 1.0e-6f)
            return target;
        return current + positionSmoothingCoeff * error;
    };

    comb.outputPosition = smooth(
        comb.outputPosition, comb.targetOutputPosition);
}

void Resochord::calibrateLegacyFeedback(CombFilter& comb)
{
    const float control = juce::jlimit(0.0f, 0.99f, comb.feedbackControl);
    comb.feedbackControl = control;
    comb.feedbackCalibrationValid = true;

    if (control <= 0.0f)
    {
        comb.targetT60Seconds = 0.0f;
        comb.feedbackGain = 0.0f;
        return;
    }

    const float referenceDelaySamples = clampDelaySamples(comb,
        static_cast<float>(currentSampleRate)
            / clampEffectiveFrequency(comb.effectiveFrequency));
    const float delaySeconds = referenceDelaySamples
        / static_cast<float>(std::max(1.0, currentSampleRate));

    // Invert g = 10^(-3 * delaySeconds / T60).  This makes the compatibility
    // setter sound identical at the calibration pitch, then keeps T60 stable
    // when pitch changes later.
    comb.targetT60Seconds = std::clamp(
        -3.0f * delaySeconds / std::log10(control), 0.001f, 60.0f);
    updateFeedbackGain(comb);
}

void Resochord::updateFeedbackGain(CombFilter& comb)
{
    if (!comb.feedbackCalibrationValid || comb.targetT60Seconds <= 0.0f)
    {
        comb.feedbackGain = 0.0f;
        comb.cachedFeedbackPeriod = -1.0f;
        return;
    }

    const float period = clampDelaySamples(comb, getPitchTransitionDelay(comb));
    if (period == comb.cachedFeedbackPeriod && comb.targetT60Seconds == comb.cachedFeedbackT60)
        return;
    comb.cachedFeedbackPeriod = period;
    comb.cachedFeedbackT60 = comb.targetT60Seconds;
    const float delaySeconds = period / static_cast<float>(std::max(1.0, currentSampleRate));
    const float exponent = std::log(0.001f) * delaySeconds / comb.targetT60Seconds;
    comb.feedbackGain = juce::jlimit(0.0f, MAX_FEEDBACK_GAIN, std::exp(exponent));
}

void Resochord::updateDampingCoefficient(int combIdx)
{
    if (combIdx >= 0 && combIdx < MAX_COMBS)
    {
        auto& comb = combs[static_cast<std::size_t>(combIdx)];
        if (comb.dampingFreq != comb.cachedDampingFrequency)
        {
            comb.cachedDampingFrequency = comb.dampingFreq;
            dampingCoeff[combIdx] = std::exp(
                -2.0f * juce::MathConstants<float>::pi * comb.dampingFreq
                / static_cast<float>(currentSampleRate));
        }
        updateStringCoefficients(combIdx);
    }
}

void Resochord::setExciteAir(float amount) noexcept
{
    exciteAir = std::isfinite(amount) ? std::clamp(amount, 0.0f, 1.0f) : 0.0f;
}

void Resochord::setStringLoop(bool enabled) noexcept { stringLoop = enabled; }

void Resochord::setBuzz(float amount) noexcept
{
    buzz = std::isfinite(amount) ? std::clamp(amount, 0.0f, 1.0f) : 0.0f;
}

void Resochord::setEvenLevel(float amount) noexcept
{
    evenLevel = std::isfinite(amount) ? std::clamp(amount, 0.0f, 1.0f) : 0.0f;
}

void Resochord::setShimmer(float amount) noexcept
{
    shimmer = std::isfinite(amount) ? std::clamp(amount, 0.0f, 1.0f) : 0.0f;
}

void Resochord::setChordTable(int tableIndex) noexcept
{
    // 0 = legacy interval steps; 1..19 = kChordTables entries.
    chordTable = std::clamp(tableIndex, 0, static_cast<int>(kChordTables.size()));
}

void Resochord::setOutputGuard(bool enabled) noexcept
{
    outputGuard = enabled;
}

void Resochord::setBow(float amount) noexcept
{
    bow = std::isfinite(amount) ? std::clamp(amount, 0.0f, 1.0f) : 0.0f;
}

void Resochord::setBowPressure(float pressure) noexcept
{
    bowPressure = std::isfinite(pressure) ? std::clamp(pressure, 0.0f, 1.0f) : 0.5f;
}

void Resochord::setStringDetuneSensitivity(float depth) noexcept
{
    detuneSensitivity = std::isfinite(depth) ? std::clamp(depth, 0.0f, 1.0f) : 0.0f;
    for (int i = 0; i < MAX_COMBS; ++i)
        sensitivityCents[(size_t) i] = detuneSensitivity
            * kDetuneSensitivities[(size_t) i] * 100.0f;
}

float Resochord::tptLowpass(float input, float coefficient, float& state) noexcept
{
    // Trapezoidal one-pole integrator: v=G*(x-s), y=v+s, s'=y+v.
    // G=tan(pi*fc/fs)/(1+tan(pi*fc/fs)), state owns the integrator history.
    const float v = coefficient * (input - state);
    const float output = v + state;
    state = output + v;
    return output;
}

float Resochord::shapeExcitation(CombFilter& comb, int channel, float input) noexcept
{
    // Unity shortcut: with Air and Shimmer fully off both shelves are exact
    // identity passes, so their per-sample state advance is skipped (the 20 ms
    // detail-gain ramp masks the stale state when they come back).
    float shaped = input;
    if (comb.airGain != 1.0f || comb.airCompensation != 1.0f)
    {
        const float low = tptLowpass(input, airShelfG, comb.airState[channel]);
        // High shelf before the resonator, with a unity path at Air=0.
        shaped = (input + (comb.airGain - 1.0f) * (input - low)) * comb.airCompensation;
    }
    // Shimmer sparkle band: a second, higher shelf above the Air band whose
    // gain also scales with damping darkness — the "darker damping, brighter
    // exciter" idea pushed one octave up. Unity path at Shimmer=0.
    if (comb.sparkleGain == 1.0f)
        return shaped;
    const float sparkleLow = tptLowpass(shaped, sparkleShelfG, comb.sparkleState[channel]);
    return shaped + (comb.sparkleGain - 1.0f) * (shaped - sparkleLow);
}

void Resochord::updateStringCoefficients(int combIndex)
{
    auto& comb = combs[static_cast<size_t>(combIndex)];
    const float rate = static_cast<float>(std::max(1.0, currentSampleRate));
    if (comb.stringCoefficientsValid && comb.cachedDamping == comb.dampingFreq
        && comb.cachedRate == rate && comb.cachedAir == exciteAir
        && comb.cachedShimmer == shimmer && comb.cachedPeriod == comb.delaySamples
        && comb.cachedSoftness == softness)
        return;
    comb.cachedDamping = comb.dampingFreq;
    comb.cachedRate = rate;
    comb.cachedAir = exciteAir;
    comb.cachedShimmer = shimmer;
    comb.cachedPeriod = comb.delaySamples;
    comb.cachedSoftness = softness;
    comb.stringCoefficientsValid = true;
    const float safeDamping = juce::jlimit(200.0f, 20000.0f, comb.dampingFreq);
    const float normalizedDamping = juce::jlimit(0.0f, 1.0f,
        (std::log(safeDamping) - std::log(800.0f)) / (std::log(18000.0f) - std::log(800.0f)));
    const float rt = juce::jlimit(0.0f, 1.0f, (normalizedDamping - 0.45f) / 0.55f);
    // Cache the former per-sample logarithms. The arithmetic is unchanged.
    comb.radiance = rt * rt * (3.0f - 2.0f * rt);
    comb.outputDrive = 1.0f + comb.radiance * 1.5f;
    comb.outputNormalisation = std::tanh(comb.outputDrive);
    const float g = std::tan(juce::MathConstants<float>::pi
        * std::min(safeDamping, rate * 0.45f) / rate);
    comb.stringLowpassG = g / (1.0f + g);
    const float darkness = std::sqrt(1.0f - normalizedDamping);
    // RHI-RE-001 SPEC-01: the damping-linked High-Shelf (2.4576 kHz,
    // 3+12·sqrt(d) dB) and its input compensation are the existing
    // Excite Air control. Softness must not override the user's Air setting;
    // its own mechanisms are the removed fixed low-pass, the linearised
    // loop/output, the Buzz low/mid saturation reduction and the always-on
    // 2/(1+L) normalisation.
    comb.targetAirGain = juce::Decibels::decibelsToGain(
        exciteAir * (3.0f + 12.0f * darkness));
    const float fullCompensation = 0.2f + 0.8f * std::pow(1.0f - 0.99f * darkness, 0.3f);
    comb.targetAirCompensation = 1.0f + exciteAir * (fullCompensation - 1.0f);
    // Shimmer sparkle shelf: up to +8 dB at 6.8 kHz when Shimmer is fully open
    // and the damping is dark, mirroring the Air shelf's darkness coupling one
    // band higher. Per-comb right-channel Buzz phase offset for decorrelation.
    comb.targetSparkleGain = juce::Decibels::decibelsToGain(shimmer * 8.0f * darkness);
    comb.buzzPhaseOffset = 0.35 + 0.08 * combIndex;
    // T60 loop-loss compensation at the fundamental (RHI-RE-001): with the
    // String Loop model engaged, the TPT lowpass and the 2 Hz DC blocker
    // attenuate f0 on every round trip, so the calibrated T60 would fall
    // short (badly for high strings under dark damping). Measure |H(f0)| of
    // the exact discrete sections — trapezoidal LP: G(1+z^-1)/(1-(1-2G)z^-1),
    // and stringFiltered = y - LP_dc(y) gives |H_hp| = |1 - H_dc| — then raise
    // the loop gain by 1/|H(f0)|. processCombSample blends this boost with the
    // loop mix and clamps to MAX_FEEDBACK_GAIN, so the loop stays contractive
    // and String Loop Off reproduces the exact legacy gain.
    comb.loopDrive = 0.8f + comb.radiance * 0.7f;
    {
        const double period = std::max(2.0, static_cast<double>(comb.delaySamples));
        const double w = juce::MathConstants<double>::twoPi / period;
        const double cosW = std::cos(w);
        const double sinW = std::sin(w);
        auto section = [](double g, double c, double s, double& mag2, double& re)
        {
            const double a = 1.0 - 2.0 * g;
            const double numRe = g * (1.0 + c);
            const double numIm = -g * s;
            const double denRe = 1.0 - a * c;
            const double denIm = -a * s;
            const double den2 = denRe * denRe + denIm * denIm;
            mag2 = (numRe * numRe + numIm * numIm) / den2;
            re = (numRe * denRe + numIm * denIm) / den2;
        };
        double lp2 = 0.0, lpRe = 0.0, dc2 = 0.0, dcRe = 0.0;
        section(comb.stringLowpassG, cosW, sinW, lp2, lpRe);
        section(stringDcG, cosW, sinW, dc2, dcRe);
        const double hp2 = 1.0 + dc2 - 2.0 * dcRe;   // |1 - H_dc|^2
        const double loss2 = std::max(1.0e-12, lp2 * hp2);
        const double compensation = 1.0 / std::sqrt(loss2);
        comb.loopGainBoost = static_cast<float>(juce::jlimit(0.0, 8.0, compensation)) - 1.0f;
    }
    updateStringDelay(comb);
}

void Resochord::updateStringDelay(CombFilter& comb)
{
    if (comb.delayBuffer[0].empty()) return;
    auto configure = [this, &comb](CombFilter::AllpassTap& tap, float period)
    {
        // Tune the loop phase at f0, rather than copying a fixed -0.7 sample
        // correction: the one-pole delay depends on BOTH pitch and cutoff.
        const double omega = juce::MathConstants<double>::twoPi / static_cast<double>(period);
        const double tangent = std::tan(omega * 0.5);
        const double lowG = static_cast<double>(comb.stringLowpassG)
            / std::max(1.0e-12, 1.0 - static_cast<double>(comb.stringLowpassG));
        const double dcG = static_cast<double>(stringDcG)
            / std::max(1.0e-12, 1.0 - static_cast<double>(stringDcG));
        const double filterPhaseDelay = (std::atan(tangent / std::max(1.0e-12, lowG))
            - std::atan(dcG / tangent)) / omega;
        const double delay = clampDelaySamples(comb, static_cast<float>(period - filterPhaseDelay));
        int integer = static_cast<int>(std::floor(delay));
        double fraction = delay - integer;
        // Keep the fractional section away from a near-unit pole when the
        // desired fraction approaches zero. Transfer one sample from the
        // integer delay to the allpass, whose DC delay lies in [0.5,1.5).
        if (fraction < 0.5) { --integer; fraction += 1.0; }
        const double fractionalTangent = std::tan(omega * fraction * 0.5);
        tap.integerDelay = integer;
        // H(z)=(a+z^-1)/(1+a*z^-1), |H|=1. This coefficient gives exactly
        // -omega*fraction phase at f0, and approaches Thiran as omega→0.
        tap.coefficient = static_cast<float>((tangent - fractionalTangent)
            / (tangent + fractionalTangent));
    };
    configure(comb.stringTap[0], comb.pitchCrossfadeActive ? comb.crossfadeFromDelaySamples : comb.delaySamples);
    configure(comb.stringTap[1], comb.pitchCrossfadeActive ? comb.crossfadeToDelaySamples : comb.delaySamples);
}

float Resochord::readStringDelay(CombFilter& comb, int channel) noexcept
{
    const auto& buffer = comb.delayBuffer[channel];
    if (buffer.empty()) return 0.0f;
    const float advance = comb.morphDelayAdvance;
    auto read = [&comb, &buffer, channel, advance](CombFilter::AllpassTap& tap, bool prime)
    {
        const auto size = static_cast<int>(buffer.size());
        const float offset = advance == 0.0f ? 0.0f
            : std::clamp(advance, static_cast<float>(tap.integerDelay - size + 2),
                         static_cast<float>(tap.integerDelay - 2));
        const int truncation = static_cast<int>(offset);
        const int integerAdvance = truncation - (offset < static_cast<float>(truncation) ? 1 : 0);
        const float fraction = offset - static_cast<float>(integerAdvance);
        const int index = wrapDelayIndex(comb.writeIndex[channel] - tap.integerDelay + integerAdvance, size);
        float input = buffer[static_cast<std::size_t>(index)];
        if (fraction != 0.0f)
        {
            const int next = index + 1 == size ? 0 : index + 1;
            input += fraction * (buffer[static_cast<std::size_t>(next)] - input);
        }
        if (prime)
        {
            tap.previousInput[channel] = input;
            tap.previousOutput[channel] = input;
        }
        const float output = tap.coefficient * input + tap.previousInput[channel]
            - tap.coefficient * tap.previousOutput[channel];
        tap.previousInput[channel] = input;
        tap.previousOutput[channel] = output;
        return output;
    };
    const float first = read(comb.stringTap[0], false);
    if (continuousModel && !comb.pitchCrossfadeActive)
        return first;
    const float second = read(comb.stringTap[1], continuousModel && !comb.secondTapPrimed);
    if (!comb.pitchCrossfadeActive) return first;
    const float mix = comb.pitchCrossfadeMix;
    return first + (second - first) * mix * mix * (3.0f - 2.0f * mix);
}
