// Plays test notes through every factory preset, prints measurements and, with a folder given, writes WAV files.
#include "Signals.h"
#include "app/Apply.h"
#include "engine/GuitarEngine.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>

using namespace rig;
using namespace rig::test;

namespace
{
void writeWav(const std::string& path, const Stereo& sound, std::uint32_t rate)
{
    std::ofstream file(path, std::ios::binary);
    const auto number = [&file](std::uint32_t value, int bytes)
    {
        for (int i = 0; i < bytes; ++i)
        {
            file.put(static_cast<char>((value >> (8 * i)) & 0xffU));
        }
    };
    const auto size = static_cast<std::uint32_t>(sound.left.size() * 4);
    file << "RIFF";
    number(36 + size, 4);
    file << "WAVEfmt ";
    number(16, 4);
    number(1, 2);
    number(2, 2);
    number(rate, 4);
    number(rate * 4, 4);
    number(4, 2);
    number(16, 2);
    file << "data";
    number(size, 4);
    for (std::size_t i = 0; i < sound.left.size(); ++i)
    {
        for (const float s : {sound.left[i], sound.right[i]})
        {
            number(static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(s * 32767.0f))), 2);
        }
    }
}
} // namespace

int main(int count, char** arguments)
{
    constexpr double rate = 48000.0;
    constexpr std::size_t block = 64;
    const std::vector<float> strings = guitar(rate, 6.4);
    const std::vector<float> bassStrings = bass(rate, 6.4);
    for (const auto* played : {&strings, &bassStrings})
    {
        std::printf("%-18s peak %6.1f dB  rms %6.1f dB\n", played == &strings ? "guitar" : "bass",
                    static_cast<double>(decibels(peak(*played))), static_cast<double>(decibels(rms(*played))));
    }
    app::RigModel model;
    const auto render = [&](const std::string& name)
    {
        const bool low = app::amps()[model.rig().amp].look == app::AmpLook::bass;
        const std::vector<float>& input = low ? bassStrings : strings;
        engine::GuitarEngine engine;
        app::apply(model.rig(), engine.rack());
        engine.setVolume(50.0f);
        engine.setMuted(false);
        engine.prepare(rate, block);
        Stereo out{std::vector<float>(input.size()), std::vector<float>(input.size())};
        double busiest = 0.0;
        double total = 0.0;
        for (std::size_t at = 0; at + block <= input.size(); at += block)
        {
            const auto began = std::chrono::steady_clock::now();
            engine.process(std::span(input).subspan(at, block), std::span(out.left).subspan(at, block),
                           std::span(out.right).subspan(at, block));
            const double spent = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
            busiest = std::max(busiest, spent);
            total += spent;
        }
        double dc = 0.0;
        for (const float s : out.left)
        {
            dc += static_cast<double>(s) / static_cast<double>(out.left.size());
        }
        std::printf(
            "%-18s peak %6.1f dB  rms %6.1f dB  dc %7.5f  cpu %4.1f%% (worst block %4.1f%%)  delay %.2f ms\n",
            name.c_str(), static_cast<double>(decibels(peak(out.left))), static_cast<double>(decibels(rms(out.left))),
            dc, 100.0 * total * rate / static_cast<double>(input.size()),
            100.0 * busiest * rate / static_cast<double>(block), static_cast<double>(engine.latency()) * 1000.0 / rate);
        if (count > 1)
        {
            writeWav(std::string(arguments[1]) + "/" + name + ".wav", out, static_cast<std::uint32_t>(rate));
        }
    };
    for (std::size_t p = 0; p < app::presetCount; ++p)
    {
        model.loadPreset(p);
        render(std::string(app::presetNames()[p]));
    }
    for (std::size_t amp = 0; amp < 4; ++amp)
    {
        for (const app::EffectSpec& spec : app::effects())
        {
            if (model.isOn(spec.id))
            {
                model.toggle(spec.id);
            }
        }
        model.selectAmp(amp);
        model.selectCabinet(amp == 1 ? 1 : amp == 3 ? 2 : 0);
        for (std::size_t c = 0; c < app::ampControlCount; ++c)
        {
            model.setAmpValue(c, app::ampControls()[c].initial);
        }
        render(std::string(app::amps()[amp].name));
    }
    for (const app::EffectSpec& spec : app::effects())
    {
        model.toggle(spec.id);
        if (!model.isOn(spec.id))
        {
            model.toggle(spec.id);
        }
    }
    for (const app::EffectSpec& spec : app::effects())
    {
        model.add(spec.id, app::Side::afterAmp);
        if (!model.isOn(spec.id))
        {
            model.toggle(spec.id);
        }
    }
    render("Everything on");
    return 0;
}
