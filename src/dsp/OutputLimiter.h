#pragma once
#include <algorithm>
#include <cmath>

class OutputLimiter
{
public:
    static constexpr float ceiling = .966050879f;
    void prepare(double rate) noexcept
    {
        release_ = 1.0f - std::exp(-1.0f / (static_cast<float>(rate > 0 ? rate : 48000) * .080f));
        reset();
    }
    void reset() noexcept { gain_ = 1.0f; }
    float gain() const noexcept { return gain_; }   // current gain (1 = no reduction), for metering
    void processFrame(float* frame, int channels, bool enabled) noexcept
    {
        if (!enabled) { reset(); return; }
        float peak = 0;
        for (int channel = 0; channel < channels; ++channel)
        {
            if (!std::isfinite(frame[channel])) frame[channel] = 0;
            peak = std::max(peak, std::abs(frame[channel]));
        }
        // Current-frame stereo peak sets immediate gain: no look-ahead buffer.
        // Release toward unity over 80ms; the same gain preserves stereo ratios.
        const float required = peak > ceiling ? ceiling / peak : 1.0f;
        gain_ = std::min(required, gain_ + release_ * (1.0f - gain_));
        for (int channel = 0; channel < channels; ++channel)
            frame[channel] = std::clamp(frame[channel] * gain_, -ceiling, ceiling);
    }
private:
    float release_ = 1.0f, gain_ = 1.0f;
};
