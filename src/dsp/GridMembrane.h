#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cstdint>

/** Masked circular membrane with a Dirichlet boundary and two mirrored pickups. */
class GridMembrane
{
public:
    struct Settings
    {
        float frequency;
        float decay;
        float inharmonicity;
        float excitationPosition;
        float listeningPosition;
        float velocity;
        float gain;
        float mix;
        bool frozen;
    };

    void prepare(double sampleRate);
    void reset() noexcept;
    void setHitY(float y);
    void process(juce::AudioBuffer<float>& buffer, const juce::AudioBuffer<float>& dryBuffer,
                 int numChannels, int numSamples, const Settings& settings);
    float fundamentalHz() const noexcept { return gridF1; }

private:
    double currentSampleRate = 48000.0;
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

    friend struct ResonatorMaturityAccess;
};
