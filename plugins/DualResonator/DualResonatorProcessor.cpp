#include "DualResonatorProcessor.h"
#include "DualResonatorEditor.h"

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
    limiterParameter_ = apvts.getRawParameterValue("reso_outGuard");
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
    negative_.resetMidiState();
    dispersion_.resetMidiState();
    modal_.resetMidiState();
}

void DualResonatorProcessor::prepareToPlay(double rate, int maximumBlockSize)
{
    capacity_ = juce::jmax(1, maximumBlockSize);
    resochordWet_.setSize(2, capacity_);
    negativeWet_.setSize(2, capacity_);
    dispersionWet_.setSize(2, capacity_);
    modalWet_.setSize(2, capacity_);
    // Idle wet buffers hold arbitrary memory; clear them so a blend that
    // skips an unrendered engine can never meet a stale sample.
    resochordWet_.clear(); negativeWet_.clear(); dispersionWet_.clear(); modalWet_.clear();
    resochordMidi_.ensureSize(65536);
    modalMidi_.ensureSize(65536);
    clearMidiState();
    // Install loaded pitches/positions before prepare resets streaming state.
    // Both engines process 100% wet; the plugin mixes dry exactly once.
    syncResochordParameters();
    syncModalParameters();
    modal_.setSampleAccurateTransient(false);
    resochord_.prepare(rate, capacity_);
    negative_.prepare(rate, capacity_);
    dispersion_.prepare(rate, capacity_);
    modal_.prepare(rate, capacity_);
    limiter_.prepare(rate);
    // 2 s of dormancy clears a skipped mode engine; shorter idle stretches
    // keep their frozen tail so quick morphs resume seamlessly.
    idleResetBlocks_ = juce::jmax(1, static_cast<int>(std::ceil(2.0 * rate / capacity_)));
    harmonicIdleBlocks_ = negativeIdleBlocks_ = dispersionIdleBlocks_ = 0;
    for (auto* smoother : {&blend_, &mix_, &outputGain_, &bypassMix_, &modelPosition_})
        smoother->reset(rate, 0.02);
    blend_.setCurrentAndTargetValue(blendParameter_->load());
    mix_.setCurrentAndTargetValue(mixParameter_->load());
    outputGain_.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(outputParameter_->load()));
    bypassMix_.setCurrentAndTargetValue(1.0f);  // true bypass skips processing entirely
    modelPosition_.setCurrentAndTargetValue(modelPositionParameter_->load());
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
    const bool needsReset = resetRequested_.exchange(false, std::memory_order_acq_rel);
    // 0.6.21 True Bypass: 插件内 bypass（或宿主 bypass）时完全跳过所有处理，
    // 输入缓冲原样返回——0 引擎运行、0 参数同步、0 限幅。reset 请求仍然被
    // 接收并清引擎，恢复后第一块生效（切断 bypass 前的永久延音）。
    if (hostBypassed || bypassParameter_->load(std::memory_order_relaxed) > 0.5f)
    {
        if (needsReset)
        {
            resochord_.reset(); negative_.reset(); dispersion_.reset(); modal_.reset();
            limiter_.reset();
        }
        return;
    }
    if (needsReset) clearMidiState();
    syncResochordParameters();
    syncModalParameters();
    if (needsReset)
    {
        resochord_.reset(); negative_.reset(); dispersion_.reset(); modal_.reset();
        limiter_.reset();
    }
    modelPosition_.setTargetValue(modelPositionParameter_->load());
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
    for (int start = 0; start < samples; start += capacity_)
    {
        const int count = juce::jmin(capacity_, samples - start);
        if (runResochord)
        {
            // 0.6.22 mode-morph dormancy: the mode position is smoothed over
            // 20 ms, so the engines needed for this whole block are exactly
            // those whose convex weight can exceed a -80 dB epsilon anywhere
            // between the current position and this block's target. Parked
            // positions render one engine instead of three; skipped engines
            // freeze and are cleared after the idle grace so a much-later
            // morph never resurrects a stale tail (short excursions keep it).
            const float positionNow = modelPosition_.getCurrentValue();
            const float positionTarget = modelPosition_.getTargetValue();
            const float positionLow = juce::jmin(positionNow, positionTarget);
            const float positionHigh = juce::jmax(positionNow, positionTarget);
            constexpr float weightEpsilon = 1.0e-4f;
            auto needed = [positionLow, positionHigh, weightEpsilon](float mode)
            {
                const float distance = mode < positionLow ? positionLow - mode
                    : mode > positionHigh ? mode - positionHigh : 0.0f;
                return distance < 1.0f - weightEpsilon;
            };
            const bool runHarmonic = needed(0.0f);
            const bool runNegative = needed(1.0f);
            const bool runDispersion = needed(2.0f);

            for (int ch = 0; ch < channels; ++ch)
            {
                // resochordWet_ doubles as the gained input staging buffer for
                // the other two engines, so it is always refreshed.
                resochordWet_.copyFrom(ch, 0, audio, ch, start, count);
                resochordWet_.applyGain(ch, 0, count, resochordInputGain);
                if (runNegative)
                    negativeWet_.copyFrom(ch, 0, resochordWet_, ch, 0, count);
                if (runDispersion)
                    dispersionWet_.copyFrom(ch, 0, resochordWet_, ch, 0, count);
            }
            // Resochord already consumes MIDI sample-accurately. Keep its complete
            // block so transient note assignment isn't reset at each note boundary.
            juce::AudioBuffer<float> resochordBlock(resochordWet_.getArrayOfWritePointers(), channels, 0, count);
            resochordMidi_.clear();
            resochordMidi_.addEvents(midi, start, count, -start);
            if (runHarmonic) resochord_.process(resochordBlock, resochordMidi_);
            if (runNegative)
            {
                juce::AudioBuffer<float> negativeBlock(negativeWet_.getArrayOfWritePointers(), channels, 0, count);
                negative_.process(negativeBlock, resochordMidi_);
            }
            if (runDispersion)
            {
                juce::AudioBuffer<float> dispersionBlock(dispersionWet_.getArrayOfWritePointers(), channels, 0, count);
                dispersion_.process(dispersionBlock, resochordMidi_);
            }
            auto retire = [this](Resochord& engine, bool running, int& idleBlocks)
            {
                if (running) { idleBlocks = 0; return; }
                if (++idleBlocks == idleResetBlocks_)
                    engine.reset();
            };
            retire(resochord_, runHarmonic, harmonicIdleBlocks_);
            retire(negative_, runNegative, negativeIdleBlocks_);
            retire(dispersion_, runDispersion, dispersionIdleBlocks_);

            // Adjacent-model convex crossfade: weights sum to one, retaining exact
            // endpoints without the gain bump of an equal-power correlated mix.
            // Smooth the position over 20 ms; never interpolate feedback through 0.
            // Skipped engines contribute nothing: their missing weight is below
            // the epsilon, which is inaudible and keeps parked positions exact.
            for (int sample = 0; sample < count; ++sample)
            {
                const float position = modelPosition_.getNextValue();
                const float harmonicWeight = runHarmonic ? juce::jmax(0.0f, 1.0f - position) : 0.0f;
                const float dispersionWeight = runDispersion ? juce::jmax(0.0f, position - 1.0f) : 0.0f;
                const float negativeWeight = runNegative ? 1.0f - harmonicWeight - dispersionWeight : 0.0f;
                for (int channel = 0; channel < channels; ++channel)
                {
                    // Only rendered engines are read: an idle wet buffer holds
                    // arbitrary memory, and 0 * NaN would poison the blend.
                    float blended = 0.0f;
                    if (runHarmonic)
                        blended += harmonicWeight * resochordWet_.getSample(channel, sample);
                    if (runNegative)
                        blended += negativeWeight * negativeWet_.getSample(channel, sample);
                    if (runDispersion)
                        blended += dispersionWeight * dispersionWet_.getSample(channel, sample);
                    resochordWet_.setSample(channel, sample, blended);
                }
            }
            for (int i = 0; i < 6; ++i)
                uiStringHz_[(size_t) i].store(resochord_.getCombFrequencyHz(i),
                    std::memory_order_relaxed);
        }
        else
        {
            modelPosition_.skip(count);
        }

        if (runModal)
        {
            for (int channel = 0; channel < channels; ++channel)
                modalWet_.copyFrom(channel, 0, audio, channel, start, count);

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
                modalMidi_.clear();
                modalMidi_.addEvents(midi, globalStart, segmentLength, -globalStart);
                modal_.process(modalBlock, modalMidi_);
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
            for (int ch = 0; ch < channels; ++ch)
            {
                const float dry = audio.getSample(ch, start + i);
                audio.setSample(ch, start + i, limiterEnabled && active == 1.0f ? processedFrame[static_cast<size_t>(ch)]
                    : dry + active * (processedFrame[static_cast<size_t>(ch)] - dry));
            }
        }
    }
    midi.clear();
}

juce::AudioProcessorParameter* DualResonatorProcessor::getBypassParameter() const
{
    return apvts.getParameter("bypass");
}

void DualResonatorProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    auto state = apvts.copyState();
    state.setProperty("schemaVersion", 1, nullptr);
    state.setProperty("dspRevision", 12, nullptr);  // 12: sub-mode merge {Modal,Strings,Grid}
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
    state.setProperty("dspRevision", 12, nullptr);  // 12: sub-mode merge {Modal,Strings,Grid}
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
                 "modal_hammer", "modal_hardness", "modal_hitY",
                 "modal_stretch", "modal_stereo", "modal_tension",
                 "routing", "bridge", "bodyGain"})
                if (!state.getChildWithProperty("id", id).isValid())
                {
                    // Neutralise to the parameter's OWN default (Structure sits at
                    // 0.25 = lut_stiffness zero point), not to zero.
                    juce::ValueTree parameter("PARAM");
                    parameter.setProperty("id", id, nullptr);
                    if (auto* ap = apvts.getParameter(id))
                        parameter.setProperty("value", ap->getDefaultValue(), nullptr);
                    else
                        parameter.setProperty("value", 0.0f, nullptr);
                    state.addChild(parameter, -1, nullptr);
                }
            // 0.6.21 sub-mode merge: old {0 Modal,1 Sympathetic,2 Inharmonic,3 Grid}
            // maps to new {0 Modal,1 Strings,2 Grid}. Only legacy states
            // (dspRevision < 12) are migrated; new states are already in the
            // merged numbering.
            auto sub = state.getChildWithProperty("id", "modal_subMode");
            if (sub.isValid() && static_cast<int>(state.getProperty("dspRevision", 0)) < 12)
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
