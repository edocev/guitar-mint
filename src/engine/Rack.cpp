#include "engine/Rack.h"

#include "dsp/effects/Dirt.h"
#include "dsp/effects/Dynamics.h"
#include "dsp/effects/Movement.h"
#include "dsp/effects/Space.h"

#include <algorithm>
#include <cmath>

namespace rig::engine
{
class Rack::AmpWithCabinet final : public dsp::Effect
{
public:
    AmpWithCabinet(Handover<dsp::Capture>& capture, Handover<dsp::Impulse>& impulse)
        : capture_(capture), impulse_(impulse)
    {
    }
    void prepare(double sampleRate) override
    {
        amp_.prepare(sampleRate);
        cabinet_.prepare(sampleRate);
        const dsp::Design design(sampleRate);
        design_ = design;
        choose(choice_, cabinetChoice_);
    }
    void reset() noexcept RIG_NONBLOCKING override
    {
        amp_.reset();
        cabinet_.reset();
        if (dsp::Impulse* impulse = impulse_.current())
        {
            impulse->reset();
        }
        for (dsp::Biquad* filter : {&bass_, &mid_, &treble_})
        {
            filter->reset();
        }
        input_.reset();
        level_.reset();
    }
    /// Only while nothing is heard.
    void choose(AmpChoice amp, CabinetChoice cabinet) noexcept RIG_NONBLOCKING
    {
        choice_ = amp;
        cabinetChoice_ = cabinet;
        if (amp != AmpChoice::capture)
        {
            amp_.setVoice(static_cast<dsp::AmpVoice>(amp));
        }
        if (cabinet != CabinetChoice::recording)
        {
            cabinet_.setVoice(static_cast<dsp::CabinetVoice>(cabinet));
        }
        reset();
    }
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override
    {
        if (choice_ != AmpChoice::capture)
        {
            amp_.set(controls);
            return;
        }
        // A capture has its amp's settings baked in, so gain is how hard it is played and the tone comes after it.
        input_.set(std::pow(10.0f, (controls[0] - 5.0f) * 0.15f));
        bass_.set(design_.lowShelf(120.0f, (controls[1] - 5.0f) * 2.4f));
        mid_.set(design_.peak(650.0f, 0.7f, (controls[2] - 5.0f) * 2.0f));
        treble_.set(design_.highShelf(2600.0f, (controls[3] - 5.0f) * 2.2f));
        level_.set(std::pow(controls[4] / 6.0f, 2.0f));
    }
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override
    {
        if (choice_ == AmpChoice::capture)
        {
            for (std::size_t i = 0; i < left.size(); ++i)
            {
                left[i] = 0.5f * (left[i] + right[i]) * input_.next();
            }
            if (dsp::Capture* capture = capture_.current())
            {
                capture->process(left);
            }
            for (float& sample : left)
            {
                sample = treble_.process(mid_.process(bass_.process(sample))) * level_.next();
            }
        }
        else
        {
            amp_.process(left, right);
        }
        dsp::Impulse* impulse = cabinetChoice_ == CabinetChoice::recording ? impulse_.current() : nullptr;
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            if (impulse != nullptr)
            {
                left[i] = impulse->process(left[i]);
            }
            else if (cabinetChoice_ != CabinetChoice::recording)
            {
                left[i] = cabinet_.process(left[i]);
            }
            right[i] = left[i];
        }
    }
    [[nodiscard]] float latency() const noexcept override
    {
        return choice_ == AmpChoice::capture ? 0.0f : amp_.latency();
    }

private:
    Handover<dsp::Capture>& capture_;
    Handover<dsp::Impulse>& impulse_;
    dsp::Amp amp_;
    dsp::Cabinet cabinet_;
    dsp::Design design_{48000.0};
    AmpChoice choice_ = AmpChoice::british;
    CabinetChoice cabinetChoice_ = CabinetChoice::closed4x12;
    dsp::Glide input_, level_;
    dsp::Biquad bass_, mid_, treble_;
};

Rack::Rack()
{
    const auto fill = [this](std::size_t index, std::unique_ptr<dsp::Effect> effect, std::initializer_list<float> start)
    {
        Slot& slot = slots_[index];
        slot.effect = std::move(effect);
        for (const float value : start)
        {
            slot.target[slot.controls++].store(value);
        }
    };
    fill(0, std::make_unique<dsp::Gate>(), {2.5f, 120.0f});
    fill(1, std::make_unique<dsp::AutoWah>(), {6.0f, 5.5f, 8.5f});
    fill(2, std::make_unique<dsp::Overdrive>(), {4.0f, 6.0f, 7.0f});
    fill(3, std::make_unique<dsp::Fuzz>(), {6.5f, 4.5f, 5.5f});
    fill(4, std::make_unique<dsp::Chorus>(), {0.7f, 4.5f, 4.0f});
    fill(5, std::make_unique<dsp::Phaser>(), {0.4f, 6.0f});
    fill(6, std::make_unique<dsp::Echo>(), {380.0f, 3.5f, 3.0f});
    fill(7, std::make_unique<dsp::Reverb>(), {4.5f, 5.0f, 2.5f});
    auto amp = std::make_unique<AmpWithCabinet>(capture_, impulse_);
    amp_ = amp.get();
    fill(ampSlot, std::move(amp), {5.0f, 5.0f, 6.0f, 5.5f, 6.0f});
    using enum PedalId;
    setOrder(std::array{gate, wah, drive}, std::array{chorus, echo, reverb});
}

void Rack::setPedal(PedalId pedal, bool on) noexcept
{
    slots_[static_cast<std::size_t>(pedal)].on.store(on, std::memory_order_relaxed);
}

void Rack::setPedal(PedalId pedal, std::size_t control, float value) noexcept
{
    Slot& slot = slots_[static_cast<std::size_t>(pedal)];
    if (control < slot.controls && std::isfinite(value))
    {
        slot.target[control].store(value, std::memory_order_relaxed);
    }
}

void Rack::setAmp(bool on, AmpChoice amp, CabinetChoice cabinet) noexcept
{
    slots_[ampSlot].on.store(on, std::memory_order_relaxed);
    wantedAmp_.store(static_cast<std::uint32_t>(amp) | static_cast<std::uint32_t>(cabinet) << 8U,
                     std::memory_order_relaxed);
}

void Rack::setAmp(std::size_t control, float value) noexcept
{
    if (control < ampControls && std::isfinite(value))
    {
        slots_[ampSlot].target[control].store(value, std::memory_order_relaxed);
    }
}

void Rack::setOrder(std::span<const PedalId> before, std::span<const PedalId> after) noexcept
{
    std::uint64_t order = 0;
    unsigned shift = 0;
    const auto put = [&](std::uint64_t slot)
    {
        if (shift < 60)
        {
            order |= slot << shift;
            shift += 4;
        }
    };
    std::ranges::for_each(before, [&](PedalId id) { put(static_cast<std::uint64_t>(id)); });
    put(ampSlot);
    std::ranges::for_each(after, [&](PedalId id) { put(static_cast<std::uint64_t>(id)); });
    put(nothing);
    wantedOrder_.store(order, std::memory_order_relaxed);
}

void Rack::collect()
{
    capture_.collect();
    impulse_.collect();
}

void Rack::prepare(double sampleRate)
{
    rate_ = sampleRate;
    smoothing_ = static_cast<float>(1.0 - std::exp(-static_cast<double>(dsp::tick) / (0.015 * sampleRate)));
    for (Slot& slot : slots_)
    {
        slot.effect->prepare(sampleRate);
        slot.mix.prepare(sampleRate, 0.012, 0.0f);
        slot.running = false;
    }
    duck_.prepare(sampleRate, 0.006, 1.0f);
    rearrange();
}

void Rack::rearrange() noexcept RIG_NONBLOCKING
{
    order_ = wantedOrder_.load(std::memory_order_relaxed);
    ampChoice_ = wantedAmp_.load(std::memory_order_relaxed);
    capture_.take();
    impulse_.take();
    amp_->choose(static_cast<AmpChoice>(ampChoice_ & 0xffU), static_cast<CabinetChoice>(ampChoice_ >> 8U));
}

void Rack::run(Slot& slot, std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    const bool on = slot.on.load(std::memory_order_relaxed);
    if (!on && !slot.mix.moving() && slot.mix.value() == 0.0f)
    {
        slot.running = false; // costs nothing while off
        return;
    }
    if (!slot.running)
    {
        slot.running = true;
        slot.effect->reset();
        for (std::size_t c = 0; c < slot.controls; ++c)
        {
            slot.value[c] = slot.target[c].load(std::memory_order_relaxed);
        }
    }
    for (std::size_t c = 0; c < slot.controls; ++c)
    {
        slot.value[c] += (slot.target[c].load(std::memory_order_relaxed) - slot.value[c]) * smoothing_;
    }
    slot.mix.setTarget(on ? 1.0f : 0.0f);
    std::array<float, dsp::tick> dryLeft{};
    std::array<float, dsp::tick> dryRight{};
    std::ranges::copy(left, dryLeft.begin());
    std::ranges::copy(right, dryRight.begin());
    slot.effect->set(std::span<const float>(slot.value).first(slot.controls));
    slot.effect->process(left, right);

    float check = 0.0f;
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        check += left[i] * 0.0f + right[i] * 0.0f; // stays 0 unless something is NaN or Inf
        const float mix = slot.mix.next();
        left[i] = dryLeft[i] + (left[i] - dryLeft[i]) * mix;
        right[i] = dryRight[i] + (right[i] - dryRight[i]) * mix;
    }
    if (check != 0.0f)
    {
        slot.effect->reset(); // never let a broken value live on in a feedback loop
        std::ranges::fill(left, 0.0f);
        std::ranges::fill(right, 0.0f);
    }
}

void Rack::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    const bool change = order_ != wantedOrder_.load(std::memory_order_relaxed) ||
                        ampChoice_ != wantedAmp_.load(std::memory_order_relaxed) || capture_.waiting() ||
                        impulse_.waiting();
    if (change && duck_.value() == 0.0f)
    {
        rearrange();
        duck_.setTarget(1.0f);
    }
    else
    {
        duck_.setTarget(change ? 0.0f : 1.0f);
    }
    float latency = 0.0f;
    for (std::uint64_t rest = order_; (rest & 0xfU) != nothing; rest >>= 4U)
    {
        Slot& slot = slots_[rest & 0xfU];
        run(slot, left, right);
        latency += slot.running ? slot.effect->latency() : 0.0f;
    }
    latency_.store(latency, std::memory_order_relaxed);
    if (duck_.moving() || duck_.value() != 1.0f)
    {
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            const float gain = duck_.next();
            left[i] *= gain;
            right[i] *= gain;
        }
    }
}
} // namespace rig::engine
