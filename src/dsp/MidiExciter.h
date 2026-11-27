#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace ms::dsp
{
class StrikeExciter
{
public:
    void prepare(double rate) noexcept
    {
        sampleRate_ = static_cast<float>(std::max(rate, 1.0));
        decay_ = std::pow(0.001f, 1.0f / std::max(1.0f, sampleRate_ * 0.010f));
        reset();
    }

    void reset() noexcept
    {
        envelope_ = amplitude_ = phase_ = displacement_ = hammerVelocity_ = 0;
        contact_ = false;
    }

    void setHammer(float blend, float hardness) noexcept
    {
        blend_ = std::isfinite(blend) ? std::clamp(blend, 0.0f, 1.0f) : 0.0f;
        hardness = std::isfinite(hardness) ? std::clamp(hardness, 0.0f, 1.0f) : 0.5f;
        stiffness_ = 4 + 60 * hardness * hardness;
    }

    void trigger(float velocity, float frequency) noexcept
    {
        frequency_ = frequency;
        envelope_ = 1;
        amplitude_ = 0.2f + 0.8f * velocity;
        hammerVelocity_ = (0.004f + 0.020f * velocity) * (1 + 0.5f * blend_);
        displacement_ = 0;
        contact_ = true;
    }

    float next(bool pitched) noexcept
    {
        float pulse = 0;
        if (envelope_ > 0.001f)
        {
            pulse = envelope_ * amplitude_ * 30;
            if (pitched)
            {
                phase_ += frequency_ / sampleRate_;
                phase_ -= std::floor(phase_);
                pulse = std::sin(phase_ * 6.28318530717958647692f) * envelope_ * amplitude_ * 30;
            }
            envelope_ *= decay_;
        }

        float force = 0;
        if (contact_)
        {
            displacement_ += hammerVelocity_ / sampleRate_;
            if (displacement_ > 0)
            {
                force = stiffness_ * std::pow(displacement_, 1.3f) * 30;
                hammerVelocity_ -= force / sampleRate_ * 0.033f;
                if (hammerVelocity_ <= 0) { contact_ = false; force = 0; }
            }
            else contact_ = false;
        }
        return pulse * (1 - blend_) + force * blend_;
    }

private:
    float sampleRate_ = 48000, decay_ = 0.999f;
    float blend_ = 0, stiffness_ = 19;
    float frequency_ = 220, envelope_ = 0, amplitude_ = 0, phase_ = 0;
    float displacement_ = 0, hammerVelocity_ = 0;
    bool contact_ = false;
};

class SustainExciter
{
public:
    void prepare(double rate) noexcept
    {
        attack_ = static_cast<int>(std::max(1.0, std::round(rate * 0.005)));
        release_ = static_cast<int>(std::max(1.0, std::round(rate * 0.040)));
        highpass_ = coefficient(60, rate);
        lowpass_ = coefficient(6000, rate);
        reset();
    }

    void reset() noexcept
    {
        held_.fill({});
        serial_ = latest_ = 0;
        current_ = target_ = step_ = low_ = high_ = 0;
        remaining_ = 0;
        rng_ = 0x84bb4091u;
    }

    void noteOn(int channel, int note, float velocity) noexcept
    {
        held_[index(channel, note)] = { ++serial_, velocity };
        latest_ = serial_;
        setTarget(velocity);
    }

    void noteOff(int channel, int note) noexcept
    {
        const auto released = held_[index(channel, note)].order;
        held_[index(channel, note)] = {};
        if (released != 0 && released == latest_) selectLatest();
    }

    void allNotesOff(int channel) noexcept
    {
        std::fill_n(held_.begin() + static_cast<std::ptrdiff_t>(index(channel, 0)), 128, Note {});
        selectLatest();
    }

    float next() noexcept
    {
        if (remaining_ > 0)
        {
            current_ += step_;
            if (--remaining_ == 0) current_ = target_;
        }
        if (current_ == 0) return 0;

        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 17;
        rng_ ^= rng_ << 5;
        const float white = static_cast<float>(rng_ >> 8) * (2.0f / 16777215.0f) - 1.0f;
        low_ += lowpass_ * (white - low_);
        high_ += highpass_ * (low_ - high_);
        return current_ * std::clamp(low_ - high_, -1.0f, 1.0f);
    }

private:
    struct Note { std::uint64_t order = 0; float velocity = 0; };

    static size_t index(int channel, int note) noexcept { return static_cast<size_t>((channel - 1) * 128 + note); }
    static float coefficient(double frequency, double rate) noexcept
    {
        return static_cast<float>(1.0 - std::exp(-6.283185307179586 * frequency / std::max(rate, 1.0)));
    }

    void selectLatest() noexcept
    {
        Note newest;
        for (const auto& held : held_)
            if (held.order > newest.order) newest = held;
        latest_ = newest.order;
        setTarget(newest.velocity);
    }

    void setTarget(float velocity) noexcept
    {
        if (target_ == velocity) return;
        target_ = velocity;
        remaining_ = velocity == 0 ? release_ : attack_;
        step_ = (target_ - current_) / static_cast<float>(remaining_);
    }

    std::array<Note, 16 * 128> held_ {};
    std::uint64_t serial_ = 0, latest_ = 0;
    std::uint32_t rng_ = 0x84bb4091u;
    float current_ = 0, target_ = 0, step_ = 0, low_ = 0, high_ = 0;
    float highpass_ = 0, lowpass_ = 0;
    int remaining_ = 0, attack_ = 1, release_ = 1;
};
}
