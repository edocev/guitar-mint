#include "Signals.h"
#include "engine/GuitarEngine.h"

#include <catch2/catch_test_macros.hpp>
#include <limits>

namespace
{
using rig::engine::GuitarEngine;
using rig::engine::Music;

/// Plays a sine from another program, whose clock differs, into the music and returns the left side.
std::vector<float> through(Music& music, double rate, double clock, double hz, double seconds)
{
    const auto chunk = static_cast<std::size_t>(rate / 100);
    std::vector<float> out;
    std::vector<float> stereo(2 * chunk);
    double made = 0.0;
    std::size_t sent = 0;
    std::array<float, 16> left{};
    std::array<float, 16> right{};
    while (static_cast<double>(out.size()) < rate * seconds)
    {
        made += static_cast<double>(left.size()) * clock;
        // Chunks arrive up to 6 ms late, as on a busy computer.
        const double late = (sent / chunk) % 7 == 3 ? 0.006 * rate : 0.0;
        if (made >= static_cast<double>(sent + chunk) + late)
        {
            for (std::size_t i = 0; i < chunk; ++i)
            {
                const double t = static_cast<double>(sent + i) / rate;
                stereo[2 * i] = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * t));
                stereo[2 * i + 1] = -stereo[2 * i];
            }
            music.push(stereo);
            sent += chunk;
        }
        music.pull(left, right);
        out.insert(out.end(), left.begin(), left.end());
    }
    return out;
}

float loudest(std::span<const float> samples)
{
    float peak = 0.0f;
    for (const float x : samples)
    {
        peak = std::max(peak, std::fabs(x));
    }
    return peak;
}

float roughest(std::span<const float> samples)
{
    float jump = 0.0f;
    for (std::size_t i = 1; i < samples.size(); ++i)
    {
        jump = std::max(jump, std::fabs(samples[i] - samples[i - 1]));
    }
    return jump;
}
} // namespace

TEST_CASE("Music plays on without gaps although the two clocks differ")
{
    for (const double rate : {44100.0, 48000.0, 96000.0})
    {
        for (const double clock : {0.9995, 1.0, 1.0005})
        {
            Music music;
            music.prepare(rate);
            const std::vector<float> out = through(music, rate, clock, 440.0, 40.0);
            INFO(rate << " Hz, clock " << clock);
            const auto window = static_cast<std::size_t>(rate / 200);
            float quietest = 1.0f;
            for (std::size_t i = static_cast<std::size_t>(rate / 5); i + window < out.size(); i += window)
            {
                quietest = std::min(quietest, loudest(std::span(out).subspan(i, window)));
            }
            CHECK(quietest > 0.49f);
            CHECK(loudest(out) < 0.505f);
            CHECK(roughest(out) < 0.5f * 2.0f * 3.15f * 440.0f / static_cast<float>(rate) * 1.02f);
        }
    }
}

TEST_CASE("High notes in the music stay as loud")
{
    Music music;
    music.prepare(48000.0);
    const std::vector<float> out = through(music, 48000.0, 1.0003, 15000.0, 20.0);
    double sum = 0.0;
    for (const float x : std::span(out).subspan(480000))
    {
        sum += static_cast<double>(x) * static_cast<double>(x);
    }
    const double level = std::sqrt(2.0 * sum / static_cast<double>(out.size() - 480000));
    CHECK(20.0 * std::log10(level / 0.5) > -0.5);
}

TEST_CASE("Music that stops, starts or arrives all at once never clicks, and the delay stays short")
{
    Music music;
    music.prepare(48000.0);
    std::vector<float> out;
    std::array<float, 16> left{};
    std::array<float, 16> right{};
    const auto play = [&](std::size_t samples)
    {
        for (std::size_t i = 0; i < samples; i += 16)
        {
            music.pull(left, right);
            out.insert(out.end(), left.begin(), left.end());
        }
    };
    play(4800);
    CHECK(loudest(out) == 0.0f);
    music.push(std::vector<float>(2 * 100000, 0.5f)); // two seconds at once, as at the start
    play(9600);
    CHECK(loudest(out) > 0.49f);
    CHECK(out.back() == 0.0f); // only the last 40 ms were played
    CHECK(roughest(out) < 0.01f);
    music.push(std::vector<float>(2 * 1000000, 0.5f)); // more than fits
    play(9600);
    CHECK(roughest(out) < 0.01f);
    std::vector<float> bad(2 * 4800, std::numeric_limits<float>::quiet_NaN());
    music.push(bad);
    play(4800);
    CHECK(std::ranges::all_of(out, [](float x) { return std::isfinite(x); }));
}

TEST_CASE("If the card opens so slowly that music is lost, it still begins without a jump")
{
    for (const double seconds : {1.0, 2.7, 2.74, 4.0})
    {
        Music music;
        music.prepare(48000.0);
        std::size_t sent = 0;
        const auto push = [&]
        {
            std::vector<float> stereo(960);
            for (std::size_t i = 0; i < 480; ++i, ++sent)
            {
                stereo[2 * i] = stereo[2 * i + 1] =
                    0.5f * static_cast<float>(std::sin(0.0131 * static_cast<double>(sent)));
            }
            music.push(stereo);
        };
        while (static_cast<double>(sent) < 48000.0 * seconds)
        {
            push();
        }
        std::vector<float> out;
        std::array<float, 16> left{};
        std::array<float, 16> right{};
        for (int chunk = 0; chunk < 100; ++chunk)
        {
            for (int i = 0; i < 30; ++i)
            {
                music.pull(left, right);
                out.insert(out.end(), left.begin(), left.end());
            }
            push();
        }
        INFO(seconds);
        CHECK(loudest(out) > 0.49f);
        CHECK(roughest(out) < 0.012f);
    }
}

TEST_CASE("Muting the guitar leaves the music, both together stay below the limit, and stopping silences both")
{
    GuitarEngine engine;
    engine.setVolume(100.0f);
    engine.prepare(48000.0, 128);
    engine.music().prepare(48000.0);
    const std::vector<float> guitar(128, 0.9f);
    std::vector<float> left(128);
    std::vector<float> right(128);
    const std::vector<float> song(2 * 128, 0.9f);
    float peak = 0.0f;
    const auto run = [&](int blocks)
    {
        peak = 0.0f;
        for (int i = 0; i < blocks; ++i)
        {
            engine.music().push(song);
            engine.process(guitar, left, right);
            peak = std::max(peak, loudest(left));
        }
    };
    run(100); // still muted
    CHECK(loudest(left) > 0.8f);
    CHECK_FALSE(engine.silent());
    engine.setMuted(false);
    run(200);
    CHECK(peak <= rig::dsp::Limiter::ceiling);
    engine.setMuted(true);
    engine.music().setVolume(50.0f);
    run(400);
    CHECK(std::fabs(left.back() - 0.225f) < 0.01f);
    engine.setStopping(true);
    run(20);
    CHECK(engine.silent());
    CHECK(loudest(left) == 0.0f);
}
