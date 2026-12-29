#pragma once

#include "dsp/core/Filter.h"
#include "dsp/effects/Dynamics.h"
#include "dsp/effects/Effect.h"

#include <array>
#include <memory>

struct DenoiseState;

/// The mic channel's processors. They work on the left side and copy it to the right.
namespace rig::dsp
{
/// Controls: gain (dB).
class MicGain final : public Effect
{
public:
    void prepare(double /*sampleRate*/) override { reset(); }
    void reset() noexcept RIG_NONBLOCKING override { gain_.reset(); }
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    Glide gain_;
};

/// RNNoise, with some of the original voice kept while you speak, so words are not clipped. 48 kHz only: at any other
/// rate the sound passes unchanged. Controls: natural (% of the original voice), strict (% sure that it is a voice).
class NoiseFilter final : public Effect
{
public:
    NoiseFilter();
    ~NoiseFilter() override;
    NoiseFilter(const NoiseFilter&) = delete;
    NoiseFilter& operator=(const NoiseFilter&) = delete;
    NoiseFilter(NoiseFilter&&) = delete;
    NoiseFilter& operator=(NoiseFilter&&) = delete;

    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;
    [[nodiscard]] float latency() const noexcept override { return works_ ? static_cast<float>(3 * frame) : 0.0f; }

private:
    static constexpr std::size_t frame = 480; // 10 ms, fixed by RNNoise
    using Frame = std::array<float, frame>;
    void filter() noexcept RIG_NONBLOCKING;

    std::unique_ptr<DenoiseState, void (*)(DenoiseState*)> state_;
    bool works_ = false;
    std::array<Frame, 3> original_{}; // newest first; RNNoise answers two frames late
    Frame out_{};
    std::size_t at_ = 0;
    float natural_ = 0.5f, strict_ = 0.35f, kept_ = 0.0f;
    int speaking_ = 0;
};

/// Controls: frequency (Hz).
class LowCut final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    Design design_{48000.0};
    std::array<Biquad, 2> filters_;
};

/// Controls: level at which it opens (dB).
class VoiceGate final : public Effect
{
public:
    void prepare(double sampleRate) override { gate_.prepare(sampleRate); }
    void reset() noexcept RIG_NONBLOCKING override { gate_.reset(); }
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override { gate_.set(controls[0], 180.0f); }
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    NoiseGate gate_;
};

/// Evens out loud and quiet words. Controls: threshold (dB), ratio, make-up gain (dB).
class Compressor final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    float attack_ = 0.0f, release_ = 0.0f, threshold_ = 0.0f, slope_ = 0.0f, reduction_ = 0.0f;
    Glide makeUp_;
};

/// Controls: low, mid, high (dB).
class Equaliser final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    Design design_{48000.0};
    std::array<Biquad, 3> bands_;
};

/// Turns down only the hiss of "s" and "sh", and only while it is loud. Controls: amount (0 to 10).
class DeEsser final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    Design design_{48000.0};
    Biquad above_, below_, shelf_;
    float attack_ = 0.0f, release_ = 0.0f, hiss_ = 0.0f, voice_ = 0.0f;
};
} // namespace rig::dsp
