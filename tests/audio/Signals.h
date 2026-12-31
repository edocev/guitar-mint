#pragma once

#include "dsp/effects/Effect.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <span>
#include <vector>

/// Test signals and measurements shared by the audio tests and the render tool.
namespace rig::test
{
struct Stereo
{
    std::vector<float> left, right;
    friend bool operator==(const Stereo&, const Stereo&) = default;
};

inline std::vector<float> sine(double rate, double hz, float level, double seconds)
{
    std::vector<float> out(static_cast<std::size_t>(rate * seconds));
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] = level * static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
    }
    return out;
}

/// Plucked strings (Karplus-Strong), about as loud as a guitar with sensible gain on an audio interface.
inline std::vector<float> plucked(double rate, double seconds, const std::vector<double>& notes)
{
    std::vector<float> out(static_cast<std::size_t>(rate * seconds), 0.0f);
    std::mt19937 random(3);
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
    const auto spacing = static_cast<std::size_t>(rate * 0.4);
    for (std::size_t n = 0; n * spacing < out.size(); ++n)
    {
        const auto period = static_cast<std::size_t>(rate / notes[n % notes.size()]);
        std::vector<float> string(period);
        float smooth = 0.0f;
        for (float& s : string)
        {
            smooth += (noise(random) - smooth) * static_cast<float>(std::min(1.0, 14000.0 / rate));
            s = smooth;
        }
        const std::size_t length = std::min(out.size() - n * spacing, static_cast<std::size_t>(rate * 1.2));
        for (std::size_t i = 0; i < length; ++i)
        {
            const std::size_t at = i % period;
            const float now = string[at];
            string[at] = 0.996f * 0.5f * (now + string[(at + 1) % period]);
            out[n * spacing + i] += 0.35f * now;
        }
    }
    return out;
}

inline std::vector<float> guitar(double rate, double seconds)
{
    return plucked(rate, seconds, {82.41, 110.0, 164.81, 196.0, 246.94, 329.63, 146.83, 123.47});
}

inline std::vector<float> bass(double rate, double seconds) // a five string, from the low B
{
    return plucked(rate, seconds, {30.87, 41.2, 61.74, 55.0, 73.42, 98.0});
}

inline float peak(std::span<const float> samples)
{
    float loudest = 0.0f;
    for (const float s : samples)
    {
        loudest = std::max(loudest, std::fabs(s));
    }
    return loudest;
}

inline float rms(std::span<const float> samples)
{
    double sum = 0.0;
    for (const float s : samples)
    {
        sum += static_cast<double>(s) * static_cast<double>(s);
    }
    return static_cast<float>(std::sqrt(sum / static_cast<double>(std::max<std::size_t>(1, samples.size()))));
}

inline float decibels(float gain)
{
    return 20.0f * std::log10(std::max(gain, 1e-9f));
}

inline bool finite(std::span<const float> samples)
{
    return std::ranges::all_of(samples, [](float s) { return std::isfinite(s); });
}

/// How much of one frequency is in the signal, as the peak of that sine.
inline float tone(std::span<const float> samples, double rate, double hz)
{
    double re = 0.0;
    double im = 0.0;
    double weight = 0.0;
    for (std::size_t i = 0; i < samples.size(); ++i)
    {
        const double t = static_cast<double>(i);
        const double window = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * t / static_cast<double>(samples.size()));
        const double angle = 2.0 * std::numbers::pi * hz * t / rate;
        re += window * static_cast<double>(samples[i]) * std::cos(angle);
        im += window * static_cast<double>(samples[i]) * std::sin(angle);
        weight += window;
    }
    return static_cast<float>(2.0 * std::hypot(re, im) / weight);
}

/// The biggest bend in the waveform: a click stands far above what the sound itself has.
inline float sharpest(std::span<const float> samples)
{
    float most = 0.0f;
    for (std::size_t i = 2; i < samples.size(); ++i)
    {
        most = std::max(most, std::fabs(samples[i] - 2.0f * samples[i - 1] + samples[i - 2]));
    }
    return most;
}

/// Runs one effect tick by tick.
inline Stereo play(dsp::Effect& effect, const std::vector<float>& input, const std::vector<float>& controls)
{
    Stereo out{input, input};
    out.left.resize(input.size() / dsp::tick * dsp::tick);
    out.right.resize(out.left.size());
    for (std::size_t i = 0; i < out.left.size(); i += dsp::tick)
    {
        effect.set(controls);
        effect.process(std::span(out.left).subspan(i, dsp::tick), std::span(out.right).subspan(i, dsp::tick));
    }
    return out;
}
} // namespace rig::test
