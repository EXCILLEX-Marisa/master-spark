// Paired in-process CPU ablation for the Resochord engine.
//
// Variants are interleaved round-robin inside one process so machine drift
// (turbo, background load) cancels; each round renders the same deterministic
// stimulus through a freshly prepared engine and measures wall time with the
// high-resolution counter. Reports median nanoseconds per sample.
#include "dsp/Resochord.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
    struct Variant
    {
        const char* name;
        float softness;
        float buzz;
        float shimmer;
        float evenLevel;
        float exciteAir;
        bool stringLoop;
        bool minimal;
    };

    const Variant variants[] {
        {"owner_s0", 0.0f, 0.87f, 1.0f, 0.52f, 0.7f, true, false},
        {"owner_s1", 1.0f, 0.87f, 1.0f, 0.52f, 0.7f, true, false},
        {"no_buzz", 0.0f, 0.00f, 1.0f, 0.52f, 0.7f, true, false},
        {"no_shimmer", 0.0f, 0.87f, 0.0f, 0.52f, 0.7f, true, false},
        {"no_even", 0.0f, 0.87f, 1.0f, 0.00f, 0.7f, true, false},
        {"no_air", 0.0f, 0.87f, 1.0f, 0.52f, 0.0f, true, false},
        {"no_stringloop", 0.0f, 0.87f, 1.0f, 0.52f, 0.7f, false, false},
        {"minimal_3string", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, true},
    };

    void configure(const Variant& variant, Resochord& engine)
    {
        engine.setActiveCombCount(variant.minimal ? 3 : 6);
        engine.setDryWet(1.0f);
        engine.setSoftness(variant.softness);
        engine.setBuzz(variant.buzz);
        engine.setShimmer(variant.shimmer);
        engine.setEvenLevel(variant.evenLevel);
        engine.setExciteAir(variant.exciteAir);
        engine.setStringLoop(variant.stringLoop);
        engine.setStrike(0.0f);
        engine.setBow(0.0f);
        const int strings = variant.minimal ? 3 : 6;
        for (int i = 0; i < Resochord::MAX_COMBS; ++i)
        {
            engine.setCombEnabled(i, i < strings);
            engine.setCombLevel(i, 1.0f);
            engine.setCombFeedback(i, 0.97f);
            engine.setCombDamping(i, 11190.0f);
            static constexpr float freqs[6] { 130.81f, 164.81f, 196.0f, 246.94f, 293.66f, 369.99f };
            engine.setCombFrequency(i, freqs[i]);
        }
    }

    float stimulus(int position) noexcept
    {
        // Deterministic quiet pad: three partials plus a touch of noise, the
        // same for every variant and round.
        const double time = position / 48000.0;
        constexpr double twoPi = 6.283185307179586;
        const double noise = std::sin(position * 12.9898) * 43758.5453
            - std::floor(std::sin(position * 12.9898) * 43758.5453);
        return static_cast<float>(0.015 * (std::sin(twoPi * 130.81 * time)
            + std::sin(twoPi * 164.81 * time) + std::sin(twoPi * 196.0 * time))
            + 0.004 * (noise - 0.5));
    }

    double renderSeconds(const Variant& variant, int seconds)
    {
        Resochord engine;
        configure(variant, engine);
        engine.prepare(48000.0, 128);
        juce::AudioBuffer<float> block(2, 128);
        juce::MidiBuffer midi;
        const int total = seconds * 48000;
        const auto began = std::chrono::steady_clock::now();
        for (int start = 0; start < total; start += 128)
        {
            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < 128; ++sample)
                    block.setSample(channel, sample, stimulus(start + sample));
            engine.process(block, midi);
        }
        const auto ended = std::chrono::steady_clock::now();
        return std::chrono::duration<double>(ended - began).count();
    }
}

int main()
{
    constexpr int rounds = 6;
    constexpr int seconds = 1;
    std::vector<std::vector<double>> times(std::size(variants));
    for (int round = 0; round < rounds; ++round)
    {
        for (size_t index = 0; index < std::size(variants); ++index)
        {
            const size_t rotated = (index + (size_t) round) % std::size(variants);
            times[rotated].push_back(renderSeconds(variants[rotated], seconds));
        }
    }

    const size_t baseline = 0;
    constexpr double budgetNs = 1.0e9 / 48000.0;
    std::printf("%-18s %12s %12s %8s\n", "variant", "ns/sample", "x realtime", "vs s0");
    for (size_t index = 0; index < std::size(variants); ++index)
    {
        auto sorted = times[index];
        std::sort(sorted.begin(), sorted.end());
        const double median = sorted[sorted.size() / 2];
        const double perSample = median / (seconds * 48000.0) * 1.0e9;
        const double base = [&]
        {
            auto baseTimes = times[baseline];
            std::sort(baseTimes.begin(), baseTimes.end());
            return baseTimes[baseTimes.size() / 2] / (seconds * 48000.0) * 1.0e9;
        }();
        std::printf("%-18s %12.1f %12.1f %8.2f\n", variants[index].name,
            perSample, budgetNs / perSample, perSample / base);
    }
    std::printf("\nmedians of %d interleaved rounds x %ds renders each\n", rounds, seconds);
    return 0;
}
