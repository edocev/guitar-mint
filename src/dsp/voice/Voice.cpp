#include "dsp/voice/Voice.h"

#include <rnnoise.h>

namespace rig::dsp
{
namespace
{
float seconds(double rate, float time) noexcept
{
    return static_cast<float>(1.0 - std::exp(-1.0 / (rate * static_cast<double>(time))));
}
} // namespace

void MicGain::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    gain_.set(std::pow(10.0f, controls[0] / 20.0f));
}

void MicGain::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        left[i] = right[i] = left[i] * gain_.next();
    }
}

NoiseFilter::NoiseFilter() : state_(rnnoise_create(nullptr), rnnoise_destroy) {}

NoiseFilter::~NoiseFilter() = default;

void NoiseFilter::prepare(double sampleRate)
{
    works_ = sampleRate == 48000.0 && state_ != nullptr;
    reset();
}

void NoiseFilter::reset() noexcept RIG_NONBLOCKING
{
    rnnoise_init(state_.get(), nullptr); // clears its memory in place
    for (Frame& f : original_)
    {
        f.fill(0.0f);
    }
    out_.fill(0.0f);
    at_ = 0;
    kept_ = 0.0f;
    speaking_ = 0;
}

void NoiseFilter::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    natural_ = controls[0] / 100.0f;
    strict_ = controls[1] / 100.0f;
}

void NoiseFilter::filter() noexcept RIG_NONBLOCKING
{
    constexpr int holdFrames = 80;         // 0.8 s after the last word
    constexpr float keptInSilence = 0.05f; // a trace of the room, so it does not sound switched off
    Frame in{};
    std::ranges::transform(original_[0], in.begin(), [](float x) { return x * 32768.0f; });
    const float sureness = rnnoise_process_frame(state_.get(), out_.data(), in.data());
    speaking_ = sureness >= strict_ ? holdFrames : std::max(0, speaking_ - 1);
    const float target = speaking_ > 0 ? std::max(natural_, keptInSilence) : std::min(natural_, keptInSilence);
    const float step = (target - kept_) / static_cast<float>(frame);
    for (std::size_t i = 0; i < frame; ++i)
    {
        kept_ += step;
        out_[i] = out_[i] / 32768.0f * (1.0f - kept_) + original_[2][i] * kept_;
    }
    kept_ = target;
    original_[2] = original_[1];
    original_[1] = original_[0];
}

void NoiseFilter::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    if (works_)
    {
        for (float& sample : left)
        {
            const float in = sample;
            sample = out_[at_];
            original_[0][at_] = in;
            if (++at_ == frame)
            {
                at_ = 0;
                filter();
            }
        }
    }
    std::ranges::copy(left, right.begin());
}

void LowCut::prepare(double sampleRate)
{
    design_ = Design(sampleRate);
    reset();
}

void LowCut::reset() noexcept RIG_NONBLOCKING
{
    filters_[0].reset();
    filters_[1].reset();
}

void LowCut::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    filters_[0].set(design_.highPass(controls[0], 0.54f));
    filters_[1].set(design_.highPass(controls[0], 1.31f));
}

void LowCut::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        left[i] = right[i] = filters_[1].process(filters_[0].process(left[i]));
    }
}

void VoiceGate::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        left[i] = right[i] = left[i] * gate_.next(std::fabs(left[i]));
    }
}

void Compressor::prepare(double sampleRate)
{
    attack_ = seconds(sampleRate, 0.005f);
    release_ = seconds(sampleRate, 0.12f);
    reset();
}

void Compressor::reset() noexcept RIG_NONBLOCKING
{
    reduction_ = 0.0f;
    makeUp_.reset();
}

void Compressor::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    threshold_ = controls[0];
    slope_ = 1.0f - 1.0f / std::max(1.0f, controls[1]);
    makeUp_.set(std::pow(10.0f, controls[2] / 20.0f));
}

void Compressor::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    constexpr float knee = 6.0f;
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float over = 20.0f * std::log10(std::fabs(left[i]) + 1e-6f) - threshold_;
        const float soft = over <= -knee / 2.0f  ? 0.0f
                           : over >= knee / 2.0f ? over
                                                 : (over + knee / 2.0f) * (over + knee / 2.0f) / (2.0f * knee);
        const float wanted = soft * slope_;
        reduction_ += (wanted - reduction_) * (wanted > reduction_ ? attack_ : release_);
        left[i] = right[i] = left[i] * std::pow(10.0f, -reduction_ / 20.0f) * makeUp_.next();
    }
}

void Equaliser::prepare(double sampleRate)
{
    design_ = Design(sampleRate);
    reset();
}

void Equaliser::reset() noexcept RIG_NONBLOCKING
{
    for (Biquad& band : bands_)
    {
        band.reset();
    }
}

void Equaliser::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    bands_[0].set(design_.lowShelf(180.0f, controls[0]));
    bands_[1].set(design_.peak(900.0f, 0.7f, controls[1]));
    bands_[2].set(design_.highShelf(4500.0f, controls[2]));
}

void Equaliser::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        left[i] = right[i] = bands_[2].process(bands_[1].process(bands_[0].process(left[i])));
    }
}

void DeEsser::prepare(double sampleRate)
{
    design_ = Design(sampleRate);
    above_.set(design_.highPass(5500.0f, 0.7f));
    below_.set(design_.lowPass(3500.0f, 0.7f));
    attack_ = seconds(sampleRate, 0.001f);
    release_ = seconds(sampleRate, 0.05f);
    reset();
}

void DeEsser::reset() noexcept RIG_NONBLOCKING
{
    above_.reset();
    below_.reset();
    shelf_.reset();
    hiss_ = voice_ = 0.0f;
}

void DeEsser::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    // Compared with the voice, so it works the same for quiet and loud speakers.
    const float excess = 20.0f * std::log10(std::max(1.0f, hiss_ / (0.25f * voice_ + 0.004f)));
    shelf_.set(design_.highShelf(4800.0f, -std::min(18.0f, excess * controls[0] / 10.0f)));
}

void DeEsser::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    const auto follow = [this](float& envelope, float x)
    {
        const float level = std::fabs(x);
        envelope += (level - envelope) * (level > envelope ? attack_ : release_);
    };
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        follow(hiss_, above_.process(left[i]));
        follow(voice_, below_.process(left[i]));
        left[i] = right[i] = shelf_.process(left[i]);
    }
}
} // namespace rig::dsp
