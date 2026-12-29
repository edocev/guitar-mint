#include "dsp/core/Denormals.h"
#include "dsp/core/Limiter.h"
#include "dsp/core/Ramp.h"
#include "dsp/core/SampleFormat.h"
#include "engine/GuitarEngine.h"

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <limits>
#include <numbers>
#include <random>
#include <thread>
#include <vector>

using namespace rig;
using Catch::Approx;
using dsp::SampleFormat;

namespace
{
std::vector<float> sine(double rate, double hz, float level, std::size_t frames)
{
    std::vector<float> out(frames);
    for (std::size_t i = 0; i < frames; ++i)
    {
        out[i] = level * static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
    }
    return out;
}

struct Stereo
{
    std::vector<float> left, right;
};

Stereo run(engine::GuitarEngine& engine, const std::vector<float>& input, std::size_t block)
{
    Stereo out{std::vector<float>(input.size()), std::vector<float>(input.size())};
    for (std::size_t at = 0; at < input.size(); at += block)
    {
        const std::size_t n = std::min(block, input.size() - at);
        engine.process(std::span(input).subspan(at, n), std::span(out.left).subspan(at, n),
                       std::span(out.right).subspan(at, n));
    }
    return out;
}

float peak(std::span<const float> samples)
{
    float loudest = 0.0f;
    for (const float s : samples)
    {
        loudest = std::max(loudest, std::fabs(s));
    }
    return loudest;
}

float biggestStep(std::span<const float> samples)
{
    float step = 0.0f;
    for (std::size_t i = 1; i < samples.size(); ++i)
    {
        step = std::max(step, std::fabs(samples[i] - samples[i - 1]));
    }
    return step;
}

const float inf = std::numeric_limits<float>::infinity();
const float nan_ = std::numeric_limits<float>::quiet_NaN();
} // namespace

TEST_CASE("A ramp arrives exactly, on time, in even steps")
{
    dsp::Ramp ramp;
    ramp.prepare(1000.0, 0.1, 0.0f);
    ramp.setTarget(1.0f);
    float previous = 0.0f;
    for (int i = 0; i < 99; ++i)
    {
        const float value = ramp.next();
        CHECK(value - previous == Approx(0.01f).margin(1e-5));
        previous = value;
    }
    CHECK(ramp.next() == 1.0f);
    CHECK_FALSE(ramp.moving());
}

TEST_CASE("Nothing gets past the limiter, however loud or broken")
{
    const double rate = GENERATE(44100.0, 48000.0, 96000.0, 192000.0);
    dsp::Limiter limiter;
    limiter.prepare(rate);
    std::mt19937 random(1);
    std::uniform_real_distribution<float> any(-1.0f, 1.0f);
    float loudest = 0.0f;
    bool finite = true;
    for (int i = 0; i < 200000; ++i)
    {
        const float scale = std::pow(10.0f, static_cast<float>(i % 40) - 2.0f); // up to 10^37
        float l = i % 997 == 0 ? nan_ : i % 991 == 0 ? inf : any(random) * scale;
        float r = i % 983 == 0 ? -inf : any(random) * scale;
        limiter.process(l, r);
        finite = finite && std::isfinite(l) && std::isfinite(r);
        loudest = std::max({loudest, std::fabs(l), std::fabs(r)});
    }
    CHECK(finite);
    CHECK(loudest <= dsp::Limiter::ceiling);
}

TEST_CASE("The limiter leaves normal levels alone and recovers after a peak")
{
    dsp::Limiter limiter;
    limiter.prepare(48000.0);
    float l = 0.5f;
    float r = -0.25f;
    limiter.process(l, r);
    CHECK(l == 0.5f);
    CHECK(r == -0.25f);

    l = r = 8.0f;
    limiter.process(l, r);
    CHECK(limiter.gain() < 0.12f);
    for (int i = 0; i < 48000; ++i)
    {
        l = r = 0.1f;
        limiter.process(l, r);
    }
    CHECK(limiter.gain() == Approx(1.0f).margin(0.001));
}

TEST_CASE("The limiter turns both sides down together")
{
    dsp::Limiter limiter;
    limiter.prepare(48000.0);
    float l = 4.0f;
    float r = 0.4f;
    limiter.process(l, r);
    CHECK(l / r == Approx(10.0f));
}

TEST_CASE("Samples survive the trip to every sound card format and back")
{
    const auto [format, precision] = GENERATE(table<SampleFormat, float>({{SampleFormat::int16, 1.0f / 32768},
                                                                          {SampleFormat::int24Packed, 1.0f / 8388608},
                                                                          {SampleFormat::int24, 1.0f / 8388608},
                                                                          {SampleFormat::int32, 1.0f / 8388608}}));
    const std::vector<float> original{0.0f, 0.5f, -0.5f, 0.999f, -1.0f, 0.001f, -0.001f};
    constexpr std::size_t channels = 4;
    std::vector<std::byte> bytes(original.size() * channels * dsp::bytesPer(format));
    dsp::writeChannel(original, format, channels, 2, bytes);
    std::vector<float> back(original.size());
    dsp::readChannel(bytes, format, channels, 2, back);
    for (std::size_t i = 0; i < original.size(); ++i)
    {
        CHECK(back[i] == Approx(original[i]).margin(precision));
    }
    dsp::readChannel(bytes, format, channels, 1, back); // the neighbours stay silent
    CHECK(peak(back) == 0.0f);
}

TEST_CASE("Too loud or broken samples clip instead of wrapping around")
{
    const SampleFormat format =
        GENERATE(SampleFormat::int16, SampleFormat::int24Packed, SampleFormat::int24, SampleFormat::int32);
    const std::vector<float> wild{2.0f, -2.0f, inf, nan_, 1.0f};
    std::vector<std::byte> bytes(wild.size() * dsp::bytesPer(format));
    dsp::writeChannel(wild, format, 1, 0, bytes);
    std::vector<float> back(wild.size());
    dsp::readChannel(bytes, format, 1, 0, back);
    CHECK(back[0] > 0.99f);
    CHECK(back[1] == -1.0f);
    CHECK(back[2] == 0.0f);
    CHECK(back[3] == 0.0f);
    CHECK(back[4] > 0.99f);
}

TEST_CASE("A short buffer or a missing channel gives silence, not a crash")
{
    const std::vector<std::byte> bytes(10);
    std::vector<float> out(64, 1.0f);
    dsp::readChannel(bytes, SampleFormat::int32, 2, 0, out);
    CHECK(peak(out) == 0.0f);
    std::ranges::fill(out, 1.0f);
    dsp::readChannel(bytes, SampleFormat::int16, 2, 5, out);
    CHECK(peak(out) == 0.0f);
}

TEST_CASE("The engine is silent until it is unmuted")
{
    engine::GuitarEngine engine;
    engine.prepare(48000.0, 9600);
    const std::vector<float> input = sine(48000, 220, 0.5f, 4800);
    CHECK(peak(run(engine, input, 128).left) == 0.0f);
    CHECK(engine.silent());
    CHECK(engine.takeInputPeak() == Approx(0.5f).margin(0.01)); // the meter still shows the guitar
    CHECK(engine.takeOutputPeak() == 0.0f);
}

TEST_CASE("At 50% the guitar passes through unchanged")
{
    const double rate = GENERATE(44100.0, 48000.0, 96000.0, 192000.0);
    engine::GuitarEngine engine;
    engine.setVolume(50.0f);
    engine.setMuted(false);
    engine.prepare(rate, 9600);
    const auto frames = static_cast<std::size_t>(rate / 5);
    const std::vector<float> input = sine(rate, 440, 0.5f, frames);
    const Stereo out = run(engine, input, 64);
    float error = 0.0f;
    for (std::size_t i = frames / 2; i < frames; ++i)
    {
        error = std::max({error, std::fabs(out.left[i] - input[i]), std::fabs(out.right[i] - input[i])});
    }
    CHECK(error < 1e-6f);
}

TEST_CASE("The sound does not depend on the block size")
{
    const std::vector<float> input = sine(48000, 330, 0.9f, 9600);
    const auto play = [&input](std::size_t block)
    {
        engine::GuitarEngine engine;
        engine.setVolume(90.0f);
        engine.setMuted(false);
        engine.prepare(48000.0, 9600);
        return run(engine, input, block).left;
    };
    const std::vector<float> reference = play(1);
    for (const std::size_t block : {7U, 64U, 128U, 256U, 9600U})
    {
        CHECK(play(block) == reference);
    }
}

TEST_CASE("Mute, volume and stopping never click")
{
    engine::GuitarEngine engine;
    engine.setVolume(50.0f);
    engine.setMuted(false);
    engine.prepare(48000.0, 9600);
    const std::vector<float> steady(4800, 0.5f); // on a constant signal any jump is a click
    std::vector<float> heard = run(engine, steady, 64).left;
    const auto hear = [&]
    {
        const std::vector<float> more = run(engine, steady, 64).left;
        heard.insert(heard.end(), more.begin(), more.end());
    };
    engine.setMuted(true);
    hear();
    CHECK(engine.silent());
    CHECK(heard.back() == 0.0f);
    engine.setMuted(false);
    hear();
    CHECK(heard.back() == Approx(0.5f));
    engine.setVolume(0.0f);
    hear();
    engine.setVolume(60.0f);
    hear();
    engine.setStopping(true);
    hear();
    CHECK(engine.silent());
    CHECK(biggestStep(heard) < 0.002f);
}

TEST_CASE("Full volume into a hot input stays below the ceiling")
{
    engine::GuitarEngine engine;
    engine.setVolume(100.0f);
    engine.setMuted(false);
    engine.prepare(48000.0, 9600);
    std::vector<float> input = sine(48000, 110, 1.0f, 48000);
    input[20000] = nan_;
    input[20001] = inf;
    const Stereo out = run(engine, input, 128);
    CHECK(peak(out.left) <= dsp::Limiter::ceiling);
    CHECK(peak(out.left) > 0.85f);
    CHECK(std::ranges::all_of(out.right, [](float s) { return std::isfinite(s); }));
}

TEST_CASE("Volume maps 0, 50 and 100 percent and ignores nonsense")
{
    CHECK(engine::GuitarEngine::volumeGain(0) == 0.0f);
    CHECK(engine::GuitarEngine::volumeGain(50) == 1.0f);
    CHECK(engine::GuitarEngine::volumeGain(100) == 4.0f);
    CHECK(engine::GuitarEngine::volumeGain(1000) == 4.0f);
    CHECK(engine::GuitarEngine::volumeGain(nan_) == 0.0f);
}

TEST_CASE("An empty block is harmless")
{
    engine::GuitarEngine engine;
    engine.prepare(48000.0, 9600);
    engine.process({}, {}, {});
    CHECK(engine.silent());
}

TEST_CASE("Controls and meters can be used while the audio thread runs")
{
    engine::GuitarEngine engine;
    engine.prepare(48000.0, 9600);
    std::atomic<bool> go{true};
    std::atomic<bool> started{false};
    std::thread audio(
        [&]
        {
            const std::vector<float> input(64, 0.5f);
            std::vector<float> l(64);
            std::vector<float> r(64);
            while (go.load())
            {
                engine.process(input, l, r);
                started.store(true);
            }
        });
    while (!started.load()) // a busy computer may start the thread late
    {
        std::this_thread::yield();
    }
    float seen = 0.0f;
    for (int i = 0; i < 20000; ++i)
    {
        engine.setVolume(static_cast<float>(i % 100));
        engine.setMuted(i % 3 == 0);
        seen = std::max(seen, engine.takeInputPeak());
        engine.takeOutputPeak();
    }
    go.store(false);
    audio.join();
    CHECK(seen == 0.5f);
}

TEST_CASE("Tiny numbers become zero inside the guard and return to normal after it")
{
    volatile float tiny = std::numeric_limits<float>::denorm_min();
    {
        const dsp::FlushDenormals guard;
        volatile float result = tiny * 1.0f;
        CHECK(result == 0.0f);
    }
    volatile float after = tiny * 1.0f;
    CHECK(after != 0.0f);
}
