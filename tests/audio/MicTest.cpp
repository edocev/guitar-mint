#include "Signals.h"
#include "dsp/voice/Voice.h"
#include "engine/MicEngine.h"

#include <catch2/catch_test_macros.hpp>
#include <limits>

using namespace rig;
using namespace rig::test;
using enum engine::MicPart;

namespace
{
std::vector<float> noise(double seconds, float level)
{
    std::vector<float> out(static_cast<std::size_t>(48000.0 * seconds));
    std::mt19937 random(9);
    std::uniform_real_distribution<float> any(-level, level);
    std::ranges::generate(out, [&] { return any(random); });
    return out;
}

/// A buzzing throat through three vowel resonances, with syllables. Enough for the filter to call it a voice.
std::vector<float> voice(double seconds)
{
    std::vector<float> out(static_cast<std::size_t>(48000.0 * seconds));
    const dsp::Design design(48000.0);
    std::array<dsp::Biquad, 3> formants;
    double phase = 0.0;
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        const double t = static_cast<double>(i) / 48000.0;
        if (i % 480 == 0)
        {
            const auto vowel = static_cast<float>(std::sin(2.0 * std::numbers::pi * 1.7 * t));
            formants[0].set(design.peak(550.0f + 180.0f * vowel, 5.0f, 22.0f));
            formants[1].set(design.peak(1500.0f - 400.0f * vowel, 7.0f, 20.0f));
            formants[2].set(design.peak(2600.0f, 8.0f, 16.0f));
        }
        phase += (125.0 + 18.0 * std::sin(2.0 * std::numbers::pi * 0.9 * t)) / 48000.0;
        phase -= std::floor(phase);
        const auto buzz = static_cast<float>(std::exp(-phase * 14.0) - 0.07);
        const auto syllable =
            static_cast<float>(std::pow(std::max(0.0, std::sin(2.0 * std::numbers::pi * 2.2 * t)), 0.4));
        float x = buzz * 0.012f * syllable;
        for (dsp::Biquad& formant : formants)
        {
            x = formant.process(x);
        }
        out[i] = x;
    }
    return out;
}

std::vector<float> run(engine::MicEngine& mic, const std::vector<float>& input)
{
    constexpr std::size_t block = 480;
    std::vector<float> left(input.size() / block * block);
    std::vector<float> right(left.size());
    for (std::size_t at = 0; at < left.size(); at += block)
    {
        mic.process(std::span(input).subspan(at, block), std::span(left).subspan(at, block),
                    std::span(right).subspan(at, block));
    }
    CHECK(left == right);
    return left;
}

void ready(engine::MicEngine& mic)
{
    mic.set(gain, true);
    mic.set(gain, 0, 0.0f);
    mic.setMuted(false);
    mic.prepare(48000.0, 480);
}
} // namespace

TEST_CASE("The noise filter removes steady noise and keeps a voice")
{
    dsp::NoiseFilter filter;
    filter.prepare(48000.0);
    const std::vector<float> hiss = noise(3.0, 0.02f);
    const Stereo quiet = play(filter, hiss, {50, 35});
    const float reduction = decibels(rms(std::span(quiet.left).last(48000)) / rms(std::span(hiss).last(48000)));
    INFO("noise changes by " << reduction << " dB");
    CHECK(reduction < -20.0f);

    filter.prepare(48000.0);
    const std::vector<float> speech = voice(4.0);
    const Stereo clear = play(filter, speech, {50, 35});
    const float change = decibels(rms(std::span(clear.left).last(96000)) / rms(std::span(speech).last(96000)));
    INFO("voice " << decibels(rms(speech)) << " dB changes by " << change << " dB");
    CHECK(change > -6.0f);
    CHECK(change < 2.0f);
}

TEST_CASE("The original voice and the filtered one arrive together")
{
    // Fully natural keeps the original while speaking, so it must come out as it went in, three frames later.
    dsp::NoiseFilter filter;
    filter.prepare(48000.0);
    const std::vector<float> speech = voice(3.0);
    const Stereo out = play(filter, speech, {100, 0});
    float difference = 0.0f;
    for (std::size_t i = 72000; i < 140000; ++i)
    {
        difference = std::max(difference, std::fabs(out.left[i] - speech[i - 1440]));
    }
    CHECK(difference < 1e-5f);
    CHECK(filter.latency() == 1440.0f);
}

TEST_CASE("At other sample rates the noise filter lets the sound through")
{
    dsp::NoiseFilter filter;
    filter.prepare(44100.0);
    const std::vector<float> speech = voice(0.5);
    CHECK(play(filter, speech, {50, 35}).left[20000] == speech[20000]);
    CHECK(filter.latency() == 0.0f);
}

TEST_CASE("The compressor evens out loud and quiet, and leaves quiet sound alone")
{
    const auto level = [](float in, std::vector<float> controls)
    {
        dsp::Compressor compressor;
        compressor.prepare(48000.0);
        const Stereo out = play(compressor, sine(48000.0, 300.0, in, 1.0), controls);
        return decibels(rms(std::span(out.left).last(24000)));
    };
    CHECK(std::fabs(level(0.01f, {-18, 4, 0}) - decibels(0.01f / std::sqrt(2.0f))) < 0.1f);
    const float loud = level(0.8f, {-18, 4, 0}) - level(0.4f, {-18, 4, 0});
    CHECK(loud > 0.8f); // 6 dB louder in, about 1.5 dB louder out
    CHECK(loud < 2.4f);
    CHECK(std::fabs(level(0.01f, {-18, 4, 6}) - level(0.01f, {-18, 4, 0}) - 6.0f) < 0.1f);
}

TEST_CASE("The de-esser turns down hiss and not the voice")
{
    const auto change = [](double hz, float amount)
    {
        dsp::DeEsser deEsser;
        deEsser.prepare(48000.0);
        const std::vector<float> in = sine(48000.0, hz, 0.2f, 0.5);
        const Stereo out = play(deEsser, in, {amount});
        return decibels(rms(std::span(out.left).last(12000)) / rms(std::span(in).last(12000)));
    };
    CHECK(change(8000.0, 6) < -4.0f);
    CHECK(std::fabs(change(400.0, 6)) < 0.3f);
    CHECK(std::fabs(change(8000.0, 0)) < 0.1f);
}

TEST_CASE("The equaliser and low cut change their own part")
{
    const auto change = [](dsp::Effect& effect, double hz, const std::vector<float>& controls)
    {
        effect.prepare(48000.0);
        const std::vector<float> in = sine(48000.0, hz, 0.2f, 0.5);
        const Stereo out = play(effect, in, controls);
        return decibels(rms(std::span(out.left).last(12000)) / rms(std::span(in).last(12000)));
    };
    dsp::Equaliser eq;
    CHECK(std::fabs(change(eq, 60, {12, 0, 0}) - 12.0f) < 1.0f);
    CHECK(std::fabs(change(eq, 900, {0, -12, 0}) + 12.0f) < 0.5f);
    CHECK(std::fabs(change(eq, 14000, {0, 0, 12}) - 12.0f) < 1.0f);
    CHECK(std::fabs(change(eq, 900, {0, 0, 0})) < 0.05f);
    dsp::LowCut lowCut;
    CHECK(change(lowCut, 45, {90}) < -20.0f);
    CHECK(std::fabs(change(lowCut, 400, {90})) < 0.2f);
}

TEST_CASE("The mic is silent when muted, bounded when loud, and recovers from broken input")
{
    engine::MicEngine mic;
    for (const engine::MicPart part : {gain, noiseFilter, lowCut, gate, compressor, equaliser, deEsser, reverb})
    {
        mic.set(part, true);
    }
    ready(mic);
    std::vector<float> speech = voice(2.0);
    speech[30000] = std::numeric_limits<float>::quiet_NaN();
    speech[30001] = std::numeric_limits<float>::infinity();
    const std::vector<float> heard = run(mic, speech);
    CHECK(finite(heard));
    CHECK(rms(std::span<const float>(heard).last(48000)) > 0.5f * rms(voice(2.0)));
    mic.set(gain, 0, 60.0f);
    CHECK(peak(run(mic, speech)) <= dsp::Limiter::ceiling);
    mic.setMuted(true);
    run(mic, noise(0.1, 0.1f));
    CHECK(peak(run(mic, speech)) == 0.0f);
    CHECK(mic.silent());
}

TEST_CASE("Switching mic sections never clicks")
{
    const std::vector<float> note = sine(48000.0, 150.0, 0.2f, 0.3);
    for (const engine::MicPart part : {noiseFilter, lowCut, gate, compressor, equaliser, deEsser, reverb})
    {
        engine::MicEngine mic;
        ready(mic);
        run(mic, note);
        run(mic, note);
        const float before = sharpest(run(mic, note));
        mic.set(part, true);
        const float during = sharpest(run(mic, note));
        run(mic, note);
        const float after = sharpest(run(mic, note));
        INFO("part " << static_cast<int>(part) << ": " << before << ", " << during << ", " << after);
        CHECK(during <= 3.0f * std::max(before, after) + 0.001f);
    }
}
