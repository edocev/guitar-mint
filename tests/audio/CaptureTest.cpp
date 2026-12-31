#include "app/files/Capture.h"
#include "Signals.h"
#include "engine/GuitarEngine.h"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <dlfcn.h>
#include <fstream>
#include <unistd.h>

using namespace rig;
using namespace rig::test;

#if defined(__SANITIZE_ADDRESS__)
#define RIG_COUNTS_MEMORY 0
#else
#define RIG_COUNTS_MEMORY 1
#endif

namespace
{
thread_local bool watching = false;
thread_local int requests = 0;
} // namespace

#if RIG_COUNTS_MEMORY
// Every request for memory in this program passes here, also from the libraries.
extern "C" void* __libc_malloc(std::size_t);       // NOLINT(bugprone-reserved-identifier)
extern "C" void* malloc(std::size_t size) noexcept // NOLINT(misc-definitions-in-headers)
{
    requests += watching ? 1 : 0;
    return __libc_malloc(size);
}
#endif

TEST_CASE("Amp captures of every kind load, make sound and stay finite")
{
    for (const char* name : {"wavenet_a1_standard.nam", "A2.nam", "lstm.nam", "wavenet.nam"})
    {
        INFO(name);
        app::LoadedCapture loaded = app::loadCapture(std::filesystem::path(RIG_NAM_EXAMPLES) / name, 48000.0);
        INFO(loaded.problem);
        REQUIRE(loaded.capture);
        std::vector<float> sound = guitar(48000.0, 0.5);
        for (std::size_t i = 0; i + dsp::tick <= sound.size(); i += dsp::tick)
        {
            loaded.capture->process(std::span(sound).subspan(i, dsp::tick));
        }
        CHECK(finite(sound));
        CHECK(rms(sound) > 0.0001f);
    }
}

TEST_CASE("Files that are not captures are refused with a reason")
{
    const auto folder = std::filesystem::temp_directory_path();
    CHECK_FALSE(app::loadCapture(folder / "does-not-exist.nam", 48000.0).capture);
    const auto file = folder / ("rig-broken-" + std::to_string(getpid()) + ".nam");
    for (
        const char* text :
        {"", "hello", "{}", "[1,2]", R"({"version":"0.5.4","architecture":"WaveNet","config":{},"weights":[1]})",
         R"({"version":"0.5.4","architecture":"WaveNet","config":{"layers":[{}]},"weights":[]})",
         R"({"version":"0.5.4","architecture":"LSTM","config":{"num_layers":"x"},"weights":[1]})",
         R"({"version":"0.5.4","architecture":"LSTM","config":{"num_layers":1,"input_size":1,"hidden_size":3},"weights":[1]})",
         R"({"version":"0.5.4","architecture":"Linear","config":{},"weights":null})"})
    {
        std::ofstream(file) << text;
        const app::LoadedCapture loaded = app::loadCapture(file, 48000.0);
        CHECK_FALSE(loaded.capture);
        CHECK_FALSE(loaded.problem.empty());
    }
    std::filesystem::remove(file);
    const app::LoadedCapture wrongRate = app::loadCapture(std::filesystem::path(RIG_NAM_EXAMPLES) / "A2.nam", 44100.0);
    CHECK_FALSE(wrongRate.capture);
    CHECK(wrongRate.problem.find("48 kHz") != std::string::npos);
}

TEST_CASE("Playing never asks the system for memory")
{
    engine::GuitarEngine engine;
    using enum engine::PedalId;
    constexpr std::array all{gate, wah, drive, fuzz, chorus, phaser, echo, reverb};
    engine.setMuted(false);
    engine.prepare(48000.0, 64);
    const std::vector<float> input = guitar(48000.0, 0.1);
    std::vector<float> left(64);
    std::vector<float> right(64);
    const auto play = [&]
    {
        requests = 0;
        watching = true;
        for (std::size_t at = 0; at + 64 <= input.size(); at += 64)
        {
            engine.process(std::span(input).subspan(at, 64), left, right);
        }
        watching = false;
        return requests;
    };
    for (const engine::PedalId id : all)
    {
        engine.rack().setPedal(id, true);
        CHECK(play() == 0);
    }
    engine.rack().setOrder(std::array{reverb, echo}, std::array{gate, wah, drive, fuzz, chorus, phaser});
    CHECK(play() == 0);
    using enum engine::AmpChoice;
    engine.rack().setAmp(true, bass, engine::CabinetChoice::bass4x10);
    CHECK(play() == 0);
    for (const char* name : {"wavenet_a1_standard.nam", "A2.nam", "lstm.nam"})
    {
        INFO(name);
        engine.rack().give(app::loadCapture(std::filesystem::path(RIG_NAM_EXAMPLES) / name, 48000.0).capture);
        engine.rack().give(std::make_unique<dsp::Impulse>(std::vector<float>(500, 0.1f), 48000.0, 48000.0));
        engine.rack().setAmp(true, capture, engine::CabinetChoice::recording);
        CHECK(play() == 0);
        engine.rack().collect();
        engine.rack().setAmp(true, modern, engine::CabinetChoice::open1x12);
        CHECK(play() == 0);
    }
#if RIG_COUNTS_MEMORY
    watching = true;
    requests = 0;
    const std::vector<float> canary(100); // proves that the counter works
    watching = false;
    CHECK(requests > 0);
    CHECK(canary.size() == 100);
#endif
}
