#include "dsp/ModalSynth.h"
#include <juce_audio_formats/juce_audio_formats.h>

#include <complex>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <stdexcept>

namespace
{
constexpr double frequency = 220.0;
constexpr double t60 = 3.0;
constexpr float impulse = 0.05f;

void writeWave(const juce::File& target, const juce::AudioBuffer<float>& audio, int rate)
{
    std::unique_ptr<juce::OutputStream> stream = target.createOutputStream();
    juce::WavAudioFormat format;
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(2)
        .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer = format.createWriterFor(stream, options);
    if (!writer || !writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()))
        throw std::runtime_error("could not write pole calibration WAV");
}

double responseMagnitude(double b0, double b1, double b2, double a1, double a2,
                         std::complex<double> zInv)
{
    const auto zInv2 = zInv * zInv;
    return std::abs((b0 + b1 * zInv + b2 * zInv2) / (1.0 + a1 * zInv + a2 * zInv2));
}
}

struct ModalPoleCalibration
{
    static void render(const juce::File& output, std::ostream& coefficients, int rate)
    {
        ModalSynth body;
        body.prepare(rate, 128);
        ModalSynth::Mode mode;
        mode.frequency = static_cast<float>(frequency);
        mode.q = static_cast<float>(juce::MathConstants<double>::pi * frequency * t60 / std::log(1000.0));
        mode.amplitude = 1.0f;
        body.recalculateMode(mode);

        const double angle = 2.0 * juce::MathConstants<double>::pi * frequency / rate;
        const double radius = std::exp(-std::log(1000.0) / (rate * t60));
        const auto pole = std::polar(radius, angle);
        const double a1 = -2.0 * pole.real();
        const double a2 = std::norm(pole);
        const auto zInv = std::polar(1.0, -angle);
        const double peakGain = responseMagnitude(mode.b0, mode.b1, mode.b2, mode.a1, mode.a2, zInv);
        const double b0 = peakGain / responseMagnitude(1.0, 0.0, -1.0, a1, a2, zInv);

        const auto name = "poles-" + juce::String(rate) + ".wav";
        // Both paths use the same unit pickup and band-pass numerator shape.
        // A conjugate pole pair gives a homogeneous output 2*Re(residue*pole^n).
        // The reference uses the matched numerator response for samples 0 and 1.
        juce::AudioBuffer<float> audio(2, 4 * rate);
        const double y0 = b0 * impulse;
        const double y1 = -a1 * y0;
        const std::complex<double> residue{0.5 * y0, (y0 * pole.real() - y1) / (2.0 * pole.imag())};
        auto state = residue;
        for (int sample = 0; sample < audio.getNumSamples(); ++sample)
        {
            audio.setSample(0, sample, body.processSample(mode, 0, sample == 0 ? impulse : 0.0f));
            if (sample == 2)
            {
                // b2*x[0] gives the last driven sample before free ring-down.
                state -= residue;
            }
            audio.setSample(1, sample, static_cast<float>(2.0 * state.real()));
            state *= pole;
        }
        writeWave(output.getChildFile(name), audio, rate);
        coefficients << rate << ',' << frequency << ',' << t60 << ',' << impulse << ',' << mode.q << ','
                     << mode.b0 << ',' << mode.b1 << ',' << mode.b2 << ',' << mode.a1 << ',' << mode.a2 << ','
                     << b0 << ',' << a1 << ',' << a2 << '\n';
    }
};

int runModalPoleCalibration(const juce::File& output)
{
    if (output.exists() || output.createDirectory().failed())
        throw std::runtime_error("new pole calibration output directory required");
    const auto path = std::filesystem::u8path(output.getChildFile("coefficients.csv").getFullPathName().toStdString());
    std::ofstream coefficients(path);
    coefficients.imbue(std::locale::classic());
    coefficients << std::setprecision(std::numeric_limits<double>::max_digits10)
                 << "rate,target_hz,target_t60,impulse,q,rbj_b0,rbj_b1,rbj_b2,rbj_a1,rbj_a2,"
                    "explicit_b0,explicit_a1,explicit_a2\n";
    for (const int rate : {44100, 48000, 96000, 192000})
        ModalPoleCalibration::render(output, coefficients, rate);
    coefficients.close();
    if (!coefficients)
        throw std::runtime_error("could not write pole calibration coefficients");
    return 0;
}
