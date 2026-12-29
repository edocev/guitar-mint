#include "engine/MicEngine.h"

#include "dsp/effects/Space.h"
#include "dsp/voice/Voice.h"

namespace rig::engine
{
namespace
{
/// The room reverb with one control, folded to mono for calls.
class Send final : public dsp::Effect
{
public:
    void prepare(double sampleRate) override { room_.prepare(sampleRate); }
    void reset() noexcept RIG_NONBLOCKING override { room_.reset(); }
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override
    {
        room_.set(std::array{3.0f, 5.0f, controls[0] * 0.5f});
    }
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override
    {
        room_.process(left, right);
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            left[i] = right[i] = 0.5f * (left[i] + right[i]);
        }
    }

private:
    dsp::Reverb room_;
};
} // namespace

MicEngine::MicEngine()
{
    slots_[0].fill(std::make_unique<dsp::MicGain>(), {24.0f});
    slots_[1].fill(std::make_unique<dsp::NoiseFilter>(), {50.0f, 35.0f});
    slots_[2].fill(std::make_unique<dsp::LowCut>(), {90.0f});
    slots_[3].fill(std::make_unique<dsp::VoiceGate>(), {-42.0f});
    slots_[4].fill(std::make_unique<dsp::Compressor>(), {-18.0f, 3.0f, 4.0f});
    slots_[5].fill(std::make_unique<dsp::Equaliser>(), {1.0f, -2.0f, 3.0f});
    slots_[6].fill(std::make_unique<dsp::DeEsser>(), {3.0f});
    slots_[7].fill(std::make_unique<Send>(), {1.0f});
}

void MicEngine::prepare(double sampleRate, std::size_t /*maxBlock*/)
{
    for (Slot& slot : slots_)
    {
        slot.prepare(sampleRate);
    }
    output_.prepare(sampleRate);
    input_.take();
}

void MicEngine::process(std::span<const float> input, std::span<float> left, std::span<float> right) noexcept
    RIG_NONBLOCKING
{
    const std::size_t frames = std::min({input.size(), left.size(), right.size()});
    float loudest = 0.0f;
    for (std::size_t from = 0; from < frames; from += dsp::tick)
    {
        const std::size_t count = std::min(dsp::tick, frames - from);
        const std::span<float> l = left.subspan(from, count);
        const std::span<float> r = right.subspan(from, count);
        for (std::size_t i = 0; i < count; ++i)
        {
            const float x = input[from + i];
            l[i] = r[i] = std::isfinite(x) ? std::clamp(x, -4.0f, 4.0f) : 0.0f;
        }
        slots_[0].process(l, r); // the meter shows the level after the input gain, which is what one adjusts
        for (const float x : l)
        {
            loudest = std::max(loudest, std::fabs(x));
        }
        for (std::size_t s = 1; s < slots_.size(); ++s)
        {
            slots_[s].process(l, r);
        }
    }
    input_.raise(loudest);
    output_.process(left.first(frames), right.first(frames));
}
} // namespace rig::engine
