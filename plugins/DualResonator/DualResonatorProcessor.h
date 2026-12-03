#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "dsp/Resochord.h"
#include "dsp/ModalSynth.h"
#include "dsp/OutputLimiter.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

/** Parallel resonators with shared excitation and independent MIDI tuning.
    APVTS owns the cached parameter values. Engine endpoints can sleep. */
class DualResonatorProcessor final : public juce::AudioProcessor
{
public:
    static constexpr float resochordInputGain = .25f;
    DualResonatorProcessor();
    const juce::String getName() const override { return JucePlugin_Name; }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // Host bounce sizing: floor 60 s keeps the ModalSynth Freeze regime
    // covered without per-block oscillation, the ceiling tracks the loudest
    // enabled Resochord string (bounded at 120 s inside the engine).
    double getTailLengthSeconds() const override
    {
        return (double) std::ceil(std::max(resochord_.getTailTimeSeconds(), 60.0f));
    }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    static constexpr int editorWidth = 1080, editorHeight = 720;
    struct EditorPreferences { int skin = 0, width = editorWidth, height = editorHeight; };
    EditorPreferences getEditorPreferences() const noexcept;
    void setEditorPreferences(EditorPreferences, bool notifyHost = true);
    void getPresetInformation(juce::MemoryBlock&);
    bool setPresetInformation(const void*, int);
    juce::AudioProcessorParameter* getBypassParameter() const override;

    static juce::Identifier stateType() { return "MiawyResonatorState"; }

    // UI readout: each string's effective frequency, written relaxed on the
    // audio thread once per block, read from the timer-driven editor.
    float getStringHz(int combIndex) const
    {
        return (combIndex >= 0 && combIndex < 6)
            ? uiStringHz_[(size_t) combIndex].load(std::memory_order_relaxed) : 0.0f;
    }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    // UI telemetry (P3). Written relaxed on the audio thread from values it already computes;
    // never feeds back into processing, so output stays bit-identical with or without an editor.
    struct Telemetry
    {
        float peak[2] {};          // max |output| since the previous read, per channel
        float gainReductionDb = 0; // deepest limiter reduction since the previous read (<= 0)
        bool resochordAwake = true, modalAwake = true, bypassed = false;
        int lastNote = -1, lastVelocity = 0;   // most recent note-on (velocity 1..127)
        float load = 0;            // callback time / buffer duration, 0..1+
        std::array<float, 6> stringPeak {};    // Resochord per-string loop peak since the previous read
    };
    Telemetry readTelemetry() noexcept;      // message thread; resets the peak/GR accumulators
    static constexpr int scopeLength = 1024; // mono output, decimated by scopeDecimation
    static constexpr int scopeDecimation = 8;
    int readScope(float* destination, int count) const noexcept;   // newest last; returns samples written

private:
    bool restoreState(const void*, int, bool restoreEditor);
    std::atomic<int> editorSkin_ {0}, editorWidth_ {editorWidth}, editorHeight_ {editorHeight};
    // Each product adapter binds only its engine's parameters once. There is
    // no String construction or APVTS lookup inside the audio callback.
    void cacheResochordParameters();
    void cacheModalParameters();
    void syncResochordParameters();
    void syncModalParameters();
    float resochordValue(size_t index) const noexcept { return resochordParameters_[index]->load(std::memory_order_relaxed); }
    float modalValue(size_t index) const noexcept { return modalParameters_[index]->load(std::memory_order_relaxed); }
    std::array<std::atomic<float>*, 80> resochordParameters_ {};
    std::array<std::atomic<float>*, 40> modalParameters_ {};
    std::atomic<float>* blendParameter_ = nullptr;
    std::atomic<float>* mixParameter_ = nullptr;
    std::atomic<float>* outputParameter_ = nullptr;
    std::atomic<float>* bypassParameter_ = nullptr;
    std::atomic<float>* modelPositionParameter_ = nullptr;
    std::atomic<float>* modelRailParameter_ = nullptr;
    std::atomic<float>* classicDispersionParameter_ = nullptr;
    std::atomic<float>* modelExtensionParameter_ = nullptr;
    std::atomic<float>* limiterParameter_ = nullptr;
    OutputLimiter limiter_;
    std::atomic<bool> resetRequested_ { false };
    Resochord resochord_;
    // Independent, always-running loops retain their tails during model morphs.
    // All delay and work buffers are allocated in prepareToPlay, not process.
    ModalSynth modal_;
    std::array<std::atomic<float>, 6> uiStringHz_ {};
    // Telemetry accumulators: single writer (audio thread), single reader (message thread).
    std::array<std::atomic<float>, 2> uiPeak_ {};
    std::array<std::atomic<float>, 6> uiStringPeak_ {};
    std::atomic<float> uiMinLimiterGain_ { 1.0f };
    std::atomic<bool> uiResochordAwake_ { true }, uiModalAwake_ { true }, uiBypassed_ { false };
    std::atomic<int> uiLastNote_ { -1 }, uiLastVelocity_ { 0 };
    std::array<std::atomic<float>, scopeLength> uiScope_ {};
    std::atomic<int> uiScopeWrite_ { 0 };
    int scopePhase_ = 0;
    juce::AudioProcessLoadMeasurer loadMeasurer_;
    void publishTelemetry(const juce::AudioBuffer<float>&, const juce::MidiBuffer&, int channels, float minLimiterGain) noexcept;
    juce::AudioBuffer<float> resochordWet_, modalWet_;
    enum class ExciterTarget { ModalSynth, Resochord, Both };
    struct Excitation
    {
        std::atomic<float>* midi = nullptr;
        std::atomic<float>* audioWithMidi = nullptr;
        std::atomic<float>* target = nullptr;
        std::atomic<float>* articulation = nullptr;
        std::atomic<float>* pitched = nullptr;
        std::atomic<float>* hammer = nullptr;
        std::atomic<float>* hardness = nullptr;
        ms::dsp::StrikeExciter strike;
        ms::dsp::SustainExciter sustain;
        juce::AudioBuffer<float> force;
        juce::SmoothedValue<float> toResochord {0}, toModal {0};
        bool midiActive = false, sustaining = false;
        void prepare(double rate, int capacity);
        void reset() noexcept;
        void render(const juce::MidiBuffer&, int start, int count, bool driveResochord, bool driveModal);
    };
    Excitation excitation_;
    juce::SmoothedValue<float> blend_ { 0.5f }, mix_ { 0.5f };
    juce::SmoothedValue<float> outputGain_ { 1.0f }, bypassMix_ { 1.0f };
    int capacity_ = 0;
    // 0.6.22 mode-morph dormancy: engines whose convex mode weight stays
    // below epsilon are skipped; after this many consecutive idle blocks a
    // frozen engine is cleared so a much-later morph cannot resurrect a
    // stale tail. Short excursions keep their state for seamless morph-back.
    void process(juce::AudioBuffer<float>&, juce::MidiBuffer&, bool hostBypassed);
    void clearMidiState() noexcept;
    friend struct ResonatorMaturityAccess;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DualResonatorProcessor)
};

namespace dualresonator
{
void addResochordParameters(std::vector<std::unique_ptr<juce::RangedAudioParameter>>&);
void addModalParameters(std::vector<std::unique_ptr<juce::RangedAudioParameter>>&);
void addResochordEnhancements(std::vector<std::unique_ptr<juce::RangedAudioParameter>>&);
}
