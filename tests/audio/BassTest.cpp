#include "Signals.h"
#include "dsp/amp/BassAmp.h"
#include "dsp/amp/Cabinet.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace rig;
using namespace rig::test;

namespace
{
struct Knobs // everything flat, and only the distorted side
{
    float gain = 5, bass = 5, mid = 5, treble = 5, level = 6, blend = 10, voice = 0, comp = 0, growl = 0, bite = 0;
    [[nodiscard]] std::vector<float> list() const
    {
        return {gain, bass, mid, treble, level, blend, voice, comp, growl, bite};
    }
};

std::vector<float> through(const Knobs& knobs, const std::vector<float>& input, double rate = 48000.0)
{
    dsp::BassAmp amp;
    amp.prepare(rate);
    return play(amp, input, knobs.list()).left;
}

/// The strength of one frequency after the amp, in dB against the input.
float gainAt(const Knobs& knobs, double hz, float level = 0.0005f)
{
    const std::vector<float> out = through(knobs, sine(48000.0, hz, level, 0.6));
    return decibels(tone(std::span(out).last(14400), 48000.0, hz) / level);
}

float dirt(const Knobs& knobs, float level = 0.12f)
{
    const std::vector<float> out = through(knobs, sine(48000.0, 80.0, level, 0.6));
    const std::span<const float> settled = std::span(out).last(14400);
    double harmonics = 0.0;
    for (int n = 2; n < 40; ++n)
    {
        const double h = static_cast<double>(tone(settled, 48000.0, 80.0 * n));
        harmonics += h * h;
    }
    return static_cast<float>(std::sqrt(harmonics)) / tone(settled, 48000.0, 80.0);
}
} // namespace

TEST_CASE("Bass amp: fully clean is clean, and gain and blend add dirt step by step")
{
    CHECK(dirt({.gain = 10, .blend = 0}) < 0.002f);
    CHECK(dirt({.gain = 0}) < 0.1f); // a small drive stays small
    CHECK(dirt({.gain = 3}) > dirt({.gain = 0}));
    CHECK(dirt({.gain = 8}) > dirt({.gain = 3}));
    CHECK(dirt({.gain = 5, .blend = 3}) < dirt({.gain = 5, .blend = 6}));
    CHECK(dirt({.gain = 5, .blend = 6}) < dirt({.gain = 5, .blend = 10}));
}

TEST_CASE("Bass amp: the lowest notes stay solid at any blend, gain and voice")
{
    const double rate = GENERATE(44100.0, 48000.0, 96000.0, 192000.0);
    // The clean and the distorted side must arrive together, or they cancel each other.
    for (const double hz : {27.5, 31.0, 41.0, 55.0, 98.0})
    {
        const auto lowest = [hz, rate](const Knobs& knobs)
        {
            const std::vector<float> out = through(knobs, sine(rate, hz, 0.12f, 0.6), rate);
            return decibels(tone(std::span(out).last(out.size() / 2), rate, hz) / 0.12f);
        };
        const float clean = lowest({.blend = 0});
        for (const float gain : {0.0f, 3.0f, 6.0f, 8.0f, 9.0f, 10.0f})
        {
            for (const float voice : {0.0f, 5.0f, 10.0f})
            {
                const float mixed = lowest({.gain = gain, .blend = 5, .voice = voice});
                INFO(hz << " Hz, gain " << gain << ", voice " << voice << ": " << mixed - clean << " dB");
                CHECK(mixed - clean > -7.0f); // half of the clean side is -6 dB
            }
        }
    }
}

TEST_CASE("Bass amp: tight scoops the middle, raw keeps it and has more top")
{
    const auto shape = [](float voice, double hz)
    { return gainAt({.gain = 0, .voice = voice}, hz) - gainAt({.gain = 0, .voice = voice}, 100.0); };
    CHECK(shape(0, 550) < -12.0f);
    CHECK(shape(10, 550) > shape(0, 550) + 10.0f);
    CHECK(shape(10, 6000) > shape(0, 6000) + 5.0f);
}

TEST_CASE("Bass amp: growl adds lows and bite adds pick attack to the dirt only")
{
    CHECK(gainAt({.gain = 0, .growl = 1}, 40) - gainAt({.gain = 0}, 40) > 5.0f);
    const float bite = gainAt({.gain = 0, .bite = 1}, 2700) - gainAt({.gain = 0}, 2700);
    CHECK(bite > 9.0f);
    CHECK(bite < 12.0f);
    CHECK(std::fabs(gainAt({.blend = 0, .growl = 1, .bite = 1}, 2700) - gainAt({.blend = 0}, 2700)) < 0.1f);
}

TEST_CASE("Bass amp: the tone knobs reach about 12 dB where they should")
{
    const auto reach = [](Knobs up, Knobs down, double hz)
    {
        up.blend = down.blend = 0;
        return gainAt(up, hz) - gainAt(down, hz);
    };
    for (const float range : {reach({.bass = 10}, {.bass = 0}, 80), reach({.mid = 10}, {.mid = 0}, 500),
                              reach({.treble = 10}, {.treble = 0}, 5000)})
    {
        CHECK(range > 20.0f);
        CHECK(range < 28.0f);
    }
}

TEST_CASE("Bass amp: comp evens out loud and soft notes, and keeps the loudness")
{
    const auto level = [](float comp, float input)
    {
        const std::vector<float> out = through({.blend = 0, .comp = comp}, sine(48000.0, 80.0, input, 1.0));
        return decibels(rms(std::span(out).last(14400)));
    };
    const auto range = [&level](float comp) { return level(comp, 0.25f) - level(comp, 0.06f); };
    CHECK(std::fabs(range(0) - 12.4f) < 0.2f);
    CHECK(range(5) < range(0) - 3.0f);
    CHECK(range(10) < range(5) - 1.5f);
    CHECK(std::fabs(level(10, 0.12f) - level(0, 0.12f)) < 3.0f);
}

TEST_CASE("Bass amp: comp does not jump at the first note, nor roughen the lowest ones")
{
    const std::vector<float> out = through({.blend = 0, .comp = 10}, sine(48000.0, 98.0, 0.12f, 0.6));
    const float first = peak(std::span(out).first(4800));
    const float settled = peak(std::span(out).last(14400));
    INFO("first " << first << ", settled " << settled);
    CHECK(first < 2.5f * settled);
    const std::vector<float> low = through({.blend = 0, .comp = 10}, sine(48000.0, 41.0, 0.12f, 0.6));
    const std::span<const float> end = std::span(low).last(14400);
    const float third = tone(end, 48000.0, 123.0) / tone(end, 48000.0, 41.0);
    INFO("third harmonic " << third);
    CHECK(third < 0.03f);
}

TEST_CASE("Bass amp: an uneven wave leaves no offset, and the delay is the one reported")
{
    std::vector<float> uneven = sine(48000.0, 55.0, 0.12f, 1.0);
    const std::vector<float> octave = sine(48000.0, 110.0, 0.06f, 1.0);
    for (std::size_t i = 0; i < uneven.size(); ++i)
    {
        uneven[i] += std::fabs(octave[i]);
    }
    const std::vector<float> out = through({.gain = 5}, uneven);
    double sum = 0.0;
    for (const float s : std::span(out).last(24000)) // whole waves
    {
        sum += static_cast<double>(s) / 24000.0;
    }
    CHECK(std::fabs(sum) < 0.002);

    dsp::BassAmp amp;
    amp.prepare(48000.0);
    std::vector<float> click(4800, 0.0f);
    click[1000] = 0.1f;
    const std::vector<float> heard = play(amp, click, Knobs{.blend = 0}.list()).left;
    const auto at = std::ranges::max_element(heard, {}, [](float x) { return std::fabs(x); }) - heard.begin();
    CHECK(std::fabs(static_cast<float>(at - 1000) - amp.latency()) <= 1.0f);
}

TEST_CASE("Bass amp: turning gain or blend changes the sound much more than the loudness")
{
    const std::vector<float> input = bass(48000.0, 2.4);
    const auto level = [&input](float gain, float blend)
    { return decibels(rms(through({.gain = gain, .blend = blend, .voice = 5}, input))); };
    const float usual = level(3, 5);
    for (const float gain : {0.0f, 5.0f, 10.0f})
    {
        for (const float blend : {0.0f, 5.0f, 10.0f})
        {
            INFO("gain " << gain << ", blend " << blend << ": " << level(gain, blend) - usual << " dB");
            CHECK(std::fabs(level(gain, blend) - usual) < 6.0f);
        }
    }
}

TEST_CASE("The bass cabinet keeps the lowest notes, keeps the pick and drops the fizz")
{
    const double rate = GENERATE(44100.0, 48000.0, 96000.0, 192000.0);
    dsp::Cabinet cabinet;
    cabinet.prepare(rate);
    const auto response = [&](dsp::CabinetVoice voice, double hz)
    {
        cabinet.setVoice(voice);
        std::vector<float> out = sine(rate, hz, 1.0f, 0.4);
        std::ranges::transform(out, out.begin(), [&](float x) { return cabinet.process(x); });
        return decibels(tone(std::span(out).last(out.size() / 2), rate, hz));
    };
    using enum dsp::CabinetVoice;
    const float middle = response(bass4x10, 1000);
    CHECK(response(bass4x10, 41) > middle - 5.0f);
    CHECK(response(bass4x10, 41) > response(closed4x12, 41) + 6.0f);
    CHECK(response(bass4x10, 27.5) > middle - 6.0f); // the low A
    CHECK(response(bass4x10, 15) < middle - 12.0f);
    CHECK(response(bass4x10, 2800) > middle + 1.5f);
    CHECK(response(bass4x10, 12000) < middle - 18.0f);
}
