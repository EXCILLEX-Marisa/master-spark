#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <vector>

class ScaleQuantizer;

/** Dispersive primary string driving a bank of sympathetic strings. */
class StringResonator
{
public:
    struct Settings
    {
        float frequency;
        float decay;
        float brightness;
        float spread;
        float inharmonicity;
        float velocity;
        float gain;
        float mix;
    };

    void prepare(double sampleRate);
    void reset() noexcept;
    void setPipeMode(bool enabled) noexcept { pipeMode = enabled; }
    void process(juce::AudioBuffer<float>& buffer, const juce::AudioBuffer<float>& dryBuffer,
                 int numChannels, int numSamples, const Settings& settings,
                 const ScaleQuantizer* quantizer);
    int resonanceCount() const noexcept { return activeStrings; }
    float frequencyHz(int index) const noexcept;

private:
    static constexpr int NUM_CHANNELS = 2;
    double currentSampleRate = 48000.0;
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
    // Independent reproducible noise state for each instance and channel.
    std::array<juce::Random, NUM_CHANNELS> inharmonicRng {{juce::Random(123),juce::Random(456)}};
    bool pipeMode = false;  // 极性反转（仅 String 子模式）

    friend struct ResonatorMaturityAccess;
};
