#include "engine/Music.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace rig::engine
{
void Music::prepare(double sampleRate)
{
    rate_ = sampleRate;
    ring_.assign(frames, {});
    write_.store(0);
    read_.store(0);
    wanted_ = static_cast<std::size_t>(sampleRate * 0.04);
    fade_ = static_cast<std::size_t>(sampleRate * 0.005);
    level_.prepare(sampleRate, 0.03, volume_.load());
    gate_.prepare(sampleRate, 0.005, 0.0f);
    fraction_ = 0.0;
    average_ = static_cast<double>(wanted_);
    dropped_.store(false);
    flowing_ = closing_ = false;
    for (std::size_t p = 0; p <= phases; ++p)
    {
        double sum = 0.0;
        std::array<double, taps> weights{};
        for (std::size_t k = 0; k < taps; ++k)
        {
            const double x = static_cast<double>(k) - (taps / 2.0 - 1.0) - static_cast<double>(p) / phases;
            const double sinc = std::fabs(x) < 1e-9 ? 1.0 : std::sin(std::numbers::pi * x) / (std::numbers::pi * x);
            const double window = std::cos(std::numbers::pi * x / (taps + 1.0));
            weights[k] = sinc * window * window;
            sum += weights[k];
        }
        for (std::size_t k = 0; k < taps; ++k)
        {
            between_[p][k] = static_cast<float>(weights[k] / sum);
        }
    }
}

void Music::setVolume(float percent) noexcept
{
    const float v = std::isfinite(percent) ? std::clamp(percent, 0.0f, 100.0f) / 100.0f : 0.0f;
    volume_.store(v * v, std::memory_order_relaxed);
}

void Music::push(std::span<const float> stereo) noexcept
{
    const std::size_t write = write_.load(std::memory_order_relaxed);
    const std::size_t used = write - read_.load(std::memory_order_acquire);
    const std::size_t room = used + taps < ring_.size() ? ring_.size() - taps - used : 0;
    const std::size_t count = std::min(stereo.size() / 2, room);
    const auto clean = [](float x) { return std::isfinite(x) ? std::clamp(x, -4.0f, 4.0f) : 0.0f; };
    for (std::size_t i = 0; i < count; ++i)
    {
        ring_[(write + i) % frames] = {clean(stereo[2 * i]), clean(stereo[2 * i + 1])};
    }
    if (count < stereo.size() / 2)
    {
        dropped_.store(true, std::memory_order_relaxed);
    }
    write_.store(write + count, std::memory_order_release);
}

void Music::pull(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    const std::size_t write = write_.load(std::memory_order_acquire);
    std::size_t read = read_.load(std::memory_order_relaxed);
    std::size_t waiting = write - read;
    level_.setTarget(volume_.load(std::memory_order_relaxed));
    if (closing_ && !gate_.moving())
    {
        flowing_ = closing_ = false;
    }
    if (!flowing_ && waiting >= wanted_ && dropped_.exchange(false, std::memory_order_relaxed))
    {
        read = write; // what waits is old and has a gap after it: begin with what comes next
        waiting = 0;
        read_.store(read, std::memory_order_release);
    }
    if (!flowing_ && waiting >= wanted_ && wanted_ > 0)
    {
        read = write - wanted_; // the newest sound, whatever piled up
        waiting = wanted_;
        fraction_ = 0.0;
        average_ = static_cast<double>(wanted_);
        flowing_ = true;
        gate_.setTarget(1.0f);
    }
    if (!flowing_)
    {
        std::ranges::fill(left, 0.0f);
        std::ranges::fill(right, 0.0f);
        return;
    }
    if (!closing_ && (waiting < left.size() + fade_ + taps || waiting > 4 * wanted_))
    {
        closing_ = true; // it stopped, or far too much piled up: fade out while there still is something
        gate_.setTarget(0.0f);
    }
    const auto target = static_cast<double>(wanted_);
    average_ += (static_cast<double>(waiting) - average_) * static_cast<double>(left.size()) / rate_;
    const double step = 1.0 + 0.002 * std::clamp((average_ - target) / target, -1.0, 1.0); // at most 3.5 cents
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        float l = 0.0f;
        float r = 0.0f;
        if (write - read > taps / 2)
        {
            const double place = fraction_ * phases;
            const auto phase = static_cast<std::size_t>(place);
            const auto part = static_cast<float>(place - static_cast<double>(phase));
            for (std::size_t k = 0; k < taps; ++k)
            {
                const float weight = between_[phase][k] + part * (between_[phase + 1][k] - between_[phase][k]);
                const std::array<float, 2>& sample = ring_[(read + k - (taps / 2 - 1)) % frames];
                l += weight * sample[0];
                r += weight * sample[1];
            }
            fraction_ += step;
            const auto whole = static_cast<std::size_t>(fraction_);
            read += whole;
            fraction_ -= static_cast<double>(whole);
        }
        const float gain = level_.next() * gate_.next();
        left[i] = l * gain;
        right[i] = r * gain;
    }
    read_.store(read, std::memory_order_release);
}
} // namespace rig::engine
