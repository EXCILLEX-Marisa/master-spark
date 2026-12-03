#include "DualResonatorProcessor.h"
#include "PresetLibrary.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <functional>
#include <vector>

struct ResonatorMaturityAccess
{
    static auto& mask(ModalSynth& engine) { return engine.legacyGrid.gridMask; }
    static auto& neighbors(ModalSynth& engine) { return engine.legacyGrid.gridNeighbors; }
    static float envelope(ModalSynth& engine) { return engine.tensionEnv; }
    static float damping(ModalSynth& engine) { return engine.legacyStrings.strings[0].damping.dampingCoeff; }
    static float cutoff(ModalSynth& engine) { return engine.legacyStrings.strings[0].damping.iirFreq; }
    static float internalPeak(ModalSynth& engine)
    {
        float result = 0;
        for (auto& voice : engine.legacyStrings.strings)
        {
            for (auto& channel : voice.delayLine.buffer)
                for (float value : channel) { if (!std::isfinite(value)) return std::numeric_limits<float>::infinity(); result = std::max(result,std::abs(value)); }
            for(float value : voice.damping.iirLP) result=std::max(result,std::abs(value));
        }
        return result;
    }
    static ModalSynth& body(DualResonatorProcessor& processor) { return processor.modal_; }
    static auto& displacement(ModalSynth& engine) { return engine.legacyGrid.gridDisplacement(); }
    static auto& previous(ModalSynth& engine) { return engine.legacyGrid.gridPrevious(); }
    static void gridStep(ModalSynth& engine)
    {
        juce::AudioBuffer<float> buffer(1, 1); buffer.clear();
        engine.processGrid(buffer, 1, 1);
    }
};

namespace
{
void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}
void set(DualResonatorProcessor& processor, const char* id, float value)
{
    auto* parameter = processor.apvts.getParameter(id);
    require(parameter != nullptr, id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}
void gridTopology()
{
    ModalSynth engine;
    engine.prepare(48000, 128);
    const auto& mask = ResonatorMaturityAccess::mask(engine);
    const auto& neighbors = ResonatorMaturityAccess::neighbors(engine);
    int active = 0, missing = 0, directed = 0;
    for (int cell = 0; cell < 400; ++cell)
    {
        if (!mask[static_cast<size_t>(cell)]) continue;
        ++active;
        const int column = cell % 20, row = cell / 20;
        for (const auto direction : {juce::Point<int>(1, 0), {-1, 0}, {0, 1}, {0, -1}})
        {
            const int nextColumn = column + direction.x, nextRow = row + direction.y;
            if (nextColumn < 0 || nextColumn >= 20 || nextRow < 0 || nextRow >= 20) continue;
            const int next = nextRow * 20 + nextColumn;
            if (!mask[static_cast<size_t>(next)]) continue;
            ++directed;
            const auto& list = neighbors[static_cast<size_t>(cell)];
            if (std::find(list.begin(), list.end(), next) == list.end()) ++missing;
        }
    }
    std::cout << "Grid active=" << active << " directed=" << directed << " missing=" << missing << '\n';
    require(active == 300 && directed == 1120 && missing == 0, "non-reciprocal Grid topology");
}
void gridEnergyAndReversal()
{
    ModalSynth engine;
    engine.setSubMode(3); engine.setFrequency(220); engine.setFreeze(true); engine.prepare(48000, 1);
    const auto displacement = [&]() -> auto& { return ResonatorMaturityAccess::displacement(engine); };
    const auto previous = [&]() -> auto& { return ResonatorMaturityAccess::previous(engine); };
    const auto& neighbors = ResonatorMaturityAccess::neighbors(engine);
    const auto& mask = ResonatorMaturityAccess::mask(engine);
    for (int cell : {189, 190, 209, 210}) displacement()[static_cast<size_t>(cell)] = previous()[static_cast<size_t>(cell)] = .001f;
    const auto initial = displacement();
    const double lambda = 40.0 * 220.0 / (48000.0 * 1.41421356);
    const auto energy = [&]
    {
        double result = 0;
        for (int cell = 0; cell < 400; ++cell)
        {
            if (!mask[static_cast<size_t>(cell)]) continue;
            const double difference = displacement()[static_cast<size_t>(cell)] - previous()[static_cast<size_t>(cell)];
            double laplacian = 4 * previous()[static_cast<size_t>(cell)];
            for (int next : neighbors[static_cast<size_t>(cell)]) laplacian -= previous()[static_cast<size_t>(next)];
            result += .5 * difference * difference + .5 * lambda * lambda * displacement()[static_cast<size_t>(cell)] * laplacian;
        }
        return result;
    };
    const double initialEnergy = energy();
    double error = 0;
    for (int sample = 0; sample < 2048; ++sample)
    {
        ResonatorMaturityAccess::gridStep(engine);
        error = std::max(error, std::abs(energy() / initialEnergy - 1.0));
        require(displacement()[400] == 0 && previous()[400] == 0, "Grid zero sentinel");
        for (int cell = 0; cell < 400; ++cell)
            require(std::abs(displacement()[static_cast<size_t>(cell)] - displacement()[static_cast<size_t>((19-cell/20)*20 + cell%20)]) < 2.0e-8f,
                "Grid mirror propagation symmetry");
    }
    std::swap(displacement(), previous());
    for (int sample = 0; sample < 2048; ++sample) ResonatorMaturityAccess::gridStep(engine);
    float reversal = 0;
    for (int cell = 0; cell < 400; ++cell) reversal = std::max(reversal, std::abs(displacement()[static_cast<size_t>(cell)] - initial[static_cast<size_t>(cell)]));
    std::cout << "Grid conservative-energy relative error=" << error << " reversal absolute=" << reversal << '\n';
    require(error < .0001 && reversal < 2.0e-7f, "Grid lossless energy / time reversal");
}
void tensionClock()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (int blockSize : {1, 64, 128, 512, 2048})
        {
            ModalSynth engine;
            engine.setTension(1); engine.setDecayEnvelope(0); engine.setDryWet(1);
            engine.prepare(rate, blockSize);
            const int attackSamples = static_cast<int>(std::round(rate * 0.03));
            for (int start = 0; start < attackSamples; start += blockSize)
            {
                juce::AudioBuffer<float> buffer(2, std::min(blockSize, attackSamples - start));
                for (int channel = 0; channel < 2; ++channel)
                    juce::FloatVectorOperations::fill(buffer.getWritePointer(channel), 0.5f, buffer.getNumSamples());
                juce::MidiBuffer midi; engine.process(buffer, midi);
            }
            const float rising = ResonatorMaturityAccess::envelope(engine);
            require(std::abs(rising - 0.5f * (1.0f - std::exp(-1.0f))) < 0.001f, "Tension 30ms attack clock");
            const int releaseSamples = static_cast<int>(std::round(rate * 0.3));
            for (int start = 0; start < releaseSamples; start += blockSize)
            {
                juce::AudioBuffer<float> buffer(2, std::min(blockSize, releaseSamples - start)); buffer.clear();
                juce::MidiBuffer midi; engine.process(buffer, midi);
            }
            require(std::abs(ResonatorMaturityAccess::envelope(engine) - rising / std::exp(1.0f)) < 0.001f,
                "Tension 300ms release clock");
        }
}
void gridFrozenReference()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (float pitch : {100.0f, 700.0f, 2300.0f})
            for (float inharmonicity : {0.0f, 1.0f})
            {
                ModalSynth engine;
                engine.setSubMode(3); engine.setFrequency(pitch); engine.setInharmonicity(inharmonicity);
                engine.setFreeze(true); engine.prepare(rate, 1);
                const auto displacement = [&]() -> auto& { return ResonatorMaturityAccess::displacement(engine); };
                const auto previous = [&]() -> auto& { return ResonatorMaturityAccess::previous(engine); };
                const auto& mask = ResonatorMaturityAccess::mask(engine);
                const auto& neighbors = ResonatorMaturityAccess::neighbors(engine);
                std::array<double, 401> reference {}, prior {};
                for (int cell : {189, 190, 209, 210})
                    displacement()[static_cast<size_t>(cell)] = previous()[static_cast<size_t>(cell)] = .05f;
                std::copy(displacement().begin(), displacement().end(), reference.begin());
                prior = reference;
                const double target = 40.0 * pitch / (rate * 1.41421356);
                const double budget = std::sqrt(1.0 + .6 * inharmonicity);
                const int steps = static_cast<int>(std::ceil(std::clamp(target * budget / .69, 1.0, 4.0)));
                const double lambda = std::min(target, .69 * steps / budget) / steps;
                const double stiffness = lambda * lambda;
                const auto hamiltonian = [&]
                {
                    double kinetic = 0, strain = 0;
                    for (size_t cell = 0; cell < 400; ++cell)
                    {
                        if (!mask[cell]) continue;
                        const double velocity = reference[cell] - prior[cell];
                        kinetic += .5 * velocity * velocity;
                        double laplacian = 4 * reference[cell];
                        for (int neighbor : neighbors[cell]) laplacian -= reference[static_cast<size_t>(neighbor)];
                        strain += reference[cell] * laplacian;
                    }
                    const double strainDensity = std::max(0.0, strain / 400);
                    const double nonlinearity = .5 * inharmonicity;
                    return kinetic + 200 * stiffness * ((1 + nonlinearity) * strainDensity
                        - nonlinearity * .0001 * std::log1p(strainDensity / .0001));
                };
                const double initialEnergy = hamiltonian();
                double minimumEnergy = initialEnergy, maximumEnergy = initialEnergy;
                double maximumError = 0, maximumField = 0, maximumLocalError = 0;
                for (int sample = 0; sample < 2048; ++sample)
                {
                    std::array<double, 401> localReference {}, localPrior {};
                    std::copy(displacement().begin(), displacement().end(), localReference.begin());
                    std::copy(previous().begin(), previous().end(), localPrior.begin());
                    const auto advance = [&](auto& current, auto& preceding)
                    {
                      for (int step = 0; step < steps; ++step)
                      {
                        double strain = 0;
                        for (size_t cell = 0; cell < 400; ++cell)
                        {
                            if (!mask[cell]) continue;
                            double laplacian = 4 * current[cell];
                            for (int neighbor : neighbors[cell]) laplacian -= current[static_cast<size_t>(neighbor)];
                            strain += current[cell] * laplacian;
                        }
                        const double density = std::max(0.0, strain / 400);
                        const double coefficient = stiffness * (1 + .5 * inharmonicity * density / (density + .0001));
                        for (size_t cell = 0; cell < 400; ++cell)
                        {
                            if (!mask[cell]) { preceding[cell] = 0; continue; }
                            double laplacian = -4 * current[cell];
                            for (int neighbor : neighbors[cell]) laplacian += current[static_cast<size_t>(neighbor)];
                            preceding[cell] = 2 * current[cell] - preceding[cell] + coefficient * laplacian;
                        }
                        current.swap(preceding);
                      }
                    };
                    advance(reference, prior);
                    advance(localReference, localPrior);
                    ResonatorMaturityAccess::gridStep(engine);
                    for (size_t cell = 0; cell < 401; ++cell)
                    {
                        require(std::isfinite(displacement()[cell]) && std::isfinite(previous()[cell]), "frozen Grid internal finite state");
                        maximumError = std::max({maximumError, std::abs(displacement()[cell] - reference[cell]), std::abs(previous()[cell] - prior[cell])});
                        maximumLocalError = std::max({maximumLocalError, std::abs(displacement()[cell] - localReference[cell]), std::abs(previous()[cell] - localPrior[cell])});
                        maximumField = std::max({maximumField, std::abs(static_cast<double>(displacement()[cell])), std::abs(static_cast<double>(previous()[cell]))});
                    }
                    require(displacement()[400] == 0 && previous()[400] == 0, "frozen Grid sentinel");
                    minimumEnergy = std::min(minimumEnergy, hamiltonian());
                    maximumEnergy = std::max(maximumEnergy, hamiltonian());
                }
                std::cout << "Frozen Grid reference sr=" << rate << " pitch=" << pitch << " inharm=" << inharmonicity
                    << " steps=" << steps << " trajectoryError=" << maximumError << " localResidual=" << maximumLocalError << " peakField=" << maximumField
                    << " HamiltonianRatio=[" << minimumEnergy / initialEnergy << ',' << maximumEnergy / initialEnergy
                    << "] finalRatio=" << hamiltonian() / initialEnergy << '\n';
                require(maximumLocalError < 3.0e-7 && maximumField < .1, "frozen Grid double-reference local residual / free-evolution excursion guard");
                if (inharmonicity == 0) require(maximumError < 3.0e-5, "linear frozen Grid double-reference trajectory");
            }
}
void infiniteBoundary()
{
    for (int model : {1, 2})
        for (float decay : {9.5f, 9.55f, 9.6f, 10.0f})
        {
            ModalSynth engine;
            engine.setSubMode(model); engine.setDecay(decay); engine.setBrightness(0.2f);
            engine.prepare(48000, 128);
            juce::AudioBuffer<float> buffer(2, 128); buffer.clear(); juce::MidiBuffer midi;
            engine.process(buffer, midi);
            require(ResonatorMaturityAccess::damping(engine) <= 0.9999f, "infinite feedback margin");
            require(ResonatorMaturityAccess::cutoff(engine) <= 0.99801f, "infinite interpolation overshoots cutoff");
        }
    float maximum = 0;
    for(double rate : {44100.0,48000.0,96000.0})
        for(int model : {1,2})
            for(float decay : {9.54f,9.6f,10.0f})
            {
                ModalSynth engine; engine.setSubMode(model); engine.setDecay(decay); engine.setDryWet(1);
                engine.prepare(rate,128);
                for(int block=0;block<128;++block)
                {
                    if(block==24) engine.setFreeze(true);
                    if(block==72) engine.setFreeze(false);
                    juce::AudioBuffer<float> audio(2,128); audio.clear();
                    if(block==0) audio.setSample(0,0,.05f);
                    juce::MidiBuffer midi; engine.process(audio,midi);
                    const float peak=ResonatorMaturityAccess::internalPeak(engine);
                    maximum=std::max(maximum,peak);
                    require(std::isfinite(peak) && peak<1.0f,"excited high-Decay / Freeze internal string state");
                }
            }
    std::cout<<"High-Decay / Freeze all-voice internal peak="<<maximum<<'\n';
}
void retiredRoutingIdentity()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (int blockSize : {64, 128, 512, 2048})
        {
            DualResonatorProcessor subject, reference;
            for (auto* processor : {&subject, &reference})
            {
                set(*processor, "blend", .37f); set(*processor, "mix", .8f);
                processor->prepareToPlay(rate, 128);
            }
            for (int block = 0; block < 12; ++block)
            {
                set(subject, "routing", static_cast<float>(block % 2));
                set(subject, "bridge", static_cast<float>(block % 3) * .5f);
                set(subject, "bodyGain", static_cast<float>(block % 4) / 3.0f);
                set(subject, "reso_crossFb", static_cast<float>(block % 2) * .1f);
                set(subject, "reso_oct", static_cast<float>(block % 9));
                juce::AudioBuffer<float> actual(2, blockSize), expected(2, blockSize);
                for (int channel = 0; channel < 2; ++channel)
                    for (int sample = 0; sample < blockSize; ++sample)
                        actual.setSample(channel, sample, .06f * std::sin(static_cast<float>(block * blockSize + sample) * (.23f + .1f * channel)));
                expected.makeCopyOf(actual);
                juce::MidiBuffer midi, referenceMidi;
                subject.processBlock(actual, midi); reference.processBlock(expected, referenceMidi);
                for (int channel = 0; channel < 2; ++channel)
                    for (int sample = 0; sample < blockSize; ++sample)
                        require(actual.getSample(channel, sample) == expected.getSample(channel, sample), "retired routing/cross-feedback/octave changed audio");
            }
        }
}
void modeMorphContract()
{
    // Model automation changes one feedback/positioned-pickup history
    // in place. Check a full sweep and a rapid return after holding Dispersion.
    for (double rate : {44100.0, 48000.0})
    {
        DualResonatorProcessor processor;
        set(processor, "blend", 0); set(processor, "mix", 1);
        set(processor, "reso_c4On", 1.0f); set(processor, "reso_c5On", 1.0f); set(processor, "reso_c6On", 1.0f);
        set(processor, "reso_buzz", 0.6f); set(processor, "reso_exciteAir", 0.5f);
        processor.prepareToPlay(rate, 128);
        juce::MidiBuffer midi;
        const int blockSize = 128;
        juce::AudioBuffer<float> block(2, blockSize);

        auto renderBlock = [&](float mode)
        {
            set(processor, "reso_combMode", mode);
            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < blockSize; ++sample)
                    block.setSample(channel, sample, .07f * std::sin(
                        juce::MathConstants<float>::twoPi * 220.0f
                            * static_cast<float>(sample) / static_cast<float>(rate)));
            processor.processBlock(block, midi);
        };

        float previous = 0.0f, stepSum = 0.0f, peakStep = 0.0f;
        int stepCount = 0;
        for (int phase = 0; phase <= 600; ++phase)
        {
            const float mode = phase <= 300 ? phase / 300.0f : 2.0f - (phase - 300) / 300.0f;
            renderBlock(mode);
            for (int sample = 0; sample < blockSize; ++sample)
            {
                const float current = block.getSample(0, sample);
                require(std::isfinite(current) && std::abs(current) < 4.0f,
                    "morph sweep stays finite and bounded");
                const float step = std::abs(current - previous);
                stepSum += step; peakStep = juce::jmax(peakStep, step);
                ++stepCount;
                previous = current;
            }
        }
        const float averageStep = stepSum / static_cast<float>(stepCount);
        require(peakStep < juce::jmax(0.05f, 60.0f * averageStep),
            "morph sweep is sample-continuous (no stale-tail jump)");

        // Hold Dispersion for several seconds, then return to Harmonic.
        for (int round = 0; round < 40; ++round) renderBlock(0.0f);
        for (int round = 0; round < 900; ++round) renderBlock(2.0f);
        for (int round = 0; round < 40; ++round)
        {
            renderBlock(0.0f);
            for (int sample = 0; sample < blockSize; ++sample)
            {
                const float current = block.getSample(0, sample);
                require(std::isfinite(current) && std::abs(current) < 4.0f,
                    "morph-back after holding Dispersion stays bounded");
            }
        }

        for (const char* extension : {"reso_classicDispersion", "reso_modelExtension"})
            for (const float mode : {0.0f, 1.0f, 1.5f, 2.0f})
            {
                for (int round = 0; round < 30; ++round) renderBlock(mode);
                float last = block.getSample(0, blockSize - 1);
                for (const float selected : {1.0f, 0.0f})
                {
                    set(processor, extension, selected);
                    for (int round = 0; round < 30; ++round)
                    {
                        renderBlock(mode);
                        for (int sample = 0; sample < blockSize; ++sample)
                        {
                            const float current = block.getSample(0, sample);
                            require(std::isfinite(current) && std::abs(current) < 4.0f
                                    && std::abs(current - last) < juce::jmax(0.05f, 60.0f * averageStep),
                                    "extended model transitions stay bounded and sample-continuous");
                            last = current;
                        }
                    }
                }
            }
    }
}
void masterLimiterContract()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        OutputLimiter limiter, disabled;
        limiter.prepare(rate); disabled.prepare(rate);
        for (int sample = 0; sample < 12000; ++sample)
        {
            const float left = sample == 0 ? 4.0f : .12f;
            float frame[] {left, left * -.25f}, off[] {left, left * -.25f};
            limiter.processFrame(frame, 2, true); disabled.processFrame(off, 2, false);
            require(off[0] == left && off[1] == left * -.25f, "limiter off is not exact identity");
            require(std::abs(frame[0]) <= OutputLimiter::ceiling && frame[1] == frame[0] * -.25f, "limiter ceiling / stereo linkage");
            if (sample == 0) require(frame[0] == OutputLimiter::ceiling, "limiter must act on first sample without delay");
            if (sample == static_cast<int>(rate * .08))
                require(frame[0] > .08f && frame[0] < .09f, "80ms limiter release");
        }
    }
    for (int channels : {1, 2})
        for (float blend : {0.0f, .5f, 1.0f})
            for (float mix : {0.0f, .5f, 1.0f})
            {
                DualResonatorProcessor actual, raw;
                for (auto* processor : {&actual, &raw})
                {
                    auto layout = processor->getBusesLayout();
                    layout.inputBuses.set(0, channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
                    layout.outputBuses.set(0, layout.inputBuses[0]);
                    require(processor->setBusesLayout(layout), "limiter mono/stereo layout");
                    set(*processor, "mix", mix); set(*processor, "blend", blend); set(*processor, "outputDb", 12);
                    processor->prepareToPlay(48000, 64);
                }
                set(actual, "reso_outGuard", 1);
                require(actual.getLatencySamples() == 0, "limiter introduces latency");
                OutputLimiter independent; independent.prepare(48000);
                for (int block = 0; block < 16; ++block)
                {
                    juce::AudioBuffer<float> limited(channels, 256), expected(channels, 256);
                    for (int channel = 0; channel < channels; ++channel)
                        for (int sample = 0; sample < 256; ++sample)
                            limited.setSample(channel, sample, 1.7f * std::sin(static_cast<float>(sample + block * 256) * (.13f + .07f * channel)));
                    expected.makeCopyOf(limited);
                    juce::MidiBuffer midi, referenceMidi;
                    actual.processBlock(limited, midi); raw.processBlock(expected, referenceMidi);
                    for (int sample = 0; sample < 256; ++sample)
                    {
                        float frame[] {expected.getSample(0, sample), channels == 2 ? expected.getSample(1, sample) : 0};
                        independent.processFrame(frame, channels, true);
                        for (int channel = 0; channel < channels; ++channel)
                            require(std::abs(limited.getSample(channel, sample)) <= OutputLimiter::ceiling
                                && std::abs(limited.getSample(channel, sample) - frame[channel]) < 2.0e-6f, "master limiter is not after both engines, Mix and Output");
                    }
                }
                set(actual, "bypass", 1);
                for (int block = 0; block < 24; ++block)
                {
                    juce::AudioBuffer<float> bypassed(channels, 64);
                    for (int channel = 0; channel < channels; ++channel) juce::FloatVectorOperations::fill(bypassed.getWritePointer(channel), 2.0f, 64);
                    juce::MidiBuffer midi; actual.processBlock(bypassed, midi);
                    if (block == 23) require(bypassed.getSample(0, 0) == 2.0f, "bypass must return raw input above ceiling");
                }
            }
}
void chordRegisterContract()
{
    for (int table : {0, 1, 7, 12, 19})
    {
        Resochord engine;
        engine.setActiveCombCount(6);
        engine.setChordFollowsStringFrequency(true);
        engine.setScaleMode(Resochord::ScaleMode::Chord);
        engine.setChordTable(table); engine.setCombFrequency(0, 261.63f); engine.prepare(48000, 64);
        juce::AudioBuffer<float> audio(2, 64); audio.clear(); juce::MidiBuffer midi;
        engine.process(audio, midi);
        std::array<float, 6> before {};
        for (int string = 0; string < 6; ++string) before[static_cast<size_t>(string)] = engine.getCombFrequencyHz(string);
        engine.setCombFrequency(0, 523.25f);
        engine.process(audio, midi);
        for (int string = 0; string < 6; ++string)
            require(std::abs(engine.getCombFrequencyHz(string) / before[static_cast<size_t>(string)] - 2.0f) < .001f, "String 1 octave must move all chord voices");
    }
}
void inharmonicPartitioning()
{
    std::vector<float> reference;
    for(int blockSize : {64,128,512,2048})
    {
        ModalSynth engine;engine.setSubMode(2);engine.setInharmonicity(1);engine.setDecay(8.5f);engine.setDryWet(1);engine.prepare(48000,blockSize);
        std::vector<float> result(16384);
        for(int start=0;start<8192;start+=blockSize)
        {
            juce::AudioBuffer<float> audio(2,blockSize);
            for(int channel=0;channel<2;++channel)
                for(int sample=0;sample<blockSize;++sample)
                    audio.setSample(channel,sample,start+sample<1024?.05f*std::sin(static_cast<float>(start+sample)*(.21f+.1f*channel)):0.0f);
            juce::MidiBuffer midi;engine.process(audio,midi);
            for(int channel=0;channel<2;++channel)
                std::copy(audio.getReadPointer(channel),audio.getReadPointer(channel)+blockSize,result.begin()+channel*8192+start);
        }
        if(reference.empty()) reference=result;
        require(result==reference,"Inharmonic per-channel random / bridge state partition invariance");
    }
}
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc==3 && juce::String(argv[1])=="--presets")
    {
        const auto files=juce::File(juce::String::fromUTF8(argv[2])).findChildFiles(juce::File::findFiles,false,"*.resonator");
        require(files.size()>=8,"at least eight presets");
        for(const auto& file : files)
        {
            std::cout<<"Testing preset "<<file.getFileName()<<std::endl;
            juce::MemoryBlock input,saved;
            require(file.loadFileAsData(input),"read preset");
            DualResonatorProcessor first,second;
            require(first.setPresetInformation(input.getData(),static_cast<int>(input.getSize())),"load preset");
            first.getPresetInformation(saved);
            require(second.setPresetInformation(saved.getData(),static_cast<int>(saved.getSize())),"preset roundtrip");
            first.prepareToPlay(48000,128);second.prepareToPlay(48000,128);
            for(int block=0;block<32;++block)
            {
                juce::AudioBuffer<float> actual(2,128),reference(2,128); actual.clear();
                if(block==0) actual.setSample(0,0,.02f);
                reference.makeCopyOf(actual);
                juce::MidiBuffer midi,referenceMidi;
                if(block==0) midi.addEvent(juce::MidiMessage::noteOn(1,60,static_cast<juce::uint8>(90)),13);
                referenceMidi=midi;
                first.processBlock(actual,midi);second.processBlock(reference,referenceMidi);
                for(int channel=0;channel<2;++channel)
                    for(int sample=0;sample<128;++sample)
                        if(!std::isfinite(actual.getSample(channel,sample)) || actual.getSample(channel,sample)!=reference.getSample(channel,sample))
                        {
                            std::cerr<<"Preset mismatch: "<<file.getFileName()<<" block="<<block<<" sample="<<sample
                                <<" actual="<<actual.getSample(channel,sample)<<" expected="<<reference.getSample(channel,sample)<<std::endl;
                            return 1;
                        }
            }
            std::cout<<"PASS preset "<<file.getFileName()<<'\n';
        }
        // P3 preset browser: scan, manifest tags, wrap-around stepping, loading via the sound path.
        {
            const juce::File folder(juce::String::fromUTF8(argv[2]));
            PresetLibrary library;
            library.scan({ folder });
            require(static_cast<int>(library.entries().size()) == files.size(), "library lists every factory preset");
            const int halo = library.indexOf(folder.getChildFile("Glass Halo.resonator"));
            require(halo >= 0 && library.entries()[static_cast<size_t>(halo)].tag.isNotEmpty()
                    && library.entries()[static_cast<size_t>(halo)].purpose.isNotEmpty(), "manifest supplies tag and purpose");
            for (const auto& entry : library.entries())
                require(entry.tag == "STRINGS" || entry.tag == "HYBRID" || entry.tag == "BODY", ("factory tag derived from blend: " + entry.name.toStdString()).c_str());
            const int last = static_cast<int>(library.entries().size()) - 1;
            require(library.step(last, 1) == 0 && library.step(0, -1) == last && library.step(-1, 1) == 0, "preset stepping wraps");
            DualResonatorProcessor processor, reference;
            processor.setEditorPreferences({ 1, 1080, 720 });
            juce::MemoryBlock before, after, expected, file;
            processor.getPresetInformation(before);
            require(library.load(halo, processor), "library loads a preset");
            processor.getPresetInformation(after);
            require(folder.getChildFile("Glass Halo.resonator").loadFileAsData(file)
                    && reference.setPresetInformation(file.getData(), static_cast<int>(file.getSize())), "reference load");
            reference.getPresetInformation(expected);
            require(after == expected && after != before && processor.getEditorPreferences().skin == 1, "library load equals file load and keeps UI prefs");
            require(!library.load(-1, processor) && !library.load(last + 1, processor), "out-of-range load rejected");
            std::cout << "PASS preset library (" << library.entries().size() << " entries)\n";
        }
        // P3 telemetry: meters, limiter reduction, scope and last note, read without touching audio.
        {
            DualResonatorProcessor processor;
            auto set = [&](const char* id, float v) { auto* p = processor.apvts.getParameter(id); p->setValueNotifyingHost(p->convertTo0to1(v)); };
            set("reso_outGuard", 1); set("outputDb", 12); set("mix", 0);
            processor.prepareToPlay(48000, 256);
            juce::AudioBuffer<float> audio(2, 256);
            for (int i = 0; i < 256; ++i) for (int ch = 0; ch < 2; ++ch) audio.setSample(ch, i, (i % 16 < 8 ? 0.6f : -0.6f) * (ch ? 0.5f : 1.0f));
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 64, static_cast<juce::uint8>(100)), 3);
            processor.processBlock(audio, midi);
            const auto t = processor.readTelemetry();
            require(t.peak[0] > 0.5f && t.peak[0] <= 0.97f && t.peak[1] > 0.0f, "peak meter sees the limited output");
            require(t.gainReductionDb < -3.0f, "limiter reduction is reported");
            require(t.lastNote == 64 && t.lastVelocity == 100 && !t.bypassed && t.resochordAwake && t.modalAwake, "note and engine state reported");
            require(t.stringPeak[0] > 0.0f && t.stringPeak[5] == 0.0f, "per-string energy: enabled string rings, disabled string is silent");
            const auto again = processor.readTelemetry();
            require(again.peak[0] == 0.0f && again.gainReductionDb == 0.0f, "reading resets the peak and reduction accumulators");
            std::vector<float> scope(64);
            require(processor.readScope(scope.data(), 64) == 64
                    && std::any_of(scope.begin(), scope.end(), [](float v) { return std::abs(v) > 0.1f; }), "scope holds recent output");
            set("bypass", 1);
            processor.processBlock(audio, midi);
            require(processor.readTelemetry().bypassed, "bypass reported");
            std::cout << "PASS telemetry\n";
        }
        return 0;
    }
    if (argc == 2)
    {
        ModalSynth engine; engine.prepare(48000,128);
        auto* topology = new juce::DynamicObject();
        juce::Array<juce::var> mask, neighbors;
        for (int cell=0;cell<400;++cell)
        {
            mask.add(static_cast<int>(ResonatorMaturityAccess::mask(engine)[static_cast<size_t>(cell)]));
            juce::Array<juce::var> row;
            for(int next : ResonatorMaturityAccess::neighbors(engine)[static_cast<size_t>(cell)]) row.add(next);
            neighbors.add(row);
        }
        topology->setProperty("mask",mask); topology->setProperty("neighbors",neighbors);
        if(!juce::File(juce::String::fromUTF8(argv[1])).replaceWithText(juce::JSON::toString(juce::var(topology)))) return 1;
    }
    int failures = 0;
    for (const auto& test : std::vector<std::pair<const char*, std::function<void()>>>{
        {"Fixed parallel / retired controls", retiredRoutingIdentity}, {"Master limiter", masterLimiterContract}, {"G0-B Grid", gridTopology},
        {"Chord follows String 1 register", chordRegisterContract}, {"G0-B Energy", gridEnergyAndReversal},
        {"G0-C Tension", tensionClock}, {"G0-D Infinite", infiniteBoundary}, {"G0-D Inharmonic clock",inharmonicPartitioning},
        {"G0-B Frozen reference",gridFrozenReference}, {"Single-history model morph", modeMorphContract}})
    {
        try { test.second(); std::cout << "PASS " << test.first << '\n'; }
        catch (const std::exception& error) { ++failures; std::cout << "FAIL " << test.first << ": " << error.what() << '\n'; }
    }
    return failures == 0 ? 0 : 1;
}
