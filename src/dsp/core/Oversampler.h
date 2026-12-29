#pragma once

#include "dsp/core/Realtime.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace rig::dsp
{
/// Runs a nonlinear stage at about 192 kHz, so distortion does not fold back into harsh, unrelated tones.
/// Linear-phase filters: flat to 17 kHz, 60 dB down where folding could begin.
class Oversampler
{
public:
    void prepare(double sampleRate) noexcept
    {
        factor_ = sampleRate < 50000.0 ? 4 : sampleRate < 100000.0 ? 2 : 1;
        taps_ = factor_ * 16;
        const double cutoff = (sampleRate / 2.0 - 1000.0) / rate(sampleRate); // as a part of the raised rate
        const double centre = (static_cast<double>(taps_) - 1.0) / 2.0;
        double sum = 0.0;
        for (std::size_t i = 0; i < taps_; ++i)
        {
            const double t = static_cast<double>(i) - centre;
            const double edge = t / (centre + 0.5);
            const double angle = 2.0 * std::numbers::pi * cutoff * t;
            const double h = (t == 0.0 ? 1.0 : std::sin(angle) / angle) *
                             std::cyl_bessel_i(0.0, 5.65 * std::sqrt(1.0 - edge * edge));
            filter_[i] = static_cast<float>(h);
            sum += h;
        }
        for (std::size_t i = 0; i < taps_; ++i)
        {
            filter_[i] /= static_cast<float>(sum);
        }
        reset();
    }
    void reset() noexcept
    {
        up_.fill(0.0f);
        down_.fill(0.0f);
        upAt_ = downAt_ = 0;
    }
    [[nodiscard]] double rate(double sampleRate) const noexcept { return sampleRate * static_cast<double>(factor_); }
    [[nodiscard]] float latency() const noexcept
    {
        return factor_ == 1 ? 0.0f : static_cast<float>(taps_ - 1) / static_cast<float>(factor_);
    }

    template <typename Stage> float process(float x, Stage&& stage) noexcept
    {
        if (factor_ == 1)
        {
            return stage(x);
        }
        constexpr std::size_t history = 16;
        upAt_ = (upAt_ + 1) % history;
        up_[upAt_] = up_[upAt_ + history] = x; // written twice, so the newest 16 are always in one piece
        const std::size_t newest = upAt_ + history;
        for (std::size_t phase = 0; phase < factor_; ++phase)
        {
            float y = 0.0f;
            for (std::size_t i = 0; i < history; ++i)
            {
                y += filter_[i * factor_ + phase] * up_[newest - i];
            }
            downAt_ = (downAt_ + 1) % taps_;
            down_[downAt_] = down_[downAt_ + taps_] = stage(y * static_cast<float>(factor_));
        }
        float out = 0.0f;
        const std::size_t last = downAt_ + taps_;
        for (std::size_t i = 0; i < taps_; ++i)
        {
            out += filter_[i] * down_[last - i];
        }
        return out;
    }

private:
    static constexpr std::size_t most = 64;
    std::size_t factor_ = 1, taps_ = 16, upAt_ = 0, downAt_ = 0;
    std::array<float, most> filter_{};
    std::array<float, 32> up_{};
    std::array<float, most * 2> down_{};
};
} // namespace rig::dsp
