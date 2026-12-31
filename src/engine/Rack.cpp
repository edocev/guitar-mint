#include "engine/Rack.h"

#include "dsp/effects/Dirt.h"
#include "dsp/effects/Dynamics.h"
#include "dsp/effects/Movement.h"
#include "dsp/effects/Space.h"

#include <algorithm>
#include <cmath>

namespace rig::engine
{
static_assert(static_cast<int>(AmpChoice::modern) == static_cast<int>(dsp::AmpVoice::modern) &&
              static_cast<int>(CabinetChoice::bass4x10) == static_cast<int>(dsp::CabinetVoice::bass4x10));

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
        bassAmp_.prepare(sampleRate);
        cabinet_.prepare(sampleRate);
        design_ = dsp::Design(sampleRate);
        rate_ = sampleRate;
        choose(choice_, cabinetChoice_);
    }
    void reset() noexcept RIG_NONBLOCKING override
    {
        amp_.reset();
        bassAmp_.reset();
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
        if (amp != AmpChoice::capture && amp != AmpChoice::bass)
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
        if (choice_ == AmpChoice::bass)
        {
            bassAmp_.set(controls);
            return;
        }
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
            if (dsp::Capture* capture = capture_.current(); capture != nullptr && capture->rate() == rate_)
            {
                capture->process(left);
            }
            for (float& sample : left)
            {
                sample = treble_.process(mid_.process(bass_.process(sample))) * level_.next();
            }
        }
        else if (choice_ == AmpChoice::bass)
        {
            bassAmp_.process(left, right);
        }
        else
        {
            amp_.process(left, right);
        }
        dsp::Impulse* impulse = cabinetChoice_ == CabinetChoice::recording ? impulse_.current() : nullptr;
        impulse = impulse != nullptr && impulse->rate() == rate_ ? impulse : nullptr;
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
        return choice_ == AmpChoice::capture ? 0.0f : choice_ == AmpChoice::bass ? bassAmp_.latency() : amp_.latency();
    }

private:
    Handover<dsp::Capture>& capture_;
    Handover<dsp::Impulse>& impulse_;
    dsp::Amp amp_;
    dsp::BassAmp bassAmp_;
    dsp::Cabinet cabinet_;
    dsp::Design design_{48000.0};
    double rate_ = 48000.0;
    AmpChoice choice_ = AmpChoice::british;
    CabinetChoice cabinetChoice_ = CabinetChoice::closed4x12;
    dsp::Glide input_, level_;
    dsp::Biquad bass_, mid_, treble_;
};

Rack::Rack()
{
    slots_[0].fill(std::make_unique<dsp::Gate>(), {2.5f, 120.0f});
    slots_[1].fill(std::make_unique<dsp::AutoWah>(), {6.0f, 5.5f, 8.5f});
    slots_[2].fill(std::make_unique<dsp::Overdrive>(), {4.0f, 6.0f, 7.0f});
    slots_[3].fill(std::make_unique<dsp::Fuzz>(), {6.5f, 4.5f, 5.5f});
    slots_[4].fill(std::make_unique<dsp::Chorus>(), {0.7f, 4.5f, 4.0f});
    slots_[5].fill(std::make_unique<dsp::Phaser>(), {0.4f, 6.0f});
    slots_[6].fill(std::make_unique<dsp::Echo>(), {380.0f, 3.5f, 3.0f});
    slots_[7].fill(std::make_unique<dsp::Reverb>(), {4.5f, 5.0f, 2.5f});
    auto amp = std::make_unique<AmpWithCabinet>(capture_, impulse_);
    amp_ = amp.get();
    slots_[ampSlot].fill(std::move(amp), {5.0f, 5.0f, 6.0f, 5.5f, 6.0f, 5.0f, 3.0f, 4.0f, 0.0f, 0.0f});
    using enum PedalId;
    setOrder(std::array{gate, wah, drive}, std::array{chorus, echo, reverb});
}

void Rack::setPedal(PedalId pedal, bool on) noexcept
{
    slots_[static_cast<std::size_t>(pedal)].setOn(on);
}

void Rack::setPedal(PedalId pedal, std::size_t control, float value) noexcept
{
    slots_[static_cast<std::size_t>(pedal)].set(control, value);
}

void Rack::setAmp(bool on, AmpChoice amp, CabinetChoice cabinet) noexcept
{
    slots_[ampSlot].setOn(on);
    wantedAmp_.store(static_cast<std::uint32_t>(amp) | static_cast<std::uint32_t>(cabinet) << 8U,
                     std::memory_order_relaxed);
}

void Rack::setAmp(std::size_t control, float value) noexcept
{
    slots_[ampSlot].set(control, value);
}

void Rack::setOrder(std::span<const PedalId> before, std::span<const PedalId> after) noexcept
{
    std::uint64_t order = 0;
    unsigned shift = 0;
    unsigned used = 0;
    const auto put = [&](std::uint64_t slot)
    {
        if ((used >> slot & 1U) == 0)
        {
            used |= 1U << slot;
            order |= slot << shift;
            shift += 4;
        }
    };
    std::ranges::for_each(before, [&](PedalId id) { put(static_cast<std::uint64_t>(id)); });
    put(ampSlot);
    std::ranges::for_each(after, [&](PedalId id) { put(static_cast<std::uint64_t>(id)); });
    wantedOrder_.store(order | nothing << shift, std::memory_order_relaxed);
}

void Rack::collect()
{
    capture_.collect();
    impulse_.collect();
}

void Rack::prepare(double sampleRate)
{
    rate_ = sampleRate;
    for (Slot& slot : slots_)
    {
        slot.prepare(sampleRate);
    }
    beforeAmp_.prepare(sampleRate, 0.006, 1.0f);
    afterAmp_.prepare(sampleRate, 0.006, 1.0f);
    settle_ = 0;
    rearrange();
}

void Rack::rearrange() noexcept RIG_NONBLOCKING
{
    order_ = wantedOrder_.load(std::memory_order_relaxed);
    ampChoice_ = wantedAmp_.load(std::memory_order_relaxed);
    capture_.take();
    impulse_.take();
    amp_->choose(static_cast<AmpChoice>(ampChoice_ & 0xffU), static_cast<CabinetChoice>(ampChoice_ >> 8U));
    unsigned used = 0;
    for (std::uint64_t rest = order_; (rest & 0xfU) != nothing; rest >>= 4U)
    {
        used |= 1U << (rest & 0xfU);
    }
    for (std::size_t i = 0; i < slots_.size(); ++i)
    {
        if ((used >> i & 1U) == 0)
        {
            slots_[i].leave(); // so that it does not come back with old repeats
        }
    }
}

void Rack::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    const bool change = order_ != wantedOrder_.load(std::memory_order_relaxed) ||
                        ampChoice_ != wantedAmp_.load(std::memory_order_relaxed) || capture_.waiting() ||
                        impulse_.waiting();
    const bool closed = beforeAmp_.value() == 0.0f && afterAmp_.value() == 0.0f;
    if (change && closed)
    {
        rearrange();
        beforeAmp_.setTarget(1.0f);
        settle_ = static_cast<int>(0.015 * rate_);
    }
    else
    {
        beforeAmp_.setTarget(change ? 0.0f : 1.0f);
        settle_ -= settle_ > 0 ? static_cast<int>(left.size()) : 0;
        afterAmp_.setTarget(change || settle_ > 0 ? 0.0f : 1.0f);
    }
    struct Fade
    {
        bool active = false;
        std::array<float, dsp::tick> gain{};
    };
    const auto fade = [&](dsp::Ramp& ramp) noexcept
    {
        Fade f{.active = ramp.moving() || ramp.value() != 1.0f};
        for (std::size_t i = 0; f.active && i < left.size(); ++i)
        {
            const float x = ramp.next();
            f.gain[i] = x * x * (3.0f - 2.0f * x); // round corners, as an echo would repeat sharp ones
        }
        return f;
    };
    const Fade before = fade(beforeAmp_);
    const Fade after = fade(afterAmp_);
    // Between all pedals and not only at the end, or an echo would remember the jump and repeat it.
    const auto duck = [&](const Fade& f) noexcept
    {
        for (std::size_t i = 0; f.active && i < left.size(); ++i)
        {
            left[i] *= f.gain[i];
            right[i] *= f.gain[i];
        }
    };
    bool pastAmp = false;
    float latency = 0.0f;
    duck(before);
    for (std::uint64_t rest = order_; (rest & 0xfU) != nothing; rest >>= 4U)
    {
        Slot& slot = slots_[rest & 0xfU];
        slot.process(left, right);
        latency += slot.latency();
        pastAmp = pastAmp || (rest & 0xfU) == ampSlot;
        duck(pastAmp ? after : before);
    }
    latency_.store(latency, std::memory_order_relaxed);
}
} // namespace rig::engine
