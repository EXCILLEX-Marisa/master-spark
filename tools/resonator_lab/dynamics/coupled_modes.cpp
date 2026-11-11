#include <juce_core/juce_core.h>

#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace
{
using Complex = std::complex<double>;
using State = std::array<Complex, 2>;
using TraceSample = std::array<double, 4>;
constexpr double tau = 6.283185307179586476925286766559;

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

double number(const juce::var& value)
{
    require(value.isDouble() || value.isInt() || value.isInt64(), "Expected a number");
    const double result = static_cast<double>(value);
    require(std::isfinite(result), "Non-finite parameter");
    return result;
}

std::array<double, 2> pair(const juce::var& value)
{
    require(value.isArray() && value.size() == 2, "Expected two values");
    return {number(value[0]), number(value[1])};
}

struct Coupling
{
    double from, to, start, duration;

    double at(double t) const noexcept
    {
        if (duration == 0.0 || t >= start + duration)
            return to;
        if (t <= start)
            return from;
        const double u = (t - start) / duration;
        return from + (to - from) * u * u * (3.0 - 2.0 * u);
    }
};

// The exact exponential of a constant Hermitian 2x2 matrix uses
// (H - trace(H)/2 I)^2 = radius^2 I. Surround it with half damping steps.
// This split is contractive without an input and second order for smooth H(t).
class CoupledModes
{
public:
    CoupledModes(std::array<double, 2> offset, std::array<double, 2> t60, double dt)
        : meanPhase(std::polar(1.0, -0.5 * (offset[0] + offset[1]) * dt)),
          detuning(0.5 * (offset[0] - offset[1])), step(dt),
          decay {std::exp(-0.5 * std::log(1000.0) * dt / t60[0]),
                 std::exp(-0.5 * std::log(1000.0) * dt / t60[1])}
    {
    }

    State advance(State state, double coupling) noexcept
    {
        if (coupling != lastCoupling)
        {
            const double radius = std::hypot(detuning, coupling);
            const double sineOverRadius = radius == 0.0 ? step : std::sin(radius * step) / radius;
            const double cosine = std::cos(radius * step);
            diagonalA = meanPhase * Complex(cosine, -detuning * sineOverRadius);
            diagonalB = meanPhase * Complex(cosine, detuning * sineOverRadius);
            offDiagonal = meanPhase * Complex(0.0, -coupling * sineOverRadius);
            lastCoupling = coupling;
        }
        const Complex a = state[0] * decay[0];
        const Complex b = state[1] * decay[1];
        return {decay[0] * (diagonalA * a + offDiagonal * b),
                decay[1] * (offDiagonal * a + diagonalB * b)};
    }

private:
    Complex meanPhase;
    double detuning, step;
    std::array<double, 2> decay;
    double lastCoupling = std::numeric_limits<double>::quiet_NaN();
    Complex diagonalA, diagonalB, offDiagonal;
};

void simulate(const juce::var& item, double carrier, const std::filesystem::path& output)
{
    const auto id = item["id"].toString();
    require(id.isNotEmpty() && id.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-"),
            "Invalid experiment id");
    const auto frequencies = pair(item["frequencies_hz"]);
    const auto t60 = pair(item["t60_s"]);
    const auto initial = pair(item["initial_amplitude"]);
    const double rate = number(item["sample_rate"]);
    const double duration = number(item["duration_s"]);
    const auto& control = item["coupling"];
    const Coupling coupling {number(control["start_hz"]), number(control["end_hz"]),
                             number(control["start_s"]), number(control["duration_s"])};
    require(t60[0] > 0.0 && t60[1] > 0.0 && rate > 0.0 && duration > 0.0
                && coupling.start >= 0.0 && coupling.duration >= 0.0, "Invalid case parameters");
    const double samples = rate * duration;
    require(samples < static_cast<double>(std::numeric_limits<int>::max())
                && std::abs(samples - std::round(samples)) < 1.0e-7,
            "Duration must describe an integer sample count");
    const auto count = static_cast<std::size_t>(std::round(samples));
    const auto filename = output / (id.toStdString() + ".f64");
    std::vector<TraceSample> trace(count + 1);
    std::ofstream timing(output / (id.toStdString() + ".timing.csv"));
    require(timing.good(), "Cannot write timing");
    timing << "elapsed_ns\n";
    for (int trial = 0; trial < 6; ++trial)
    {
        CoupledModes model({tau * (frequencies[0] - carrier), tau * (frequencies[1] - carrier)},
                           t60, 1.0 / rate);
        State state {initial[0], initial[1]};
        const auto begin = std::chrono::steady_clock::now();
        for (std::size_t n = 0; n < count; ++n)
        {
            trace[n] = {state[0].real(), state[0].imag(), state[1].real(), state[1].imag()};
            state = model.advance(state, tau * coupling.at((static_cast<double>(n) + 0.5) / rate));
        }
        trace.back() = {state[0].real(), state[0].imag(), state[1].real(), state[1].imag()};
        const auto elapsed = std::chrono::steady_clock::now() - begin;
        timing << std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count() << '\n';
    }
    require(timing.good(), "Timing write failed");
    std::ofstream file(filename, std::ios::binary);
    file.write(reinterpret_cast<const char*>(trace.data()),
               static_cast<std::streamsize>(trace.size() * sizeof(TraceSample)));
    require(file.good(), "Trace write failed");
}
}

int main(int argc, char** argv)
{
    try
    {
        require(argc == 3, "Usage: ResonatorDynamicsLab experiment.json output-directory");
        static_assert(sizeof(double) == 8 && sizeof(TraceSample) == 32);
        const std::uint16_t endianCheck = 1;
        require(*reinterpret_cast<const unsigned char*>(&endianCheck) == 1, "Expected little endian");
        juce::var manifest;
        const auto input = juce::File(juce::String::fromUTF8(argv[1]));
        require(input.existsAsFile() && juce::JSON::parse(input.loadFileAsString(), manifest).wasOk(),
                "Cannot read experiment manifest");
        require(number(manifest["schema"]) == 1 && manifest["model"].toString() == "coupled_modes",
                "Unknown experiment schema or model");
        const auto* cases = manifest["cases"].getArray();
        require(cases != nullptr && !cases->isEmpty(), "No experiment cases");
        const auto output = std::filesystem::u8path(argv[2]);
        require(std::filesystem::create_directory(output), "Output directory must be new");
        for (const auto& item : *cases)
            simulate(item, number(manifest["carrier_hz"]), output);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
