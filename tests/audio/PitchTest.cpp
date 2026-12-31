#include "dsp/core/Pitch.h"
#include "Signals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <memory>
#include <utility>

using namespace rig;
using namespace rig::test;

namespace
{
std::optional<float> hear(const std::vector<float>& sound, double rate)
{
    const auto tap = std::make_unique<dsp::PitchTap>();
    tap->prepare(rate);
    for (const float s : sound)
    {
        tap->push(s);
    }
    std::array<float, dsp::PitchTap::window> window{};
    return tap->read(window) ? dsp::findPitch(window, tap->rate()) : std::nullopt;
}
} // namespace

TEST_CASE("The tuner is right within 1 cent on every string of guitar and bass, also far out of tune")
{
    const double rate = GENERATE(44100.0, 48000.0, 96000.0, 192000.0);
    // Low A of a bass, B, C, E, F#, A, drop D, and the open strings of a guitar.
    for (const float target : {27.5f, 30.87f, 32.7f, 41.2f, 46.25f, 55.0f, 73.42f, 82.41f, 97.999f, 110.0f, 146.83f,
                               196.0f, 246.94f, 329.63f, 659.26f})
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
            const std::optional<float> heard = hear(note, rate);
            INFO("string at " << target << " Hz, off by " << off << ", rate " << rate);
            REQUIRE(heard);
            CHECK(std::fabs(1200.0f * std::log2(*heard / static_cast<float>(hz))) < 1.0f);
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

TEST_CASE("The tuner ignores mains hum and finds no deep notes in a chord")
{
    CHECK_FALSE(hear(sine(48000.0, 50.0, 0.001f, 0.5), 48000.0));
    for (const double hum : {60.0, 100.0, 120.0, 150.0, 180.0})
    {
        CHECK_FALSE(hear(sine(48000.0, hum, 0.002f, 0.5), 48000.0));
    }
    CHECK(hear(sine(48000.0, 50.0, 0.05f, 0.5), 48000.0)); // a string on its way to G is not hum
    for (const auto& [low, high] : {std::pair{82.41, 123.47}, std::pair{110.0, 164.81}, std::pair{41.2, 61.74}})
    {
        std::vector<float> chord = sine(48000.0, low, 0.05f, 0.5);
        const std::vector<float> fifth = sine(48000.0, high, 0.05f, 0.5);
        std::ranges::transform(chord, fifth, chord.begin(), std::plus{});
        INFO(low << " and " << high);
        CHECK_FALSE(hear(chord, 48000.0));
    }
}

TEST_CASE("A weak lowest tone, as on a low bass string, is still the note")
{
    std::vector<float> note = sine(48000.0, 27.5, 0.004f, 0.5);
    for (int n = 2; n < 9; ++n)
    {
        const std::vector<float> harmonic = sine(48000.0, 27.5 * n, 0.05f, 0.5);
        std::ranges::transform(note, harmonic, note.begin(), std::plus{});
    }
    const std::optional<float> heard = hear(note, 48000.0);
    REQUIRE(heard);
    CHECK(std::fabs(dsp::centsFrom(*heard, 21)) < 2.0f);
}

TEST_CASE("A thick string with a loud octave is not taken for the octave, nor the other way round")
{
    const auto mix = [](std::initializer_list<std::pair<double, float>> tones)
    {
        std::vector<float> sum(24000, 0.0f);
        for (const auto& [hz, level] : tones)
        {
            const std::vector<float> one = sine(48000.0, hz, level * 0.1f, 0.5);
            std::ranges::transform(sum, one, sum.begin(), std::plus{});
        }
        return sum;
    };
    for (const double low : {27.5, 30.87, 41.2, 55.0})
    {
        const auto heard =
            hear(mix({{low, 0.1f}, {2 * low, 1.0f}, {3 * low, 0.05f}, {4 * low, 0.3f}, {5 * low, 0.02f}}), 48000.0);
        REQUIRE(heard);
        CHECK(std::fabs(1200.0 * std::log2(static_cast<double>(*heard) / low)) < 3.0);
    }
    // An open A, with the low A string ringing along quietly.
    const auto open = hear(mix({{55.0, 1.0f}, {110.0, 0.5f}, {165.0, 0.3f}, {27.5, 0.03f}, {82.5, 0.02f}}), 48000.0);
    REQUIRE(open);
    CHECK(dsp::nearestNote(*open).number == 33);
}

TEST_CASE("Every pitch has a nearest note")
{
    CHECK(dsp::nearestNote(440.0f).number == 69);
    CHECK(dsp::nearestNote(27.5f).number == 21);
    CHECK(dsp::nearestNote(30.87f).number == 23);
    CHECK(dsp::nearestNote(108.0f).number == 45);
    CHECK(dsp::nearestNote(108.0f).cents < -30.0f);
    for (float hz = 25.0f; hz < 1000.0f; hz *= 1.003f)
    {
        CHECK(std::fabs(dsp::nearestNote(hz).cents) <= 50.1f);
    }
}
