#include "StringResonator.h"
#include "ScaleQuantizer.h"
#include <cmath>

void StringResonator::prepare(double sampleRate)
{
    currentSampleRate = sampleRate;
    for (int s = 0; s < MAX_STRINGS; ++s)
        strings[s].init(STRING_DELAY_SIZE);
}

void StringResonator::reset() noexcept
{
    inharmonicRng[0].setSeed(123);
    inharmonicRng[1].setSeed(456);
    for (int s = 0; s < MAX_STRINGS; ++s)
        strings[s].reset();
}

float StringResonator::frequencyHz(int index) const noexcept
{
    return index >= 0 && index < activeStrings ? strings[static_cast<size_t>(index)].frequency : 0.0f;
}

// ============================================================================
// String 子模式 — DelayLine / DampingFilter / StringVoice 实现
// ============================================================================

float StringResonator::DelayLine::readHermite(int channel, float delaySamples) const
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

float StringResonator::DelayLine::read(int channel, float delaySamples) const
{
    const int bufSize = static_cast<int>(buffer[channel].size());
    int readIdx = writeIndex[channel] - static_cast<int>(std::round(delaySamples));
    readIdx = readIdx % bufSize;
    if (readIdx < 0) readIdx += bufSize;
    return buffer[channel][readIdx];
}

float StringResonator::DampingFilter::process(int channel, float input)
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

void StringResonator::DampingFilter::configure(float dampCoeff, float bright, float cutoffNorm)
{
    dampingCoeff = std::clamp(dampCoeff, 0.0f, 0.9999f);
    brightness   = std::clamp(bright,    0.0f, 1.0f);
    iirFreq      = std::clamp(cutoffNorm * 2.0f, 0.0f, 0.999f);
}

void StringResonator::DampingFilter::reset()
{
    prevInput.fill(0.0f);
    iirLP.fill(0.0f);
}

void StringResonator::StringVoice::init(int delaySize)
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

void StringResonator::StringVoice::reset()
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
// Strings 子模式（0.6.21 合并原 Sympathetic + Inharmonic）
// 一根色散主弦（allpass 色散 + 弯桥 + 色散噪声，inharmonicity 全参数生效）
// 耦合驱动一组共鸣弦（semitone 展开调弦）——一根演奏弦带一套共鸣弦的物理结构。
// ============================================================================

void StringResonator::process(juce::AudioBuffer<float>& buffer,
                              const juce::AudioBuffer<float>& dryBuffer,
                              int numChannels, int numSamples, const Settings& settings,
                              const ScaleQuantizer* quantizer)
{
    const auto& [baseFrequency, globalDecay, brightnessParam, spreadParam, inharmonicity,
                 currentVelocity, outputGain, dryWet] = settings;
    // 共鸣弦相对于主弦的半音偏移（围绕基频的八度/五度展开）
    static const float semitoneOffsets[MAX_STRINGS] = {
        0.0f, -12.0f, -7.02f, 7.02f, 12.0f, 5.0f, 19.02f
    };
    activeStrings = MAX_STRINGS;

    float effectiveBaseFreq = baseFrequency;
    if (quantizer != nullptr)
        effectiveBaseFreq = quantizer->quantize(baseFrequency);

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
        if (quantizer != nullptr)
            freq = quantizer->quantize(freq);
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
