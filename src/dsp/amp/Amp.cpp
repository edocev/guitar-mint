#include "dsp/amp/Amp.h"

namespace rig::dsp
{
namespace
{
struct Voicing
{
    std::size_t stages;
    float tightHz;              // lows cut before the first valve: higher is tighter
    float brightHz, brightDb;   // treble pushed into the valves
    float lowest, range;        // total gain at 0, and how many times more at 10
    std::array<float, 3> share; // how the gain is divided between the stages, as powers
    std::array<float, 3> bias;  // unevenness: more gives a warmer second harmonic
    float smoothHz;             // treble lost between the valves
    float bassHz, bassDb, midHz, midQ, midDb, trebleHz, trebleDb; // tone at noon
    float depthDb;                                                // low thump of the power stage
    float power;                                                  // how hard the power stage works
    float trim;                                                   // equal loudness between voicings
};

constexpr std::array<Voicing, 3> voicings{{
    {2,
     130,
     1400,
     5,
     2.5f,
     260,
     {0.62f, 0.38f, 0},
     {0.18f, 0.28f, 0},
     7500,
     130,
     0,
     720,
     0.7f,
     2.5f,
     2600,
     1,
     1.5f,
     1.3f,
     0.47f},
    {2,
     60,
     2200,
     4,
     1.2f,
     40,
     {0.6f, 0.4f, 0},
     {0.1f, 0.16f, 0},
     9500,
     110,
     1.5f,
     420,
     0.6f,
     -4.5f,
     3000,
     2.5f,
     1.0f,
     0.7f,
     0.75f},
    {3,
     170,
     1100,
     6,
     6,
     1500,
     {0.42f, 0.34f, 0.24f},
     {0.12f, 0.3f, 0.2f},
     6200,
     115,
     2,
     560,
     0.8f,
     -3.5f,
     2900,
     1,
     3.0f,
     1.0f,
     0.47f},
}};
constexpr float typicalPeak = 0.12f;
constexpr float loudness = 0.3f;
} // namespace

float Amp::Stage::process(float x, float gain) noexcept RIG_NONBLOCKING
{
    return low.low((std::tanh(gain * high.high(x) + bias) - tanhBias) / (1.0f - tanhBias * tanhBias));
}

void Amp::prepare(double sampleRate)
{
    rate_ = sampleRate;
    oversampler_.prepare(sampleRate);
    dc_.setHz(sampleRate, 15.0f);
    setVoice(voice_);
}

void Amp::reset() noexcept RIG_NONBLOCKING
{
    oversampler_.reset();
    for (Stage& stage : stages_)
    {
        stage.high.reset();
        stage.low.reset();
    }
    for (Biquad* filter : {&bright_, &bass_, &mid_, &treble_, &depth_})
    {
        filter->reset();
    }
    for (Glide& gain : gains_)
    {
        gain.reset();
    }
    dc_.reset();
    power_.reset();
    level_.reset();
}

void Amp::setVoice(AmpVoice voice) noexcept RIG_NONBLOCKING
{
    voice_ = voice;
    const Voicing& v = voicings[static_cast<std::size_t>(voice)];
    const double fast = oversampler_.rate(rate_);
    const Design design(fast);
    for (std::size_t n = 0; n < stages_.size(); ++n)
    {
        stages_[n].high.setHz(fast, n == 0 ? v.tightHz : 60.0f);
        stages_[n].low.setHz(fast, v.smoothHz);
        stages_[n].bias = v.bias[n];
        stages_[n].tanhBias = std::tanh(v.bias[n]);
    }
    bright_.set(design.highShelf(v.brightHz, v.brightDb));
    depth_.set(design.peak(95.0f, 0.9f, v.depthDb));
    reset();
}

void Amp::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    const Voicing& v = voicings[static_cast<std::size_t>(voice_)];
    const float gain = v.lowest * std::pow(v.range, controls[0] / 10.0f);
    float note = typicalPeak; // follows a typical note through the stages, to keep the loudness steady
    for (std::size_t n = 0; n < v.stages; ++n)
    {
        const float stage = std::pow(gain, v.share[n]);
        gains_[n].set(stage);
        note = std::tanh(stage * note);
    }
    const Design design(oversampler_.rate(rate_));
    bass_.set(design.lowShelf(v.bassHz, v.bassDb + (controls[1] - 5.0f) * 2.4f));
    mid_.set(design.peak(v.midHz, v.midQ, v.midDb + (controls[2] - 5.0f) * 2.0f));
    treble_.set(design.highShelf(v.trebleHz, v.trebleDb + (controls[3] - 5.0f) * 2.2f));
    power_.set(v.power / note);
    level_.set(loudness * v.trim / std::tanh(v.power) * std::pow(controls[4] / 6.0f, 2.0f));
}

void Amp::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    const std::size_t stages = voicings[static_cast<std::size_t>(voice_)].stages;
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const std::array<float, 3> gain{gains_[0].next(), gains_[1].next(), gains_[2].next()};
        const float power = power_.next();
        const float y = oversampler_.process(0.5f * (left[i] + right[i]),
                                             [&](float x) noexcept
                                             {
                                                 x = bright_.process(x);
                                                 for (std::size_t n = 0; n < stages; ++n)
                                                 {
                                                     x = stages_[n].process(x, gain[n]);
                                                 }
                                                 x = treble_.process(mid_.process(bass_.process(x)));
                                                 return std::tanh(power * depth_.process(x));
                                             });
        left[i] = right[i] = dc_.high(y) * level_.next();
    }
}
} // namespace rig::dsp
