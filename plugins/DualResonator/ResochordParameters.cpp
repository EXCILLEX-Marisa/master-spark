#include "DualResonatorProcessor.h"

namespace
{
enum Index : size_t { dryWet, crossFb, combLink, tilt, combSpread, combMode, strike, c1On, c1Freq, c1Fb, c1Damp, c1Lv, c2On, c2Freq, c2Fb, c2Damp, c2Lv, c3On, c3Freq, c3Fb, c3Damp, c3Lv, c4On, c4Freq, c4Fb, c4Damp, c4Lv, c5On, c5Freq, c5Fb, c5Damp, c5Lv, c6On, c6Freq, c6Fb, c6Damp, c6Lv, scMode, scRoot, scType, chInt2, chInt3, chInt4, chInt5, chInt6, det1, det2, det3, det4, det5, det6, oct, softness, outputPosition, exciteAir, stringLoop, buzz, evenLevel, shimmer, chordTable, detuneSens, outGuard, bow, bowPressure };
static void addResochordParams(
    std::vector<std::unique_ptr<juce::RangedAudioParameter>>& params,
    const juce::String& prefix)
{
    const juce::String label = "Resochord ";

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "crossFb", 1},
        label + "Cross-feedback",
        juce::NormalisableRange<float>(0.0f, 0.10f, 0.001f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{prefix + "combLink", 1},
        label + "Comb Link",
        true));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "tilt", 1},
        label + "Tilt",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "combSpread", 1},
        label + "Comb Spread",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "combMode", 1},
        label + "Comb Mode",
        juce::NormalisableRange<float>(0.0f, 2.0f),
        0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float position, int)
        {
            static constexpr const char* names[] {"Harmonic", "Negative", "Dispersion"};
            const int index = juce::jlimit(0, 2, static_cast<int>(position));
            const float fraction = position - static_cast<float>(index);
            return fraction < 0.005f || index == 2 ? juce::String(names[index])
                : juce::String(names[index]) + " / " + names[index + 1] + " " + juce::String(fraction, 2);
        }).withValueFromStringFunction([](const juce::String& text)
        {
            if (text.startsWithIgnoreCase("Harmonic / Negative "))
                return juce::jlimit(0.0f, 1.0f, text.fromLastOccurrenceOf(" ", false, false).getFloatValue());
            if (text.startsWithIgnoreCase("Negative / Dispersion "))
                return 1.0f + juce::jlimit(0.0f, 1.0f, text.fromLastOccurrenceOf(" ", false, false).getFloatValue());
            if (text.trim().equalsIgnoreCase("Harmonic")) return 0.0f;
            if (text.trim().equalsIgnoreCase("Negative")) return 1.0f;
            if (text.trim().equalsIgnoreCase("Dispersion")) return 2.0f;
            return juce::jlimit(0.0f, 2.0f, text.getFloatValue());
        })));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{prefix + "strike", 1},
        label + "Strike",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
        0.0f));

    const float defaultFreqs[] = {261.63f, 329.63f, 392.00f, 493.88f, 587.33f, 698.46f};
    for (int c = 1; c <= 6; ++c)
    {
        juce::String cn = juce::String(c);

        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{prefix + "c" + cn + "On", 1},
            label + "Comb " + cn + " On",
            c <= 3));  

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{prefix + "c" + cn + "Freq", 1},
            label + "Comb " + cn + " Freq",
            juce::NormalisableRange<float>(20.0f, 20000.0f, 0.1f, 0.3f),
            defaultFreqs[c - 1]));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{prefix + "c" + cn + "Fb", 1},
            label + "Comb " + cn + " Feedback",
            juce::NormalisableRange<float>(0.0f, 0.99f, 0.01f),
            0.8f));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{prefix + "c" + cn + "Damp", 1},
            label + "Comb " + cn + " Damping",
            juce::NormalisableRange<float>(200.0f, 20000.0f, 1.0f, 0.3f),
            8000.0f));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{prefix + "c" + cn + "Lv", 1},
            label + "Comb " + cn + " Level",
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f),
            1.0f));
    }

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{prefix + "scMode", 1},
        label + "Scale Mode",
        juce::StringArray{"Free", "Scale", "Chord", "MIDI", "MIDI All"},
        0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{prefix + "scRoot", 1},
        label + "Root",
        juce::StringArray{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"},
        0));

    {
        juce::StringArray scaleNames;
        for (int i = 0; i < ScaleQuantizer::NUM_SCALE_TYPES; ++i)
            scaleNames.add(ScaleQuantizer::scaleTypeNames[i]);

        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{prefix + "scType", 1},
            label + "Scale Type",
            scaleNames,
            0));
    }

    const int defaultIntervals[] = {2, 4, 5, 6, 0};  
    for (int i = 2; i <= 6; ++i)
    {
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{prefix + "chInt" + juce::String(i), 1},
            label + "Chord Interval " + juce::String(i),
            juce::StringArray{"Unison", "2nd", "3rd", "4th", "5th", "6th", "7th",
                              "Oct", "9th", "10th", "11th", "12th", "2 Oct"},
            defaultIntervals[i - 2]));
    }

    for (int i = 1; i <= 6; ++i)
    {
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{prefix + "det" + juce::String(i), 1},
            label + "Detune " + juce::String(i),
            juce::NormalisableRange<float>(-200.0f, 200.0f, 0.1f),  // 0.6.21: per-string detune range 200 ct
            0.0f));
    }

    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{prefix + "oct", 1},
        label + "Chord Octave",
        1, 7, 3));
}


}

namespace dualresonator
{
void addResochordEnhancements(std::vector<std::unique_ptr<juce::RangedAudioParameter>>& params)
{
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"reso_exciteAir", 1},
        "Resochord Excite Air", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"reso_stringLoop", 1},
        "Resochord String Loop", true));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"reso_buzz", 1},
        "Resochord Buzz", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"reso_evenLevel", 1},
        "Resochord Even Level", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"reso_shimmer", 1},
        "Resochord Shimmer", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"reso_chordTable", 1},
        "Resochord Chord Table",
        juce::StringArray{"Legacy Intervals", "Unison", "Fifths", "Octaves", "Lydian 13th",
            "Major Scale", "Pentatonic", "Major Triad", "Minor Triad", "Minor 9 6",
            "Dominant 13", "Dominant b9 #11", "Fourth Stack", "Fifth Stack", "Tritones",
            "Diminished 7", "Cluster", "Harmonic 1", "Harmonic 2", "Guitar"},
        0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"reso_detuneSens", 1},
        "Resochord String Detune", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"reso_outGuard", 1},
        "Output Limiter", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"reso_bow", 1},
        "Resochord Bow", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"reso_bowPressure", 1},
        "Resochord Bow Pressure", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));
}
void addResochordParameters(std::vector<std::unique_ptr<juce::RangedAudioParameter>>& params)
{
    addResochordParams(params, "reso_");
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"reso_softness", 1}, "Resochord Softness", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"reso_outputPosition", 1}, "Resochord Output Position", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));
}
}

void DualResonatorProcessor::cacheResochordParameters()
{
    resochordParameters_[crossFb] = apvts.getRawParameterValue("reso_crossFb");
    resochordParameters_[combLink] = apvts.getRawParameterValue("reso_combLink");
    resochordParameters_[tilt] = apvts.getRawParameterValue("reso_tilt");
    resochordParameters_[combSpread] = apvts.getRawParameterValue("reso_combSpread");
    resochordParameters_[combMode] = apvts.getRawParameterValue("reso_combMode");
    resochordParameters_[strike] = apvts.getRawParameterValue("reso_strike");
    resochordParameters_[c1On] = apvts.getRawParameterValue("reso_c1On");
    resochordParameters_[c1Freq] = apvts.getRawParameterValue("reso_c1Freq");
    resochordParameters_[c1Fb] = apvts.getRawParameterValue("reso_c1Fb");
    resochordParameters_[c1Damp] = apvts.getRawParameterValue("reso_c1Damp");
    resochordParameters_[c1Lv] = apvts.getRawParameterValue("reso_c1Lv");
    resochordParameters_[c2On] = apvts.getRawParameterValue("reso_c2On");
    resochordParameters_[c2Freq] = apvts.getRawParameterValue("reso_c2Freq");
    resochordParameters_[c2Fb] = apvts.getRawParameterValue("reso_c2Fb");
    resochordParameters_[c2Damp] = apvts.getRawParameterValue("reso_c2Damp");
    resochordParameters_[c2Lv] = apvts.getRawParameterValue("reso_c2Lv");
    resochordParameters_[c3On] = apvts.getRawParameterValue("reso_c3On");
    resochordParameters_[c3Freq] = apvts.getRawParameterValue("reso_c3Freq");
    resochordParameters_[c3Fb] = apvts.getRawParameterValue("reso_c3Fb");
    resochordParameters_[c3Damp] = apvts.getRawParameterValue("reso_c3Damp");
    resochordParameters_[c3Lv] = apvts.getRawParameterValue("reso_c3Lv");
    resochordParameters_[c4On] = apvts.getRawParameterValue("reso_c4On");
    resochordParameters_[c4Freq] = apvts.getRawParameterValue("reso_c4Freq");
    resochordParameters_[c4Fb] = apvts.getRawParameterValue("reso_c4Fb");
    resochordParameters_[c4Damp] = apvts.getRawParameterValue("reso_c4Damp");
    resochordParameters_[c4Lv] = apvts.getRawParameterValue("reso_c4Lv");
    resochordParameters_[c5On] = apvts.getRawParameterValue("reso_c5On");
    resochordParameters_[c5Freq] = apvts.getRawParameterValue("reso_c5Freq");
    resochordParameters_[c5Fb] = apvts.getRawParameterValue("reso_c5Fb");
    resochordParameters_[c5Damp] = apvts.getRawParameterValue("reso_c5Damp");
    resochordParameters_[c5Lv] = apvts.getRawParameterValue("reso_c5Lv");
    resochordParameters_[c6On] = apvts.getRawParameterValue("reso_c6On");
    resochordParameters_[c6Freq] = apvts.getRawParameterValue("reso_c6Freq");
    resochordParameters_[c6Fb] = apvts.getRawParameterValue("reso_c6Fb");
    resochordParameters_[c6Damp] = apvts.getRawParameterValue("reso_c6Damp");
    resochordParameters_[c6Lv] = apvts.getRawParameterValue("reso_c6Lv");
    resochordParameters_[scMode] = apvts.getRawParameterValue("reso_scMode");
    resochordParameters_[scRoot] = apvts.getRawParameterValue("reso_scRoot");
    resochordParameters_[scType] = apvts.getRawParameterValue("reso_scType");
    resochordParameters_[chInt2] = apvts.getRawParameterValue("reso_chInt2");
    resochordParameters_[chInt3] = apvts.getRawParameterValue("reso_chInt3");
    resochordParameters_[chInt4] = apvts.getRawParameterValue("reso_chInt4");
    resochordParameters_[chInt5] = apvts.getRawParameterValue("reso_chInt5");
    resochordParameters_[chInt6] = apvts.getRawParameterValue("reso_chInt6");
    resochordParameters_[det1] = apvts.getRawParameterValue("reso_det1");
    resochordParameters_[det2] = apvts.getRawParameterValue("reso_det2");
    resochordParameters_[det3] = apvts.getRawParameterValue("reso_det3");
    resochordParameters_[det4] = apvts.getRawParameterValue("reso_det4");
    resochordParameters_[det5] = apvts.getRawParameterValue("reso_det5");
    resochordParameters_[det6] = apvts.getRawParameterValue("reso_det6");
    resochordParameters_[oct] = apvts.getRawParameterValue("reso_oct");
    resochordParameters_[softness] = apvts.getRawParameterValue("reso_softness");
    resochordParameters_[outputPosition] = apvts.getRawParameterValue("reso_outputPosition");
    resochordParameters_[exciteAir] = apvts.getRawParameterValue("reso_exciteAir");
    resochordParameters_[stringLoop] = apvts.getRawParameterValue("reso_stringLoop");
    resochordParameters_[buzz] = apvts.getRawParameterValue("reso_buzz");
    resochordParameters_[evenLevel] = apvts.getRawParameterValue("reso_evenLevel");
    resochordParameters_[shimmer] = apvts.getRawParameterValue("reso_shimmer");
    resochordParameters_[chordTable] = apvts.getRawParameterValue("reso_chordTable");
    resochordParameters_[detuneSens] = apvts.getRawParameterValue("reso_detuneSens");
    resochordParameters_[outGuard] = apvts.getRawParameterValue("reso_outGuard");
    resochordParameters_[bow] = apvts.getRawParameterValue("reso_bow");
    resochordParameters_[bowPressure] = apvts.getRawParameterValue("reso_bowPressure");
}


void DualResonatorProcessor::syncResochordParameters()
{
    syncResochordParameters(resochord_, Resochord::CombMode::Harmonic);
    syncResochordParameters(negative_, Resochord::CombMode::Negative);
    syncResochordParameters(dispersion_, Resochord::CombMode::Dispersion);
}

void DualResonatorProcessor::syncResochordParameters(Resochord& engine, Resochord::CombMode mode)
{
    engine.setDryWet(1.0f);
    engine.setExciteAir(resochordValue(exciteAir));
    engine.setStringLoop(resochordValue(stringLoop) > 0.5f);
    engine.setBuzz(resochordValue(buzz));
    engine.setEvenLevel(resochordValue(evenLevel));
    engine.setShimmer(resochordValue(shimmer));
    engine.setChordTable(static_cast<int>(resochordValue(chordTable)));
    engine.setStringDetuneSensitivity(resochordValue(detuneSens));
    engine.setOutputGuard(false);
    engine.setBow(resochordValue(bow));
    engine.setBowPressure(resochordValue(bowPressure));
    engine.setCrossFeedback(0.0f);
    engine.setSoftness(resochordValue(softness));
    engine.setOutputPosition(resochordValue(outputPosition));
    int lastEnabled = 0;
    engine.setCombEnabled(0, resochordValue(c1On) > 0.5f);
    if (resochordValue(c1On) > 0.5f) lastEnabled = 1;
    engine.setCombFrequency(0, resochordValue(c1Freq));
    engine.setCombFeedback(0, resochordValue(c1Fb));
    engine.setCombDamping(0, resochordValue(c1Damp));
    engine.setCombLevel(0, resochordValue(c1Lv));
    engine.setCombEnabled(1, resochordValue(c2On) > 0.5f);
    if (resochordValue(c2On) > 0.5f) lastEnabled = 2;
    engine.setCombFrequency(1, resochordValue(c2Freq));
    engine.setCombFeedback(1, resochordValue(c2Fb));
    engine.setCombDamping(1, resochordValue(c2Damp));
    engine.setCombLevel(1, resochordValue(c2Lv));
    engine.setCombEnabled(2, resochordValue(c3On) > 0.5f);
    if (resochordValue(c3On) > 0.5f) lastEnabled = 3;
    engine.setCombFrequency(2, resochordValue(c3Freq));
    engine.setCombFeedback(2, resochordValue(c3Fb));
    engine.setCombDamping(2, resochordValue(c3Damp));
    engine.setCombLevel(2, resochordValue(c3Lv));
    engine.setCombEnabled(3, resochordValue(c4On) > 0.5f);
    if (resochordValue(c4On) > 0.5f) lastEnabled = 4;
    engine.setCombFrequency(3, resochordValue(c4Freq));
    engine.setCombFeedback(3, resochordValue(c4Fb));
    engine.setCombDamping(3, resochordValue(c4Damp));
    engine.setCombLevel(3, resochordValue(c4Lv));
    engine.setCombEnabled(4, resochordValue(c5On) > 0.5f);
    if (resochordValue(c5On) > 0.5f) lastEnabled = 5;
    engine.setCombFrequency(4, resochordValue(c5Freq));
    engine.setCombFeedback(4, resochordValue(c5Fb));
    engine.setCombDamping(4, resochordValue(c5Damp));
    engine.setCombLevel(4, resochordValue(c5Lv));
    engine.setCombEnabled(5, resochordValue(c6On) > 0.5f);
    if (resochordValue(c6On) > 0.5f) lastEnabled = 6;
    engine.setCombFrequency(5, resochordValue(c6Freq));
    engine.setCombFeedback(5, resochordValue(c6Fb));
    engine.setCombDamping(5, resochordValue(c6Damp));
    engine.setCombLevel(5, resochordValue(c6Lv));
    engine.setActiveCombCount(lastEnabled);
    engine.setLinkEnabled(resochordValue(combLink) > 0.5f);
    engine.setFeedbackTilt(resochordValue(tilt));
    engine.setCombSpread(resochordValue(combSpread));
    engine.setCombMode(mode);
    engine.setNegativePitchCompensation(mode == Resochord::CombMode::Negative);
    engine.setStrike(resochordValue(strike));
    engine.setScaleMode(static_cast<Resochord::ScaleMode>(static_cast<int>(resochordValue(scMode))));
    engine.setScaleRoot(static_cast<int>(resochordValue(scRoot)));
    engine.setScaleType(static_cast<ScaleQuantizer::ScaleType>(static_cast<int>(resochordValue(scType))));
    engine.setChordInterval(1, static_cast<int>(resochordValue(chInt2)));
    engine.setChordInterval(2, static_cast<int>(resochordValue(chInt3)));
    engine.setChordInterval(3, static_cast<int>(resochordValue(chInt4)));
    engine.setChordInterval(4, static_cast<int>(resochordValue(chInt5)));
    engine.setChordInterval(5, static_cast<int>(resochordValue(chInt6)));
    engine.setDetune(0, resochordValue(det1));
    engine.setDetune(1, resochordValue(det2));
    engine.setDetune(2, resochordValue(det3));
    engine.setDetune(3, resochordValue(det4));
    engine.setDetune(4, resochordValue(det5));
    engine.setDetune(5, resochordValue(det6));
    engine.setBaseOctave(static_cast<int>(resochordValue(oct)));
    engine.setChordFollowsStringFrequency(true);
}
