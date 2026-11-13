#include "dsp/Resochord.h"
#include "dsp/ModalSynth.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
#include <stdexcept>

int runModalPoleCalibration(const juce::File& output);
int runModalPositionCalibration(const juce::File& manifest, const juce::File& output);

namespace
{
void require(bool okay,const char* message) { if(!okay) throw std::runtime_error(message); }
void writeWave(const juce::File& path,const juce::AudioBuffer<float>& buffer,double rate)
{
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream=path.createOutputStream();
    const auto options=juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(2).withBitsPerSample(32)
        .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer=format.createWriterFor(stream,options);
    require(writer && writer->writeFromAudioSampleBuffer(buffer,0,buffer.getNumSamples()),"research WAV");
}
juce::var render(const juce::File& output,const juce::String& name,bool strings,bool candidate,float frequency,float material,int quantized,bool full)
{
    constexpr double rate=48000;
    constexpr int blockSize=128;
    const int length=full?144000:4096;
    Resochord stringEngine;
    ModalSynth body;
    if(strings)
    {
        stringEngine.setActiveCombCount(1); stringEngine.setCombEnabled(0,true);
        stringEngine.setCombFrequency(0,frequency); stringEngine.setCombFeedback(0,.92f); stringEngine.setCombDamping(0,8000);
        stringEngine.setStringLoop(true); stringEngine.setBuzz(.8f); stringEngine.setShimmer(.4f); stringEngine.setDryWet(1);
        stringEngine.setExperimentalPickupLimit(candidate); stringEngine.prepare(rate,blockSize);
    }
    else
    {
        body.setFrequency(frequency); body.setDryWet(1); body.setDecay(1.5f); body.setShape(.37f); body.setMaterial(material);
        body.setExcitationPosition(.27f); body.setListeningPosition(.41f); body.setDecayEnvelope(0); body.setNumModes(24);
        body.setScaleMode(2); body.setExperimentalQuantizedModes(quantized);
        body.setExperimentalMaterialLoss(candidate); body.prepare(rate,blockSize);
    }
    juce::AudioBuffer<float> audio(2,length),input(2,length),block(2,blockSize);
    juce::Array<juce::var> cpu;
    uint32_t seed=20261016;
    for(int start=0;start<length;start+=blockSize)
    {
        const int count=std::min(blockSize,length-start);
        block.setSize(2,count,false,false,true);
        for(int sample=0;sample<count;++sample)
        {
            seed=1664525u*seed+1013904223u;
            const float value=.08f*static_cast<float>(static_cast<int32_t>(seed))/2147483648.0f
                *std::exp(-static_cast<float>(start+sample)/384.0f);
            for(int channel=0;channel<2;++channel) {block.setSample(channel,sample,value); input.setSample(channel,start+sample,value);}
        }
        juce::MidiBuffer midi;
        const double began=juce::Time::getMillisecondCounterHiRes();
        if(strings) stringEngine.process(block,midi); else body.process(block,midi);
        cpu.add(juce::Time::getMillisecondCounterHiRes()-began);
        for(int channel=0;channel<2;++channel)
            for(int sample=0;sample<count;++sample)
            {
                const float value=block.getSample(channel,sample);
                require(std::isfinite(value) && std::abs(value)<8,"research stability");
                audio.setSample(channel,start+sample,value);
            }
    }
    juce::Array<juce::var> frequencies;
    if(!strings)
        for(int mode=0;mode<body.getPublishedResonanceCount();++mode) frequencies.add(body.getPublishedResonanceFrequencyHz(mode));
    if(full) {writeWave(output.getChildFile(name+".wav"),audio,rate);writeWave(output.getChildFile(name+"-input.wav"),input,rate);}
    auto* job=new juce::DynamicObject();
    job->setProperty("id",name);job->setProperty("frequency",frequency);job->setProperty("material",material);
    job->setProperty("quantizedModes",quantized);job->setProperty("experimental",candidate);job->setProperty("seed",20261016);
    job->setProperty("rate",rate);job->setProperty("block",blockSize);job->setProperty("samples",length);
    job->setProperty("stimulus","deterministic white-noise hit, peak scale .08, exponential 8ms");
    job->setProperty("fixedSettings",strings
        ? "one enabled string; 100% wet; feedback .92; damping 8000Hz; StringLoop On; Buzz .8; Shimmer .4; others engine defaults"
        : "100% wet; Decay 1.5s; Shape .37; excitation .27; listen .41; DecayEnvelope 0; 24 modes; ScaleAll C major; others engine defaults");
    auto* result=new juce::DynamicObject();result->setProperty("job",juce::var(job)); result->setProperty("callbackMs",cpu);
    result->setProperty("finite",true);result->setProperty("latency",0);result->setProperty("frequencies",frequencies);
    return juce::var(result);
}
}
int main(int argc,char** argv)
{
    try
    {
        juce::ScopedJuceInitialiser_GUI gui;
        if (argc == 3 && juce::String::fromUTF8(argv[1]) == "--modal-pole-calibration")
            return runModalPoleCalibration(juce::File(juce::String::fromUTF8(argv[2])));
        if (argc == 4 && juce::String::fromUTF8(argv[1]) == "--modal-position-calibration")
            return runModalPositionCalibration(juce::File(juce::String::fromUTF8(argv[2])),
                                               juce::File(juce::String::fromUTF8(argv[3])));
        const bool full=argc==2;
        juce::File root=full?juce::File(juce::String::fromUTF8(argv[1])):juce::File::getSpecialLocation(juce::File::tempDirectory);
        if(full) require(!root.exists() && root.createDirectory().wasOk(),"new research output directory required");
        for(bool candidate : {false,true})
        {
            const auto output=root.getChildFile(candidate?"candidate":"reference");
            if(full) require(output.createDirectory().wasOk(),"research directory");
            juce::Array<juce::var> rows;
            for(float frequency : {220.0f,440.3f,1760.0f})
            {
                rows.add(render(output,"R_A_"+juce::String(juce::roundToInt(frequency)),true,candidate,frequency,0,512,full));
                for(int material : {0,1,2})
                    rows.add(render(output,"M_A_"+juce::String(material)+"_"+juce::String(juce::roundToInt(frequency)),false,candidate,frequency,
                        static_cast<float>(material),512,full));
            }
            if(full) require(output.getChildFile("renders.json").replaceWithText(juce::JSON::toString(rows)),"research metadata");
        }
        if(full)
        {
            auto output=root.getChildFile("tonal");output.createDirectory();
            juce::Array<juce::var> rows;
            for(int quantized : {0,3,512})
                rows.add(render(output,"tonal_"+juce::String(quantized),false,false,220,2,quantized,true));
            require(output.getChildFile("renders.json").replaceWithText(juce::JSON::toString(rows)),"tonal metadata");
        }
        std::cout<<"PASS: offline-only R-A / M-A candidates finite; no default-path admission or listening claim\n";
        return 0;
    }
    catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
