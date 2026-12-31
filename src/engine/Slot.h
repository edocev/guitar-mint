#pragma once

#include "dsp/core/Ramp.h"
#include "dsp/effects/Effect.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <utility>

namespace rig::engine
{
/// One place for an effect: its switch and knobs as the message thread sets them, smoothed on the audio thread.
class Slot
{
public:
    static constexpr std::size_t mostControls = 10;

    /// Before any thread runs.
    void fill(std::unique_ptr<dsp::Effect> effect, std::initializer_list<float> start)
    {
        effect_ = std::move(effect);
        for (const float value : start)
        {
            target_[controls_++].store(value);
        }
    }

    // Message thread
    void setOn(bool on) noexcept { on_.store(on, std::memory_order_relaxed); }
    void set(std::size_t control, float value) noexcept
    {
        if (control < controls_ && std::isfinite(value))
        {
            target_[control].store(value, std::memory_order_relaxed);
        }
    }

    void prepare(double sampleRate)
    {
        smoothing_ = static_cast<float>(1.0 - std::exp(-static_cast<double>(dsp::tick) / (0.015 * sampleRate)));
        effect_->prepare(sampleRate);
        mix_.prepare(sampleRate, 0.012, 0.0f);
        running_ = false;
    }

    // Audio thread
    /// Forgets everything, for a pedal that is taken off the board.
    void leave() noexcept RIG_NONBLOCKING
    {
        running_ = false;
        mix_.jump(0.0f);
    }
    [[nodiscard]] float latency() const noexcept RIG_NONBLOCKING { return running_ ? effect_->latency() : 0.0f; }

    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
    {
        const bool on = on_.load(std::memory_order_relaxed);
        if (!on && !mix_.moving() && mix_.value() == 0.0f)
        {
            running_ = false; // costs nothing while off
            return;
        }
        const bool fresh = !running_;
        if (fresh)
        {
            running_ = true;
            effect_->reset();
            warmUp_ = static_cast<int>(effect_->latency());
        }
        for (std::size_t c = 0; c < controls_; ++c)
        {
            const float target = target_[c].load(std::memory_order_relaxed);
            value_[c] = fresh ? target : value_[c] + (target - value_[c]) * smoothing_;
        }
        // An effect with delay has nothing to say at first. It is heard once it has.
        mix_.setTarget(on && warmUp_ <= 0 ? 1.0f : 0.0f);
        warmUp_ -= warmUp_ > 0 ? static_cast<int>(left.size()) : 0;
        std::array<float, dsp::tick> dryLeft{};
        std::array<float, dsp::tick> dryRight{};
        std::ranges::copy(left, dryLeft.begin());
        std::ranges::copy(right, dryRight.begin());
        effect_->set(std::span<const float>(value_).first(controls_));
        effect_->process(left, right);

        float check = 0.0f;
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            check += left[i] * 0.0f + right[i] * 0.0f; // stays 0 unless something is NaN or Inf
            const float mix = mix_.next();
            left[i] = dryLeft[i] + (left[i] - dryLeft[i]) * mix;
            right[i] = dryRight[i] + (right[i] - dryRight[i]) * mix;
        }
        if (check != 0.0f)
        {
            effect_->reset(); // never let a broken value live on in a feedback loop
            std::ranges::fill(left, 0.0f);
            std::ranges::fill(right, 0.0f);
        }
    }

private:
    std::unique_ptr<dsp::Effect> effect_;
    std::size_t controls_ = 0;
    std::atomic<bool> on_{false};
    std::array<std::atomic<float>, mostControls> target_{};
    std::array<float, mostControls> value_{};
    float smoothing_ = 1.0f;
    dsp::Ramp mix_;
    bool running_ = false;
    int warmUp_ = 0;
};
} // namespace rig::engine
