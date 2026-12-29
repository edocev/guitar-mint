#include "dsp/amp/Amp.h"
#include "Signals.h"
#include "dsp/amp/Cabinet.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace rig;
using namespace rig::test;

namespace
{
template <typename Speaker> float response(Speaker& speaker, double rate, double hz)
{
    speaker.reset();
    std::vector<float> out = sine(rate, hz, 1.0f, 0.3);
    for (float& s : out)
    {
        s = speaker.process(s);
    }
    return decibels(tone(std::span(out).last(out.size() / 2), rate, hz));
}

float dirt(dsp::AmpVoice voice, float gain)
{
    dsp::Amp amp;
    amp.setVoice(voice);
    amp.prepare(48000.0);
    const Stereo out = play(amp, sine(48000.0, 200.0, 0.12f, 0.5), {gain, 5, 5, 5, 6});
    const std::span<const float> settled = std::span(out.left).last(12000);
    double harmonics = 0.0;
    for (int n = 2; n < 20; ++n)
    {
        const double h = static_cast<double>(tone(settled, 48000.0, 200.0 * n));
        harmonics += h * h;
    }
    return static_cast<float>(std::sqrt(harmonics)) / tone(settled, 48000.0, 200.0);
}

/// How much of a 12 dB softer pick is evened out. Unlike harmonics, this does not depend on the tone controls.
float squeeze(dsp::AmpVoice voice, float gain)
{
    const auto level = [&](float input)
    {
        dsp::Amp amp;
        amp.setVoice(voice);
        amp.prepare(48000.0);
        return decibels(rms(play(amp, sine(48000.0, 400.0, input, 0.5), {gain, 5, 5, 5, 6}).left));
    };
    return 12.04f - (level(0.12f) - level(0.03f));
}
} // namespace

TEST_CASE("More gain means more dirt, and each amp has its own amount")
{
    using enum dsp::AmpVoice;
    for (const dsp::AmpVoice voice : {british, american, modern})
    {
        CHECK(dirt(voice, 1) < dirt(voice, 5));
        CHECK(dirt(voice, 5) < dirt(voice, 9));
    }
    CHECK(dirt(american, 2) < 0.12f); // clean means clean
    CHECK(dirt(american, 5) < dirt(british, 5));
    CHECK(dirt(modern, 8) > 0.25f);
    CHECK(squeeze(american, 5) < squeeze(british, 5));
    CHECK(squeeze(british, 5) < squeeze(modern, 5));
}

TEST_CASE("Amp gain changes the dirt much more than the loudness")
{
    const std::vector<float> input = guitar(48000.0, 2.0);
    for (const dsp::AmpVoice voice : {dsp::AmpVoice::british, dsp::AmpVoice::american, dsp::AmpVoice::modern})
    {
        const auto level = [&](float gain)
        {
            dsp::Amp amp;
            amp.setVoice(voice);
            amp.prepare(48000.0);
            return decibels(rms(play(amp, input, {gain, 5, 5, 5, 6}).left));
        };
        INFO(level(1) << " " << level(5) << " " << level(10));
        CHECK(std::fabs(level(10) - level(1)) < 9.0f);
    }
}

TEST_CASE("Tone knobs move the right part of the sound")
{
    const auto level = [](std::vector<float> controls, double hz)
    {
        dsp::Amp amp;
        amp.setVoice(dsp::AmpVoice::american);
        amp.prepare(48000.0);
        return decibels(
            rms(std::span<const float>(play(amp, sine(48000.0, hz, 0.02f, 0.4), controls).left).last(9600)));
    };
    CHECK(level({1, 8, 5, 5, 6}, 70) - level({1, 2, 5, 5, 6}, 70) > 5.0f);
    CHECK(level({1, 5, 8, 5, 6}, 450) - level({1, 5, 2, 5, 6}, 450) > 4.0f);
    CHECK(level({1, 5, 5, 8, 6}, 6000) - level({1, 5, 5, 2, 6}, 6000) > 5.0f);
}

TEST_CASE("Cabinets sound like speakers: no deep rumble, no fizz, at any sample rate")
{
    const double rate = GENERATE(44100.0, 48000.0, 96000.0, 192000.0);
    for (const auto voice : {dsp::CabinetVoice::closed4x12, dsp::CabinetVoice::open1x12})
    {
        dsp::Cabinet cabinet;
        cabinet.prepare(rate);
        cabinet.setVoice(voice);
        const float middle = response(cabinet, rate, 1000);
        CHECK(std::fabs(middle) < 4.0f);
        CHECK(response(cabinet, rate, 30) < middle - 10.0f);
        CHECK(response(cabinet, rate, 2700) > middle + 2.0f);
        CHECK(response(cabinet, rate, 10000) < middle - 18.0f);
    }
}

TEST_CASE("A recorded cabinet plays back its own response at any sample rate")
{
    // A recording at 48 kHz of a simple known filter: a decaying 500 Hz tone.
    std::vector<float> recording(4000);
    for (std::size_t i = 0; i < recording.size(); ++i)
    {
        const double t = static_cast<double>(i) / 48000.0;
        recording[i] = static_cast<float>(std::exp(-t * 600.0) * std::sin(2.0 * std::numbers::pi * 500.0 * t));
    }
    std::vector<float> levels;
    for (const double rate : {44100.0, 48000.0, 96000.0, 192000.0})
    {
        dsp::Impulse impulse(recording, 48000.0, rate);
        CHECK(static_cast<double>(impulse.size()) <= rate * dsp::Impulse::longestSeconds + 8);
        const float at500 = response(impulse, rate, 500);
        CHECK(at500 > response(impulse, rate, 3000) + 15.0f);
        levels.push_back(at500);
    }
    CHECK(std::ranges::max(levels) - std::ranges::min(levels) < 0.5f);
}

TEST_CASE("A recorded cabinet is as loud as the built-in ones")
{
    const std::vector<float> input = guitar(48000.0, 2.0);
    for (const auto voice : {dsp::CabinetVoice::closed4x12, dsp::CabinetVoice::open1x12})
    {
        dsp::Cabinet cabinet;
        cabinet.prepare(48000.0);
        cabinet.setVoice(voice);
        std::vector<float> recording(4000, 0.0f);
        recording[0] = 7.0f; // the level of a recording should not matter
        std::vector<float> direct = input;
        std::ranges::transform(recording, recording.begin(), [&](float x) { return cabinet.process(x); });
        cabinet.reset();
        std::ranges::transform(direct, direct.begin(), [&](float x) { return cabinet.process(x); });
        dsp::Impulse impulse(recording, 48000.0, 48000.0);
        std::vector<float> recorded = input;
        std::ranges::transform(recorded, recorded.begin(), [&](float x) { return impulse.process(x); });
        const float difference = decibels(rms(recorded)) - decibels(rms(direct));
        INFO("difference " << difference << " dB");
        CHECK(std::fabs(difference) < 1.5f);
    }
}

TEST_CASE("Empty, silent or broken recordings give silence, not a crash")
{
    dsp::Impulse empty({}, 48000.0, 48000.0);
    CHECK(empty.process(1.0f) == 0.0f);
    const std::vector<float> broken{std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()};
    dsp::Impulse odd(broken, 48000.0, 44100.0);
    CHECK(odd.process(1.0f) == 0.0f);
    dsp::Impulse one(std::vector<float>{1.0f}, 8000.0, 192000.0);
    CHECK(std::isfinite(one.process(1.0f)));
}
