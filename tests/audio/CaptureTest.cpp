#include "app/files/Capture.h"
#include "Signals.h"
#include "engine/GuitarEngine.h"

#include <NAM/get_dsp.h>
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <dlfcn.h>
#include <fstream>
#include <random>
#include <unistd.h>

using namespace rig;
using namespace rig::test;

#if defined(__SANITIZE_ADDRESS__)
#define RIG_COUNTS_MEMORY 0
#elif defined(__has_feature)
#if __has_feature(realtime_sanitizer) // watches memory requests itself
#define RIG_COUNTS_MEMORY 0
#else
#define RIG_COUNTS_MEMORY 1
#endif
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

namespace
{
nlohmann::json example(const char* name)
{
    std::ifstream in(std::filesystem::path(RIG_NAM_EXAMPLES) / name);
    return nlohmann::json::parse(in);
}

/// Loads it, and plays it if it was accepted.
bool plays(const std::string& text)
{
    const auto file = std::filesystem::temp_directory_path() / ("rig-odd-" + std::to_string(getpid()) + ".nam");
    std::ofstream(file) << text;
    const app::LoadedCapture loaded = app::loadCapture(file, 48000.0);
    std::filesystem::remove(file);
    std::array<float, dsp::tick> sound{};
    for (int i = 0; loaded.capture != nullptr && i < 20; ++i)
    {
        sound.fill(0.1f);
        loaded.capture->process(sound);
    }
    return loaded.capture != nullptr;
}
} // namespace

TEST_CASE("Captures made to attack the player are refused")
{
    const nlohmann::json good = example("wavenet.nam");
    REQUIRE(plays(good.dump()));
    const auto refused = [&good](const char* where, const nlohmann::json& value)
    {
        nlohmann::json bad = good;
        bad[nlohmann::json::json_pointer(where)] = value;
        INFO(where << " = " << value.dump());
        CHECK_FALSE(plays(bad.dump()));
    };
    for (const nlohmann::json& size : std::vector<nlohmann::json>{-7, 0, 2147483647, -2147483648LL, 4294967297LL,
                                                                  18446744073709551615ULL, 1e30, "1", nullptr})
    {
        refused("/config/layers/0/dilations/0", size);
        for (const char* key : {"channels", "kernel_size", "head_size", "input_size", "condition_size", "groups_input",
                                "groups_input_mixin", "bottleneck"})
        {
            refused((std::string("/config/layers/0/") + key).c_str(), size);
        }
    }
    refused("/config/layers/0/dilations", nlohmann::json::array());
    refused("/config/layers/0/head1x1", {{"active", true}, {"out_channels", 3}, {"groups", 0}});
    refused("/config/layers/0/activation", {{"type", "PReLU"}, {"negative_slopes", {0.1}}});
    refused("/config/condition_dsp", good);
    refused("/config/head", {{"channels", 1}});
    refused("/version", std::string(100000, '1'));
    refused("/architecture", "ConvNet");
    refused("/architecture", "Sequential");

    // Each of these got past an earlier version of the check.
    CHECK_FALSE(
        plays(R"({"version":"0.5.0","architecture":"WaveNet","weights":[0,0,0,0,0,0,0,0],"config":{"head_scale":1,
"layers":[{"input_size":1,"condition_size":1,"channels":1,"head_size":1,"head_bias":false,"kernel_size":1,"dilations":[1],
"activation":"ReLU","slimmable":{"active":false,"method":"slice_channels_uniform"}}],"model":{"head_scale":1,"layers":[
{"input_size":1,"condition_size":1,"channels":4096,"head_size":1,"head_bias":false,"kernel_size":1,"dilations":[1],
"activation":"ReLU","slimmable":{"method":"slice_channels_uniform"}}]}}})"));
    CHECK_FALSE(plays(R"({"version":"0.5.0","architecture":"SlimmableContainer","weights":[],"config":{"submodels":[
{"max_value":1,"model":{"version":"0.5.0","architecture":"LSTM","sample_rate":4e9,"config":{"num_layers":1,"input_size":1,
"hidden_size":1},"weights":[0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}}]}})"));
    nlohmann::json slow{{"version", "0.5.0"}, {"architecture", "WaveNet"}, {"config", {{"head_scale", 1}}}};
    slow["weights"] = std::vector<float>(4097);
    slow["config"]["layers"] = nlohmann::json::array();
    for (int i = 0; i < 16; ++i)
    {
        slow["config"]["layers"].push_back({{"input_size", 1},
                                            {"condition_size", 1},
                                            {"channels", 1},
                                            {"head_size", 1},
                                            {"head_bias", false},
                                            {"kernel_size", 123},
                                            {"dilations", {65536, 65536}},
                                            {"activation", "ReLU"}});
    }
    CHECK_FALSE(plays(slow.dump()));

    nlohmann::json shorter = good;
    shorter["weights"].erase(0);
    CHECK_FALSE(plays(shorter.dump()));
    nlohmann::json nested = example("slimmable_container.nam");
    REQUIRE(plays(nested.dump()));
    nested["config"]["submodels"][0]["model"]["config"]["hidden_size"] = 300;
    CHECK_FALSE(plays(nested.dump()));
    CHECK_FALSE(plays(std::string(1000000, '[')));
    CHECK_FALSE(plays(R"({"metadata":)" + std::string(100000, '[') + std::string(100000, ']') + "}"));
}

TEST_CASE("Captures with random damage never do harm")
{
    std::mt19937 random(11);
    const auto pick = [&random](std::size_t below) { return static_cast<std::size_t>(random()) % below; };
    const std::vector<nlohmann::json> odd{-1,
                                          0,
                                          1,
                                          2,
                                          3,
                                          5,
                                          16,
                                          100000,
                                          -2147483648LL,
                                          0.5,
                                          "none",
                                          "gated",
                                          "Tanh",
                                          true,
                                          false,
                                          nullptr,
                                          nlohmann::json::array(),
                                          nlohmann::json::object()};
    const char* more = std::getenv("RIG_FUZZ_ROUNDS"); // NOLINT(concurrency-mt-unsafe): nobody changes it
    const int rounds = more != nullptr ? std::stoi(more) : 150;
    int accepted = 0;
    for (const char* name : {"wavenet.nam", "lstm.nam", "slimmable_container.nam", "A2.nam",
                             "wavenet_a2_feature_test.nam", "slimmable_wavenet.nam"})
    {
        const nlohmann::json good = example(name);
        std::vector<std::string> places;
        const nlohmann::json flat = good.flatten();
        for (const auto& [place, value] : flat.items())
        {
            if (place.find("weights") == std::string::npos && place.find("metadata") == std::string::npos)
            {
                places.push_back(place);
            }
        }
        for (int round = 0; round < rounds; ++round)
        {
            nlohmann::json bad = good;
            for (std::size_t i = 0; i <= pick(2); ++i)
            {
                bad[nlohmann::json::json_pointer(places[pick(places.size())])] = odd[pick(odd.size())];
            }
            accepted += plays(bad.dump()) ? 1 : 0;
        }
    }
    CHECK(accepted > 0); // some damage does not matter, and then it still plays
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
