#include "dsp/core/Pitch.h"
#include "Signals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <memory>

using namespace rig;
using namespace rig::test;

namespace
{
std::optional<float> hear(const std::vector<float>& sound, double rate, double lowest = dsp::lowestGuitar)
{
    const auto tap = std::make_unique<dsp::PitchTap>();
    tap->prepare(rate);
    for (const float s : sound)
    {
        tap->push(s);
    }
    std::array<float, dsp::PitchTap::window> window{};
    return tap->read(window) ? dsp::findPitch(window, tap->rate(), lowest) : std::nullopt;
}
} // namespace

TEST_CASE("The tuner is right within 1 cent on every string, also when it is far out of tune")
{
    const double rate = GENERATE(44100.0, 48000.0, 96000.0, 192000.0);
    const bool bassStrings = GENERATE(false, true);
    const std::span<const float> tuning =
        bassStrings ? std::span<const float>(dsp::bassTuning) : std::span<const float>(dsp::standardTuning);
    for (const float target : tuning)
    {
        for (const float off : {-90.0f, -20.0f, -3.0f, 0.0f, 7.0f, 45.0f})
        {
            const double hz = static_cast<double>(target) * std::exp2(static_cast<double>(off) / 1200.0);
            // A string is richer than a sine, and its octave is often louder than its lowest tone.
            std::vector<float> note = sine(rate, hz, 0.05f, 0.4);
            for (int n = 2; n < 7; ++n)
            {
                const std::vector<float> harmonic =
                    sine(rate, hz * n, n == 2 ? 0.09f : 0.05f / static_cast<float>(n), 0.4);
                std::ranges::transform(note, harmonic, note.begin(), std::plus{});
            }
            const std::optional<float> heard = hear(note, rate, bassStrings ? dsp::lowestBass : dsp::lowestGuitar);
            INFO("string at " << target << " Hz, off by " << off << ", rate " << rate);
            REQUIRE(heard);
            CHECK(std::fabs(dsp::centsBetween(*heard, static_cast<float>(hz))) < 1.0f);
        }
    }
}

TEST_CASE("The tuner says nothing without a clear note")
{
    CHECK_FALSE(hear(std::vector<float>(24000, 0.0f), 48000.0));
    CHECK_FALSE(hear(sine(48000.0, 110.0, 0.0001f, 0.5), 48000.0)); // too quiet
    std::vector<float> noise(24000);
    std::mt19937 random(5);
    std::uniform_real_distribution<float> any(-0.1f, 0.1f);
    std::ranges::generate(noise, [&] { return any(random); });
    CHECK_FALSE(hear(noise, 48000.0));
    CHECK_FALSE(hear(std::vector<float>(100, 0.1f), 48000.0)); // too short
}

TEST_CASE("The guitar tuner ignores mains hum and finds no deep notes in a chord")
{
    CHECK_FALSE(hear(sine(48000.0, 50.0, 0.001f, 0.5), 48000.0));
    std::vector<float> chord = sine(48000.0, 82.41, 0.05f, 0.5);
    const std::vector<float> fifth = sine(48000.0, 123.47, 0.05f, 0.5);
    std::ranges::transform(chord, fifth, chord.begin(), std::plus{});
    CHECK_FALSE(hear(chord, 48000.0));
}

TEST_CASE("The nearest string is found")
{
    CHECK(dsp::nearestString(82.4f).string == 0);
    CHECK(dsp::nearestString(108.0f).string == 1);
    CHECK(dsp::nearestString(108.0f).cents < -30.0f);
    CHECK(dsp::nearestString(335.0f).string == 5);
    CHECK(dsp::nearestString(27.6f, dsp::bassTuning).string == 0);
    CHECK(dsp::nearestString(31.0f, dsp::bassTuning).string == 1);
    CHECK(dsp::nearestString(41.0f, dsp::bassTuning).string == 2);
    CHECK(dsp::nearestString(97.0f, dsp::bassTuning).string == 5);
}
