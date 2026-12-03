#include "DualResonatorProcessor.h"
#include "DualResonatorEditor.h"
#include "dsp/ResochordModel.h"

DualResonatorProcessor::DualResonatorProcessor()
    : AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, stateType(), createParameterLayout())
{
    cacheResochordParameters();
    cacheModalParameters();
    blendParameter_ = apvts.getRawParameterValue("blend");
    mixParameter_ = apvts.getRawParameterValue("mix");
    outputParameter_ = apvts.getRawParameterValue("outputDb");
    bypassParameter_ = apvts.getRawParameterValue("bypass");
    modelPositionParameter_ = apvts.getRawParameterValue("reso_combMode");
    modelRailParameter_ = apvts.getRawParameterValue("reso_modelPosition");
    classicDispersionParameter_ = apvts.getRawParameterValue("reso_classicDispersion");
    modelExtensionParameter_ = apvts.getRawParameterValue("reso_modelExtension");
    limiterParameter_ = apvts.getRawParameterValue("reso_outGuard");
    excitation_.midi = apvts.getRawParameterValue("modal_exciter");
    excitation_.audioWithMidi = apvts.getRawParameterValue("exciter_audio_when_midi");
    excitation_.target = apvts.getRawParameterValue("exciter_target");
    excitation_.articulation = apvts.getRawParameterValue("exciter_articulation");
    excitation_.pitched = apvts.getRawParameterValue("modal_excPitch");
    excitation_.hammer = apvts.getRawParameterValue("modal_hammer");
    excitation_.hardness = apvts.getRawParameterValue("modal_hardness");
    setLatencySamples(0);
}

juce::AudioProcessorValueTreeState::ParameterLayout DualResonatorProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"blend", 1}, "Blend", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"mix", 1}, "Dry/Wet", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"outputDb", 1}, "Output (dB)", juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bypass", 1}, "Bypass", false));
    // 0.6.5 多体耦合：Series 把弦输出经琴桥滤波喂给木身（模态库），Parallel
    // 保持两引擎并联混音的历史行为（逐位不变）。
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"routing", 1}, "Routing", juce::StringArray{"Parallel", "Series (Strings -> Body)"}, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"bridge", 1}, "Bridge Coupling", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"bodyGain", 1}, "Body Level", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.65f));
    dualresonator::addResochordParameters(params);
    dualresonator::addModalParameters(params);
    // Append after all 0.4.0 parameters, retaining existing host indices.
    dualresonator::addResochordEnhancements(params);
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"exciter_audio_when_midi", 1}, "Audio With MIDI Exciter", true));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"exciter_target", 1}, "Exciter Target", juce::StringArray{"ModalSynth", "Resochord", "Both"}, 0));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"exciter_articulation", 1}, "Exciter Articulation", juce::StringArray{"Strike", "Sustain"}, 0));
    // Retain the original Model parameter's normalized automation values.
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"reso_classicDispersion", 1}, "Resochord Classic Dispersion", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"reso_modelExtension", 1}, "Resochord Model Extension", juce::StringArray{"Off", "Coupled Strings"}, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"reso_modelPosition", 1}, "Resochord Model",
        juce::NormalisableRange<float>(ms::resochord::useLegacyModel, ms::resochord::lastModel), ms::resochord::useLegacyModel,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float value, int)
        {
            if (value < 0.0f) return juce::String("Legacy automation");
            const int left = static_cast<int>(value);
            const auto& names = ms::resochord::modelNames;
            const float ratio = value - static_cast<float>(left);
            return left == static_cast<int>(ms::resochord::lastModel) || ratio < 0.005f ? juce::String(names[left])
                : juce::String(names[left]) + " / " + names[left + 1] + " " + juce::String(ratio, 2);
        }).withValueFromStringFunction([](const juce::String& text)
        {
            if (text.equalsIgnoreCase("Legacy automation")) return ms::resochord::useLegacyModel;
            const auto& names = ms::resochord::modelNames;
            for (std::size_t i = 0; i < names.size(); ++i)
                if (text.trim().equalsIgnoreCase(names[i])) return static_cast<float>(i);
            return juce::jlimit(ms::resochord::useLegacyModel, ms::resochord::lastModel, text.getFloatValue());
        })));
    return {params.begin(), params.end()};
}

bool DualResonatorProcessor::isBusesLayoutSupported(const BusesLayout& layout) const
{
    const auto output = layout.getMainOutputChannelSet();
    return (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo())
        && output == layout.getMainInputChannelSet();
}

void DualResonatorProcessor::clearMidiState() noexcept
{
    resochord_.resetMidiState();
    modal_.resetMidiState();
    excitation_.reset();
}

void DualResonatorProcessor::Excitation::prepare(double rate, int capacity)
{
    force.setSize(2, capacity);
    strike.prepare(rate);
    sustain.prepare(rate);
    toResochord.reset(rate, 0.005);
    toModal.reset(rate, 0.005);
    reset();
}

void DualResonatorProcessor::Excitation::reset() noexcept
{
    strike.reset();
    sustain.reset();
    midiActive = false;
    toResochord.setCurrentAndTargetValue(0);
    toModal.setCurrentAndTargetValue(0);
}

void DualResonatorProcessor::Excitation::render(const juce::MidiBuffer& midiEvents, int start, int count,
                                                bool driveResochord, bool driveModal)
{
    auto event = midiEvents.findNextSamplePosition(start);
    auto* resochordForce = force.getWritePointer(0);
    auto* modalForce = force.getWritePointer(1);
    const bool pitchedPulse = pitched->load(std::memory_order_relaxed) > 0.5f;
    // Preserve the Modal strike scale. The continuous-force trims balance the
    // default string and body responses while leaving headroom for audio input.
    const float resochordGain = sustaining ? 0.15f : 0.25f / 30.0f;
    const float modalGain = sustaining ? 0.40f : 1.0f;
    for (int sample = 0; sample < count; ++sample)
    {
        while (event != midiEvents.cend() && (*event).samplePosition <= start + sample)
        {
            const auto message = (*event++).getMessage();
            if (message.isNoteOn())
            {
                if (sustaining) sustain.noteOn(message.getChannel(), message.getNoteNumber(), message.getFloatVelocity());
                else strike.trigger(message.getFloatVelocity(), ScaleQuantizer::midiToFreq(static_cast<float>(message.getNoteNumber())));
            }
            else if (sustaining && message.isNoteOff())
                sustain.noteOff(message.getChannel(), message.getNoteNumber());
            else if (message.isAllNotesOff() || message.isAllSoundOff())
            {
                if (sustaining) sustain.allNotesOff(message.getChannel());
                else strike.reset();
            }
        }
        const float value = sustaining ? sustain.next() : strike.next(pitchedPulse);
        // Advance routing even while an engine sleeps so no stale route is replayed on wake.
        const float r = toResochord.getNextValue(), m = toModal.getNextValue();
        if (driveResochord) resochordForce[sample] = std::clamp(value * resochordGain, -0.25f, 0.25f) * r;
        if (driveModal) modalForce[sample] = value * modalGain * m;
    }
}

void DualResonatorProcessor::prepareToPlay(double rate, int maximumBlockSize)
{
    capacity_ = juce::jmax(1, maximumBlockSize);
    resochordWet_.setSize(2, capacity_);
    modalWet_.setSize(2, capacity_);
    // Idle wet buffers hold arbitrary memory; clear them so a blend that
    // skips an unrendered engine can never meet a stale sample.
    resochordWet_.clear(); modalWet_.clear();
    excitation_.prepare(rate, capacity_);
    clearMidiState();
    // Install loaded pitches/positions before prepare resets streaming state.
    // Both engines process 100% wet; the plugin mixes dry exactly once.
    syncResochordParameters();
    syncModalParameters();
    modal_.setSampleAccurateTransient(false);
    resochord_.prepare(rate, capacity_);
    modal_.prepare(rate, capacity_);
    limiter_.prepare(rate);
    loadMeasurer_.reset(rate, capacity_);
    for (auto* smoother : {&blend_, &mix_, &outputGain_, &bypassMix_})
        smoother->reset(rate, 0.02);
    blend_.setCurrentAndTargetValue(blendParameter_->load());
    mix_.setCurrentAndTargetValue(mixParameter_->load());
    outputGain_.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(outputParameter_->load()));
    bypassMix_.setCurrentAndTargetValue(1.0f);  // true bypass skips processing entirely
    resetRequested_.store(false);
}

void DualResonatorProcessor::reset()
{
    // Host/UI resets never mutate either engine from the message thread.
    resetRequested_.store(true, std::memory_order_release);
}

void DualResonatorProcessor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    process(audio, midi, false);
}

void DualResonatorProcessor::processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    process(audio, midi, true);
}

void DualResonatorProcessor::process(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi, bool hostBypassed)
{
    juce::ScopedNoDenormals noDenormals;
    const int channels = juce::jmin(2, getTotalNumOutputChannels());
    const int samples = audio.getNumSamples();
    if (capacity_ <= 0 || channels <= 0 || samples <= 0) return;
    const juce::AudioProcessLoadMeasurer::ScopedTimer loadTimer(loadMeasurer_, samples);
    const bool needsReset = resetRequested_.exchange(false, std::memory_order_acq_rel);
    // 0.6.21 True Bypass: 插件内 bypass（或宿主 bypass）时完全跳过所有处理，
    // 输入缓冲原样返回——0 引擎运行、0 参数同步、0 限幅。reset 请求仍然被
    // 接收并清引擎，恢复后第一块生效（切断 bypass 前的永久延音）。
    if (hostBypassed || bypassParameter_->load(std::memory_order_relaxed) > 0.5f)
    {
        if (!uiBypassed_.load(std::memory_order_relaxed) || needsReset) clearMidiState();
        if (needsReset)
        {
            resochord_.reset(); modal_.reset();
            limiter_.reset();
        }
        uiBypassed_.store(true, std::memory_order_relaxed);
        uiResochordAwake_.store(false, std::memory_order_relaxed);
        uiModalAwake_.store(false, std::memory_order_relaxed);
        publishTelemetry(audio, midi, channels, 1.0f);   // meters show the passed-through input
        return;
    }
    if (needsReset) clearMidiState();
    syncResochordParameters();
    syncModalParameters();
    if (needsReset)
    {
        resochord_.reset(); modal_.reset();
        limiter_.reset();
    }
    blend_.setTargetValue(blendParameter_->load());
    mix_.setTargetValue(mixParameter_->load());
    outputGain_.setTargetValue(juce::Decibels::decibelsToGain(outputParameter_->load()));
    bypassMix_.setTargetValue(1.0f);
    // 0.6.21 CPU 优化：Blend 端点休眠闲置引擎。100% Resochord 时 ModalSynth
    // 整块停止处理（反之亦然），滤波器状态冻结；拖回混合区即刻恢复。
    const float blendTarget = blendParameter_->load(std::memory_order_relaxed);
    // wet = (1-b)*Resochord + b*ModalSynth: b=0 -> pure Resochord (Modal sleeps),
    // b=1 -> pure ModalSynth (Resochord sleeps).
    const bool runResochord = blendTarget < 0.999f;
    const bool runModal = blendTarget > 0.001f;
    const bool limiterEnabled = limiterParameter_->load(std::memory_order_relaxed) > .5f;
    const bool useMidi = excitation_.midi->load(std::memory_order_relaxed) > 0.5f;
    const bool useAudio = !useMidi || excitation_.audioWithMidi->load(std::memory_order_relaxed) > 0.5f;
    const bool sustain = excitation_.articulation->load(std::memory_order_relaxed) >= 0.5f;
    if (useMidi != excitation_.midiActive || sustain != excitation_.sustaining)
    {
        excitation_.reset();
        excitation_.midiActive = useMidi;
        excitation_.sustaining = sustain;
    }
    const auto target = static_cast<ExciterTarget>(static_cast<int>(excitation_.target->load(std::memory_order_relaxed)));
    if (useMidi)
    {
        excitation_.strike.setHammer(excitation_.hammer->load(std::memory_order_relaxed),
                                     excitation_.hardness->load(std::memory_order_relaxed));
        const float resoRoute = target != ExciterTarget::ModalSynth ? 1.0f : 0.0f;
        const float modalRoute = target != ExciterTarget::Resochord ? 1.0f : 0.0f;
        if (sustain)
        {
            excitation_.toResochord.setTargetValue(resoRoute);
            excitation_.toModal.setTargetValue(modalRoute);
        }
        else
        {
            excitation_.toResochord.setCurrentAndTargetValue(resoRoute);
            excitation_.toModal.setCurrentAndTargetValue(modalRoute);
        }
    }
    float minLimiterGain = 1.0f;
    for (int start = 0; start < samples; start += capacity_)
    {
        const int count = juce::jmin(capacity_, samples - start);
        if (useMidi) excitation_.render(midi, start, count, runResochord, runModal);
        if (runResochord)
        {
            for (int ch = 0; ch < channels; ++ch)
            {
                if (useAudio)
                {
                    resochordWet_.copyFrom(ch, 0, audio, ch, start, count);
                    resochordWet_.applyGain(ch, 0, count, resochordInputGain);
                }
                else resochordWet_.clear(ch, 0, count);
                if (useMidi) resochordWet_.addFrom(ch, 0, excitation_.force.getReadPointer(0), count);
            }
            juce::AudioBuffer<float> resochordBlock(resochordWet_.getArrayOfWritePointers(), channels, 0, count);
            resochord_.processInput(resochordBlock, midi, start, false);
            for (int i = 0; i < 6; ++i)
            {
                uiStringHz_[(size_t) i].store(resochord_.getCombFrequencyHz(i),
                    std::memory_order_relaxed);
                const float peak = resochord_.takeCombPeak(i);
                auto& slot = uiStringPeak_[(size_t) i];
                if (peak > slot.load(std::memory_order_relaxed)) slot.store(peak, std::memory_order_relaxed);
            }
        }
        else
        {
            resochord_.skipModelMorph(count);
        }

        if (runModal)
        {
            for (int channel = 0; channel < channels; ++channel)
                if (useAudio) modalWet_.copyFrom(channel, 0, audio, channel, start, count);
                else modalWet_.clear(channel, 0, count);

            // ModalSynth consumes events at the start of a call. Split ONLY its
            // branch at MIDI boundaries, preserving Resochord's block semantics.
            for (int offset = 0; offset < count;)
            {
                const int globalStart = start + offset;
                int segmentLength = count - offset;
                const auto nextEvent = midi.findNextSamplePosition(globalStart + 1);
                if (nextEvent != midi.cend())
                    segmentLength = juce::jmin(segmentLength, (*nextEvent).samplePosition - globalStart);
                juce::AudioBuffer<float> modalBlock(modalWet_.getArrayOfWritePointers(), channels, offset, segmentLength);
                modal_.processWithExcitation(modalBlock, midi, globalStart,
                                             useMidi ? excitation_.force.getReadPointer(1, offset) : nullptr);
                offset += segmentLength;
            }
        }

        for (int i = 0; i < count; ++i)
        {
            const float b = blend_.getNextValue();
            const float m = mix_.getNextValue();
            const float gain = outputGain_.getNextValue();
            const float active = bypassMix_.getNextValue();
            std::array<float, 2> processedFrame {};
            for (int ch = 0; ch < channels; ++ch)
            {
                const float dry = audio.getSample(ch, start + i);
                // 休眠端点直接读取活引擎输出（不读冻结缓冲）。
                float wet;
                if (!runModal)          wet = resochordWet_.getSample(ch, i);
                else if (!runResochord) wet = modalWet_.getSample(ch, i);
                else wet = (1.0f - b) * resochordWet_.getSample(ch, i)
                         + b * modalWet_.getSample(ch, i);
                processedFrame[static_cast<size_t>(ch)] = ((1.0f - m) * dry + m * wet) * gain;
            }
            limiter_.processFrame(processedFrame.data(), channels, limiterEnabled);
            if (limiterEnabled) minLimiterGain = juce::jmin(minLimiterGain, limiter_.gain());
            for (int ch = 0; ch < channels; ++ch)
            {
                const float dry = audio.getSample(ch, start + i);
                audio.setSample(ch, start + i, limiterEnabled && active == 1.0f ? processedFrame[static_cast<size_t>(ch)]
                    : dry + active * (processedFrame[static_cast<size_t>(ch)] - dry));
            }
        }
    }
    uiBypassed_.store(false, std::memory_order_relaxed);
    uiResochordAwake_.store(runResochord, std::memory_order_relaxed);
    uiModalAwake_.store(runModal, std::memory_order_relaxed);
    publishTelemetry(audio, midi, channels, minLimiterGain);
    midi.clear();
}

void DualResonatorProcessor::publishTelemetry(const juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi,
                                              int channels, float minLimiterGain) noexcept
{
    const int samples = audio.getNumSamples();
    for (int ch = 0; ch < channels; ++ch)
    {
        const float blockPeak = audio.getMagnitude(ch, 0, samples);
        auto& slot = uiPeak_[static_cast<size_t>(ch)];
        if (blockPeak > slot.load(std::memory_order_relaxed)) slot.store(blockPeak, std::memory_order_relaxed);
    }
    if (minLimiterGain < uiMinLimiterGain_.load(std::memory_order_relaxed))
        uiMinLimiterGain_.store(minLimiterGain, std::memory_order_relaxed);
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        if (message.isNoteOn())
        {
            uiLastNote_.store(message.getNoteNumber(), std::memory_order_relaxed);
            uiLastVelocity_.store(message.getVelocity(), std::memory_order_relaxed);
        }
    }
    int write = uiScopeWrite_.load(std::memory_order_relaxed);
    for (int i = 0; i < samples; ++i)
    {
        if (++scopePhase_ < scopeDecimation) continue;
        scopePhase_ = 0;
        float mono = 0;
        for (int ch = 0; ch < channels; ++ch) mono += audio.getSample(ch, i);
        uiScope_[static_cast<size_t>(write)].store(mono / static_cast<float>(channels), std::memory_order_relaxed);
        write = (write + 1) % scopeLength;
    }
    uiScopeWrite_.store(write, std::memory_order_release);
}

DualResonatorProcessor::Telemetry DualResonatorProcessor::readTelemetry() noexcept
{
    Telemetry t;
    for (size_t ch = 0; ch < 2; ++ch) t.peak[ch] = uiPeak_[ch].exchange(0.0f, std::memory_order_relaxed);
    const float gain = uiMinLimiterGain_.exchange(1.0f, std::memory_order_relaxed);
    t.gainReductionDb = gain < 1.0f ? juce::Decibels::gainToDecibels(gain, -60.0f) : 0.0f;
    t.resochordAwake = uiResochordAwake_.load(std::memory_order_relaxed);
    t.modalAwake = uiModalAwake_.load(std::memory_order_relaxed);
    t.bypassed = uiBypassed_.load(std::memory_order_relaxed);
    t.lastNote = uiLastNote_.load(std::memory_order_relaxed);
    t.lastVelocity = uiLastVelocity_.load(std::memory_order_relaxed);
    t.load = static_cast<float>(loadMeasurer_.getLoadAsProportion());
    for (size_t i = 0; i < 6; ++i) t.stringPeak[i] = uiStringPeak_[i].exchange(0.0f, std::memory_order_relaxed);
    return t;
}

int DualResonatorProcessor::readScope(float* destination, int count) const noexcept
{
    count = juce::jlimit(0, scopeLength, count);
    const int write = uiScopeWrite_.load(std::memory_order_acquire);
    for (int i = 0; i < count; ++i)
        destination[i] = uiScope_[static_cast<size_t>((write - count + i + scopeLength) % scopeLength)].load(std::memory_order_relaxed);
    return count;
}

juce::AudioProcessorParameter* DualResonatorProcessor::getBypassParameter() const
{
    return apvts.getParameter("bypass");
}

void DualResonatorProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    auto state = apvts.copyState();
    state.setProperty("schemaVersion", 1, nullptr);
    state.setProperty("dspRevision", 14, nullptr);  // Five-model rail and merged Even
    const auto preferences = getEditorPreferences();
    juce::ValueTree editor("EDITOR_UI");
    editor.setProperty("skin", preferences.skin, nullptr);
    editor.setProperty("width", preferences.width, nullptr);
    editor.setProperty("height", preferences.height, nullptr);
    state.addChild(editor, -1, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destination);
}

DualResonatorProcessor::EditorPreferences DualResonatorProcessor::getEditorPreferences() const noexcept
{
    return {editorSkin_.load(std::memory_order_relaxed), editorWidth_.load(std::memory_order_relaxed),
            editorHeight_.load(std::memory_order_relaxed)};
}

void DualResonatorProcessor::setEditorPreferences(EditorPreferences preferences, bool notifyHost)
{
    preferences.skin = juce::jlimit(0, 1, preferences.skin);
    preferences.width = editorWidth;
    preferences.height = editorHeight;
    bool changed = editorSkin_.exchange(preferences.skin, std::memory_order_relaxed) != preferences.skin;
    changed |= editorWidth_.exchange(preferences.width, std::memory_order_relaxed) != preferences.width;
    changed |= editorHeight_.exchange(preferences.height, std::memory_order_relaxed) != preferences.height;
    if (changed && notifyHost)
        updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
}

void DualResonatorProcessor::getPresetInformation(juce::MemoryBlock& destination)
{
    auto state = apvts.copyState();
    state.setProperty("schemaVersion", 1, nullptr);
    state.setProperty("dspRevision", 14, nullptr);  // Five-model rail and merged Even
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destination);
}

bool DualResonatorProcessor::setPresetInformation(const void* data, int size)
{
    return restoreState(data, size, false);
}

void DualResonatorProcessor::setStateInformation(const void* data, int size)
{
    restoreState(data, size, true);
}

bool DualResonatorProcessor::restoreState(const void* data, int size, bool restoreEditor)
{
    if (auto xml = getXmlFromBinary(data, size))
    {
        auto state = juce::ValueTree::fromXml(*xml);
        if (state.hasType(stateType()) && static_cast<int>(state.getProperty("schemaVersion", 0)) == 1)
        {
            const auto editor = state.getChildWithName("EDITOR_UI");
            if (restoreEditor)
                setEditorPreferences({static_cast<int>(editor.getProperty("skin", 0)),
                                      static_cast<int>(editor.getProperty("width", 1120)),
                                      static_cast<int>(editor.getProperty("height", 880))}, false);
            if (editor.isValid()) state.removeChild(editor, nullptr);
            // Missing 0.4.0 IDs must reset to neutral even after an enhanced
            // preset has been loaded into the same instance.
            for (const char* id : {"reso_exciteAir", "reso_stringLoop", "reso_buzz", "reso_evenLevel",
                 "reso_shimmer", "reso_chordTable", "reso_detuneSens", "reso_outGuard", "reso_bow", "reso_bowPressure",
                 "modal_hammer", "modal_hardness", "modal_hitY", "modal_exciter", "modal_excPitch", "modal_velBright",
                 "exciter_audio_when_midi", "exciter_target", "exciter_articulation", "reso_classicDispersion",
                 "reso_modelExtension", "reso_modelPosition",
                 "modal_stretch", "modal_stereo", "modal_tension",
                 "routing", "bridge", "bodyGain"})
                if (!state.getChildWithProperty("id", id).isValid())
                {
                    // Neutralise to the parameter's OWN default (Structure sits at
                    // 0.25 = lut_stiffness zero point), not to zero.
                    juce::ValueTree parameter("PARAM");
                    parameter.setProperty("id", id, nullptr);
                    if (auto* ap = apvts.getParameter(id))
                        parameter.setProperty("value", ap->convertFrom0to1(ap->getDefaultValue()), nullptr);
                    else
                        parameter.setProperty("value", 0.0f, nullptr);
                    state.addChild(parameter, -1, nullptr);
                }
            const int revision = static_cast<int>(state.getProperty("dspRevision", 0));
            if (revision < 14)
            {
                auto air = state.getChildWithProperty("id", "reso_exciteAir");
                auto even = state.getChildWithProperty("id", "reso_evenLevel");
                even.setProperty("value", std::max(static_cast<float>(air.getProperty("value", 0.0f)),
                                                   static_cast<float>(even.getProperty("value", 0.0f))), nullptr);
                air.setProperty("value", 0.0f, nullptr);
            }
            // 0.6.21 sub-mode merge: old {0 Modal,1 Sympathetic,2 Inharmonic,3 Grid}
            // maps to new {0 Modal,1 Strings,2 Grid}. Only legacy states
            // (dspRevision < 12) are migrated; new states are already in the
            // merged numbering.
            auto sub = state.getChildWithProperty("id", "modal_subMode");
            if (sub.isValid() && revision < 12)
            {
                const int legacy = (int) (double) sub.getProperty("value", 0.0f);
                const int mapped = legacy <= 1 ? legacy : legacy == 2 ? 1 : 2;
                sub.setProperty("value", (float) mapped, nullptr);
            }
            apvts.replaceState(state);
            reset();
            return true;
        }
    }
    return false;
}

juce::AudioProcessorEditor* DualResonatorProcessor::createEditor() { return new DualResonatorEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DualResonatorProcessor(); }
