#include "DualResonatorProcessor.h"

namespace
{
enum Index : size_t { mFreq, mDecay, mShape, mMat, mSubMode, mPipe, mBright, mSpread, mModes, mDryWet, mExcite, mListen, mInharm, mTension, mDecEnv, mVelBright, mExciter, mExcPitch, mHarmonics, mExcFiltMode, mExcFiltCut, mExcShelfGain, mFreeze, mStretch, mStereo, mHammer, mHardness, mHitY, scMode, scRoot, scType };
static void addModalSynthParams(
    std::vector<std::unique_ptr<juce::RangedAudioParameter>>& params,
    const juce::String& prefix)
{
    const juce::String label = "ModalSynth ";

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "freq", 1},
        label + "Frequency",
        juce::NormalisableRange<float>(20.0f, 5000.0f, 0.1f, 0.3f),
        220.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "decay", 1},
        label + "Decay",
        juce::NormalisableRange<float>(0.01f, 10.0f, 0.01f, 0.5f),
        1.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "shape", 1},
        label + "Shape",
        juce::NormalisableRange<float>(0.0f, (float)(ModalSynth::NUM_SHAPES - 1), 0.01f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "mat", 1},
        label + "Material",
        juce::NormalisableRange<float>(0.0f, (float)(ModalSynth::NUM_MATERIALS - 1), 0.01f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{prefix + "subMode", 1},
        label + "Sub Mode",
        juce::StringArray{"Modal", "Strings", "Grid"},
        0));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{prefix + "pipe", 1},
        label + "Pipe Mode",
        false));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "bright", 1},
        label + "Brightness",
        juce::NormalisableRange<float>(0.0f, 2.0f, 0.01f),
        0.7f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "spread", 1},
        label + "Spread",
        juce::NormalisableRange<float>(0.0f, 2.0f, 0.01f),
        1.0f));

    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{prefix + "modes", 1},
        label + "Modes",
        4, 32, 24));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "excite", 1},
        label + "Excitation Pos",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.27f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "listen", 1},
        label + "Listening Pos",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.41f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "inharm", 1},
        label + "Inharmonicity",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.0f));

    // 0.6.5 模态域非线性：环内包络驱动全体模态频率块级上移（gong/tam-tam）。
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "tension", 1},
        label + "Tension",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "decEnv", 1},
        label + "Decay Envelope",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.3f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "velBright", 1},
        label + "Velocity Brightness",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{prefix + "exciter", 1},
        label + "Exciter",
        false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{prefix + "excPitch", 1},
        label + "Exciter Pitch",
        false));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "harmonics", 1},
        label + "Drive",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{prefix + "excFiltMode", 1},
        label + "Exc Filter",
        juce::StringArray{"Off", "LP", "HP", "BP", "Comb", "Formant", "Hi Shelf"},
        0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "excFiltCut", 1},
        label + "Exc Cutoff",
        juce::NormalisableRange<float>(100.0f, 15000.0f, 1.0f, 0.3f),
        5000.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "excShelfGain", 1},
        label + "Shelf Gain",
        juce::NormalisableRange<float>(0.0f, 36.0f, 0.1f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{prefix + "freeze", 1},
        label + "Freeze",
        false));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "stretch", 1},
        label + "Structure",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.25f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "stereo", 1},
        label + "Odd/Even Stereo",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "hammer", 1},
        label + "Hammer",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "hardness", 1},
        label + "Hammer Hardness",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "hitY", 1},
        label + "Membrane Hit Y",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.5f));

}


}

namespace dualresonator
{
void addModalParameters(std::vector<std::unique_ptr<juce::RangedAudioParameter>>& params)
{
    addModalSynthParams(params, "modal_");
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"modal_scMode", 1}, "ModalSynth Scale Mode", juce::StringArray{"Free", "Scale", "Scale All", "MIDI", "MIDI All"}, 0));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"modal_scRoot", 1}, "ModalSynth Root", juce::StringArray{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, 0));
    juce::StringArray scales;
    for (const auto* label : ScaleQuantizer::scaleTypeNames) scales.add(label);
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"modal_scType", 1}, "ModalSynth Scale Type", scales, 0));
}
}

void DualResonatorProcessor::cacheModalParameters()
{
    modalParameters_[mFreq] = apvts.getRawParameterValue("modal_freq");
    modalParameters_[mDecay] = apvts.getRawParameterValue("modal_decay");
    modalParameters_[mShape] = apvts.getRawParameterValue("modal_shape");
    modalParameters_[mMat] = apvts.getRawParameterValue("modal_mat");
    modalParameters_[mSubMode] = apvts.getRawParameterValue("modal_subMode");
    modalParameters_[mPipe] = apvts.getRawParameterValue("modal_pipe");
    modalParameters_[mBright] = apvts.getRawParameterValue("modal_bright");
    modalParameters_[mSpread] = apvts.getRawParameterValue("modal_spread");
    modalParameters_[mModes] = apvts.getRawParameterValue("modal_modes");
    modalParameters_[mExcite] = apvts.getRawParameterValue("modal_excite");
    modalParameters_[mListen] = apvts.getRawParameterValue("modal_listen");
    modalParameters_[mInharm] = apvts.getRawParameterValue("modal_inharm");
    modalParameters_[mTension] = apvts.getRawParameterValue("modal_tension");
    modalParameters_[mDecEnv] = apvts.getRawParameterValue("modal_decEnv");
    modalParameters_[mVelBright] = apvts.getRawParameterValue("modal_velBright");
    modalParameters_[mExciter] = apvts.getRawParameterValue("modal_exciter");
    modalParameters_[mExcPitch] = apvts.getRawParameterValue("modal_excPitch");
    modalParameters_[mHarmonics] = apvts.getRawParameterValue("modal_harmonics");
    modalParameters_[mExcFiltMode] = apvts.getRawParameterValue("modal_excFiltMode");
    modalParameters_[mExcFiltCut] = apvts.getRawParameterValue("modal_excFiltCut");
    modalParameters_[mExcShelfGain] = apvts.getRawParameterValue("modal_excShelfGain");
    modalParameters_[mFreeze] = apvts.getRawParameterValue("modal_freeze");
    modalParameters_[mStretch] = apvts.getRawParameterValue("modal_stretch");
    modalParameters_[mStereo] = apvts.getRawParameterValue("modal_stereo");
    modalParameters_[mHammer] = apvts.getRawParameterValue("modal_hammer");
    modalParameters_[mHardness] = apvts.getRawParameterValue("modal_hardness");
    modalParameters_[mHitY] = apvts.getRawParameterValue("modal_hitY");
    modalParameters_[scMode] = apvts.getRawParameterValue("modal_scMode");
    modalParameters_[scRoot] = apvts.getRawParameterValue("modal_scRoot");
    modalParameters_[scType] = apvts.getRawParameterValue("modal_scType");
}


void DualResonatorProcessor::syncModalParameters()
{
    modal_.setFrequency(modalValue(mFreq));
    modal_.setDecay(modalValue(mDecay));
    modal_.setShape(modalValue(mShape));
    modal_.setMaterial(modalValue(mMat));
    modal_.setSubMode(static_cast<int>(modalValue(mSubMode)));
    modal_.setPipeMode(modalValue(mPipe) > 0.5f);
    modal_.setBrightness(modalValue(mBright));
    modal_.setSpread(modalValue(mSpread));
    modal_.setNumModes((static_cast<int>(modalValue(mModes)) / 2) * 2);
    modal_.setDryWet(1.0f);
    modal_.setExcitationPosition(modalValue(mExcite));
    modal_.setListeningPosition(modalValue(mListen));
    modal_.setInharmonicity(modalValue(mInharm));
    modal_.setTension(modalValue(mTension));
    modal_.setStretch(modalValue(mStretch));
    modal_.setStereoWidth(modalValue(mStereo));
    modal_.setHammer(modalValue(mHammer));
    modal_.setHammerHardness(modalValue(mHardness));
    modal_.setMembraneHitY(modalValue(mHitY));
    modal_.setDecayEnvelope(modalValue(mDecEnv));
    modal_.setScaleMode(static_cast<int>(modalValue(scMode)));
    modal_.setScaleRoot(static_cast<int>(modalValue(scRoot)));
    modal_.setScaleType(static_cast<int>(modalValue(scType)));
    modal_.setVelocityToBrightness(modalValue(mVelBright));
    modal_.setExciterEnabled(modalValue(mExciter) > 0.5f);
    modal_.setExciterMidiPitch(modalValue(mExcPitch) > 0.5f);
    modal_.setHarmonicEnhance(modalValue(mHarmonics));
    modal_.setExcitationFilterMode(static_cast<int>(modalValue(mExcFiltMode)));
    modal_.setExcitationFilterCutoff(modalValue(mExcFiltCut));
    modal_.setExcShelfGain(modalValue(mExcShelfGain));
    modal_.setFreeze(modalValue(mFreeze) > 0.5f);
}
