#include "Signals.h"
#include "dsp/amp/Amp.h"
#include "dsp/amp/BassAmp.h"
#include "dsp/effects/Dirt.h"
#include "dsp/effects/Dynamics.h"
#include "dsp/effects/Movement.h"
#include "dsp/effects/Space.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <functional>
#include <memory>
#include <string>

using namespace rig;
using namespace rig::test;

namespace
{
struct Subject
{
    std::string name;
    std::function<std::unique_ptr<dsp::Effect>()> make;
    std::vector<float> low, usual, high;
    float tail; // seconds until silence at the usual settings
};

std::vector<Subject> subjects()
{
    const auto of = []<typename T>(std::type_identity<T>) { return [] { return std::make_unique<T>(); }; };
    const auto amp = [](dsp::AmpVoice voice)
    {
        return [voice]
        {
            auto made = std::make_unique<dsp::Amp>();
            made->setVoice(voice);
            return made;
        };
    };
    using std::type_identity;
    const std::vector<float> zero(5, 0.0f);
    const std::vector<float> noon{5, 5, 6, 5.5f, 6};
    const std::vector<float> ten(5, 10.0f);
    return {
        {"gate", of(type_identity<dsp::Gate>{}), {0, 5}, {2.5f, 120}, {10, 500}, 0.5f},
        {"wah", of(type_identity<dsp::AutoWah>{}), {0, 0, 0}, {6, 5.5f, 8.5f}, {10, 10, 10}, 0.5f},
        {"overdrive", of(type_identity<dsp::Overdrive>{}), {0, 0, 0}, {4, 6, 7}, {10, 10, 10}, 0.5f},
        {"fuzz", of(type_identity<dsp::Fuzz>{}), {0, 0, 0}, {6.5f, 4.5f, 5.5f}, {10, 10, 10}, 0.5f},
        {"chorus", of(type_identity<dsp::Chorus>{}), {0.1f, 0, 0}, {0.7f, 4.5f, 4}, {6, 10, 10}, 0.5f},
        {"phaser", of(type_identity<dsp::Phaser>{}), {0.1f, 0}, {0.4f, 6}, {6, 10}, 0.5f},
        {"echo", of(type_identity<dsp::Echo>{}), {40, 0, 0}, {380, 3.5f, 3}, {1200, 10, 10}, 5.0f},
        {"reverb", of(type_identity<dsp::Reverb>{}), {0, 0, 0}, {4.5f, 5, 2.5f}, {10, 10, 10}, 3.0f},
        {"british amp", amp(dsp::AmpVoice::british), zero, noon, ten, 0.5f},
        {"american amp", amp(dsp::AmpVoice::american), zero, noon, ten, 0.5f},
        {"modern amp", amp(dsp::AmpVoice::modern), zero, noon, ten, 0.5f},
        {"bass amp",
         of(type_identity<dsp::BassAmp>{}),
         std::vector<float>(10, 0.0f),
         {3, 5, 5, 5, 6, 5, 3, 4, 0, 1},
         {10, 10, 10, 10, 10, 10, 10, 10, 1, 1},
         0.5f},
        {"bass amp, clean side", // full blend leaves it out
         of(type_identity<dsp::BassAmp>{}),
         {0, 0, 0, 0, 10, 0, 0, 10, 0, 0},
         {3, 5, 5, 5, 6, 0, 3, 4, 0, 1},
         {10, 10, 10, 10, 10, 0, 10, 10, 1, 1},
         0.5f},
    };
}
} // namespace

TEST_CASE("Every effect: silence stays silence, and tails end")
{
    for (const Subject& s : subjects())
    {
        INFO(s.name);
        const auto effect = s.make();
        effect->prepare(48000.0);
        CHECK(peak(play(*effect, std::vector<float>(9600), s.usual).left) < 1e-5f);
        play(*effect, guitar(48000.0, 0.5), s.usual);
        play(*effect, std::vector<float>(static_cast<std::size_t>(48000.0f * s.tail)), s.usual);
        CHECK(peak(play(*effect, std::vector<float>(4800), s.usual).left) < 0.0011f); // -59 dB
    }
}

TEST_CASE("Every effect: finite and bounded at every extreme and sample rate")
{
    const double rate = GENERATE(44100.0, 48000.0, 96000.0, 192000.0);
    for (const Subject& s : subjects())
    {
        INFO(s.name << " at " << rate);
        const std::vector<float> loud = sine(rate, 97.0, 1.0f, 0.3);
        for (const std::vector<float>* controls : {&s.low, &s.usual, &s.high})
        {
            const auto effect = s.make();
            effect->prepare(rate);
            const Stereo out = play(*effect, loud, *controls);
            CHECK(finite(out.left));
            CHECK(finite(out.right));
            CHECK(peak(out.left) < 12.0f);
        }
    }
}

TEST_CASE("Every effect: the same loudness and tone at every sample rate")
{
    for (const Subject& s : subjects())
    {
        INFO(s.name);
        const auto level = [&s](double rate)
        {
            const auto effect = s.make();
            effect->prepare(rate);
            return decibels(rms(play(*effect, sine(rate, 440.0, 0.12f, 1.0), s.usual).left));
        };
        const float reference = level(48000.0);
        for (const double rate : {44100.0, 96000.0, 192000.0})
        {
            CHECK(std::fabs(level(rate) - reference) < 1.0f);
        }
    }
}

TEST_CASE("Every effect: reset is as good as new")
{
    for (const Subject& s : subjects())
    {
        INFO(s.name);
        const std::vector<float> input = guitar(48000.0, 0.5);
        const auto used = s.make();
        used->prepare(48000.0);
        play(*used, input, s.high);
        used->reset();
        const auto fresh = s.make();
        fresh->prepare(48000.0);
        CHECK(play(*used, input, s.usual) == play(*fresh, input, s.usual));
    }
}

TEST_CASE("Every effect: loudness stays close to the clean guitar at the usual settings")
{
    const std::vector<float> input = guitar(48000.0, 3.2);
    for (const Subject& s : subjects())
    {
        const auto effect = s.make();
        effect->prepare(48000.0);
        const float change = decibels(rms(play(*effect, input, s.usual).left)) - decibels(rms(input));
        INFO(s.name << " changes the level by " << change << " dB");
        CHECK(change > -4.0f);
        CHECK(change < 9.0f);
    }
}

TEST_CASE("Distortion folds back very little")
{
    // 5 kHz is a hard case: its 9th and 11th harmonics at 45 and 55 kHz would come back at 3 and 7 kHz.
    for (const Subject& s : subjects())
    {
        if (s.name != "overdrive" && s.name != "fuzz" && s.name.find("amp") == std::string::npos)
        {
            continue;
        }
        const auto effect = s.make();
        effect->prepare(48000.0);
        const Stereo out = play(*effect, sine(48000.0, 5000.0, 0.12f, 0.5), s.usual);
        const std::span<const float> settled = std::span(out.left).subspan(9600);
        const float wanted = tone(settled, 48000.0, 5000.0);
        const float folded = std::max({tone(settled, 48000.0, 3000.0), tone(settled, 48000.0, 7000.0),
                                       tone(settled, 48000.0, 2000.0), tone(settled, 48000.0, 8000.0)});
        INFO(s.name << ": folded tones " << decibels(folded / wanted) << " dB");
        CHECK(decibels(folded / wanted) < -40.0f);
    }
}

TEST_CASE("The gate silences hum between notes and leaves notes alone")
{
    dsp::Gate gate;
    gate.prepare(48000.0);
    const std::vector<float> hum = sine(48000.0, 50.0, 0.0005f, 1.0); // -66 dB
    const Stereo quiet = play(gate, hum, {2.5f, 120});
    CHECK(peak(std::span(quiet.left).last(4800)) < 2e-6f);
    const std::vector<float> note = sine(48000.0, 220.0, 0.1f, 0.5);
    const Stereo out = play(gate, note, {2.5f, 120});
    CHECK(rms(std::span(out.left).last(9600)) > 0.999f * rms(std::span(note).last(9600)));
}

TEST_CASE("The echo repeats at the time shown")
{
    dsp::Echo echo;
    echo.prepare(48000.0);
    std::vector<float> click(48000, 0.0f);
    click[0] = 1.0f;
    const Stereo out = play(echo, click, {250, 5, 10});
    const auto loudest = std::max_element(out.left.begin() + 100, out.left.end()) - out.left.begin();
    CHECK(std::abs(loudest - 12000) < 8);
    const auto second = std::max_element(out.right.begin() + 18000, out.right.end()) - out.right.begin();
    CHECK(std::abs(second - 24000) < 60); // and swaps sides
}

TEST_CASE("Even the longest echo and reverb fade out")
{
    dsp::Echo echo;
    dsp::Reverb reverb;
    for (dsp::Effect* effect : {static_cast<dsp::Effect*>(&echo), static_cast<dsp::Effect*>(&reverb)})
    {
        const std::vector<float> all =
            effect == &echo ? std::vector<float>{100, 10, 10} : std::vector<float>{10, 10, 10};
        effect->prepare(48000.0);
        play(*effect, guitar(48000.0, 1.0), all);
        const float early = rms(play(*effect, std::vector<float>(48000), all).left);
        play(*effect, std::vector<float>(48000 * 5), all);
        CHECK(rms(play(*effect, std::vector<float>(48000), all).left) < early * 0.05f);
    }
}

TEST_CASE("The wah opens when picking harder")
{
    const auto brightness = [](float level)
    {
        dsp::AutoWah wah;
        wah.prepare(48000.0);
        std::vector<float> input = sine(48000.0, 220.0, level, 0.6);
        const std::vector<float> treble = sine(48000.0, 1500.0, level * 0.2f, 0.6);
        std::ranges::transform(input, treble, input.begin(), std::plus{});
        const Stereo out = play(wah, input, {6, 5.5f, 10});
        const std::span<const float> settled = std::span(out.left).last(14400);
        return tone(settled, 48000.0, 1500.0) / tone(settled, 48000.0, 220.0);
    };
    CHECK(brightness(0.3f) > 3.0f * brightness(0.01f));
}
