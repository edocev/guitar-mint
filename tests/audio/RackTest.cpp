#include "Signals.h"
#include "engine/GuitarEngine.h"

#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <functional>
#include <limits>
#include <thread>

using namespace rig;
using namespace rig::test;
using engine::PedalId;
using enum engine::PedalId;

namespace
{
constexpr std::array all{gate, wah, drive, fuzz, chorus, phaser, echo, reverb};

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

void ready(engine::GuitarEngine& engine, std::size_t block, double rate = 48000.0)
{
    engine.setVolume(50.0f);
    engine.setMuted(false);
    engine.prepare(rate, block);
}

void everythingOn(engine::Rack& rack)
{
    for (const PedalId id : all)
    {
        rack.setPedal(id, true);
    }
    rack.setOrder(std::array{gate, wah, drive, fuzz}, std::array{chorus, phaser, echo, reverb});
    rack.setAmp(true, engine::AmpChoice::british, engine::CabinetChoice::closed4x12);
}
} // namespace

TEST_CASE("The whole board sounds the same at every block size")
{
    const std::vector<float> input = guitar(48000.0, 0.8);
    const bool bassAmp = GENERATE(false, true);
    const auto play = [&input, bassAmp](std::size_t block)
    {
        engine::GuitarEngine engine;
        everythingOn(engine.rack());
        if (bassAmp)
        {
            engine.rack().setAmp(true, engine::AmpChoice::bass, engine::CabinetChoice::bass4x10);
        }
        ready(engine, block);
        return run(engine, input, block).left;
    };
    const std::vector<float> whole = play(64);
    CHECK(play(16) == whole);
    CHECK(play(512) == whole);
    const std::vector<float> odd = play(17);
    CHECK(play(1) == odd);
    CHECK(play(500) == odd);
    // Blocks that are not whole ticks only add one tick of delay.
    float difference = 0.0f;
    for (std::size_t i = 9600; i < whole.size(); ++i)
    {
        difference = std::max(difference, std::fabs(odd[i] - whole[i - dsp::tick]));
    }
    CHECK(difference < 0.02f); // the 20 ms fade-in starts 16 samples apart
}

TEST_CASE("Switching pedals, moving knobs, amps and the order never clicks")
{
    // On a slow, pure note a click stands out in the bend of the waveform.
    const std::vector<float> note = sine(48000.0, 110.0, 0.12f, 0.25);
    struct Change
    {
        const char* name;
        std::function<void(engine::Rack&)> before, now;
        float allowed; // times the sharpest bend of the steady sounds before and after
    };
    std::vector<Change> changes;
    for (const PedalId id : all)
    {
        changes.push_back({"pedal on", [](engine::Rack&) {}, [id](engine::Rack& r) { r.setPedal(id, true); }, 2.5f});
        changes.push_back({"pedal off", [id](engine::Rack& r) { r.setPedal(id, true); },
                           [id](engine::Rack& r) { r.setPedal(id, false); }, 2.5f});
        for (std::size_t c = 0; c < 3; ++c)
        {
            const float top = id == echo && c == 0                       ? 1200.0f
                              : id == gate && c == 1                     ? 500.0f
                              : c == 0 && (id == chorus || id == phaser) ? 6.0f
                                                                         : 9.0f;
            changes.push_back({"knob", [id](engine::Rack& r) { r.setPedal(id, true); },
                               [id, c, top](engine::Rack& r) { r.setPedal(id, c, top); }, 2.5f});
        }
    }
    using enum engine::AmpChoice;
    using enum engine::CabinetChoice;
    const auto british4x12 = [](engine::Rack& r) { r.setAmp(true, british, closed4x12); };
    changes.push_back({"amp on", [](engine::Rack&) {}, british4x12, 2.5f});
    changes.push_back({"amp type", british4x12, [](engine::Rack& r) { r.setAmp(true, modern, closed4x12); }, 2.5f});
    changes.push_back({"cabinet", british4x12, [](engine::Rack& r) { r.setAmp(true, british, open1x12); }, 2.5f});
    changes.push_back({"amp gain", british4x12, [](engine::Rack& r) { r.setAmp(0, 10.0f); }, 2.5f});
    const auto bassAmp = [](engine::Rack& r) { r.setAmp(true, bass, bass4x10); };
    changes.push_back({"to the bass amp", british4x12, bassAmp, 2.5f});
    changes.push_back({"from the bass amp", bassAmp, british4x12, 2.5f});
    for (std::size_t c = 0; c < engine::ampControls; ++c)
    {
        const float top = c >= 8 ? 1.0f : 10.0f; // growl and bite are switches
        changes.push_back({"bass amp up", bassAmp, [c, top](engine::Rack& r) { r.setAmp(c, top); }, 2.5f});
        const auto turnedUp = [bassAmp, c, top](engine::Rack& r)
        {
            bassAmp(r);
            r.setAmp(c, top);
        };
        changes.push_back({"bass amp down", turnedUp, [c](engine::Rack& r) { r.setAmp(c, 0.0f); }, 2.5f});
    }
    changes.push_back({"order", [](engine::Rack& r) { everythingOn(r); },
                       [](engine::Rack& r) { r.setOrder(std::array{reverb, drive}, std::array{gate}); }, 2.5f});

    for (std::size_t n = 0; n < changes.size(); ++n)
    {
        const Change& change = changes[n];
        engine::GuitarEngine engine;
        engine.rack().setOrder(std::array{gate, wah, drive, fuzz}, std::array{chorus, phaser, echo, reverb});
        change.before(engine.rack());
        ready(engine, 64);
        run(engine, note, 64);
        run(engine, note, 64);
        const float before = sharpest(run(engine, note, 64).left);
        change.now(engine.rack());
        const float during = sharpest(run(engine, note, 64).left);
        run(engine, note, 64);
        run(engine, note, 64);
        const float after = sharpest(run(engine, note, 64).left);
        INFO(change.name << " #" << n << ": before " << before << ", during " << during << ", after " << after);
        CHECK(during <= change.allowed * std::max(before, after) + 0.001f);
    }
}

TEST_CASE("Pedals that are off change nothing")
{
    engine::GuitarEngine engine;
    engine.rack().setOrder(all, {});
    ready(engine, 64);
    const std::vector<float> input = guitar(48000.0, 0.5);
    const std::vector<float> out = run(engine, input, 64).left;
    float difference = 0.0f;
    for (std::size_t i = 4800; i < out.size(); ++i)
    {
        difference = std::max(difference, std::fabs(out[i] - input[i]));
    }
    CHECK(difference < 1e-6f);
    CHECK(engine.latency() == 0.0f);
}

TEST_CASE("The board recovers from broken input and stays below the ceiling")
{
    const bool bassAmp = GENERATE(false, true);
    for (const double rate : {44100.0, 48000.0, 96000.0, 192000.0})
    {
        engine::GuitarEngine engine;
        everythingOn(engine.rack());
        if (bassAmp)
        {
            engine.rack().setAmp(true, engine::AmpChoice::bass, engine::CabinetChoice::bass4x10);
        }
        for (const PedalId id : all)
        {
            for (std::size_t c = 0; c < 3; ++c)
            {
                engine.rack().setPedal(id, c, 10.0f);
            }
        }
        engine.rack().setPedal(drive, 0, std::numeric_limits<float>::quiet_NaN());
        ready(engine, 64, rate);
        engine.setVolume(100.0f);
        std::vector<float> input = guitar(rate, 0.4);
        input[5000] = std::numeric_limits<float>::quiet_NaN();
        input[5001] = std::numeric_limits<float>::infinity();
        input[5002] = 1e30f;
        const Stereo out = run(engine, input, 64);
        CHECK(finite(out.left));
        CHECK(finite(out.right));
        CHECK(peak(out.left) <= dsp::Limiter::ceiling);
        CHECK(rms(std::span(out.left).last(4800)) > 0.001f); // still playing
    }
}

TEST_CASE("Loaded amps and cabinets are swapped while playing, and memory is returned")
{
    struct Counting final : dsp::Capture
    {
        explicit Counting(std::atomic<int>& alive) : alive_(alive) { ++alive_; }
        ~Counting() override { --alive_; }
        void process(std::span<float> samples) noexcept override
        {
            for (float& s : samples)
            {
                s *= 0.5f;
            }
        }
        [[nodiscard]] double rate() const noexcept override { return 48000.0; }
        std::atomic<int>& alive_;
        Counting(const Counting&) = delete;
        Counting& operator=(const Counting&) = delete;
        Counting(Counting&&) = delete;
        Counting& operator=(Counting&&) = delete;
    };
    std::atomic<int> alive{0};
    {
        engine::GuitarEngine engine;
        engine.rack().setAmp(true, engine::AmpChoice::capture, engine::CabinetChoice::recording);
        ready(engine, 64);
        std::atomic<bool> go{true};
        std::thread audio(
            [&]
            {
                const std::vector<float> input(6400, 0.1f);
                while (go.load())
                {
                    run(engine, input, 64);
                }
            });
        for (int i = 0; i < 200; ++i)
        {
            engine.rack().give(std::make_unique<Counting>(alive));
            engine.rack().give(std::make_unique<dsp::Impulse>(std::vector<float>(64, 0.1f), 48000.0, 48000.0));
            std::this_thread::sleep_for(std::chrono::microseconds(500));
            engine.rack().collect();
            CHECK(alive.load() <= 3);
        }
        go.store(false);
        audio.join();
    }
    CHECK(alive.load() == 0);
}

TEST_CASE("Changing the amp or the order leaves no click in the echo")
{
    const std::vector<float> note = sine(48000.0, 110.0, 0.12f, 1.0);
    using enum engine::AmpChoice;
    using enum engine::CabinetChoice;
    const std::vector<std::function<void(engine::Rack&)>> changes{
        [](engine::Rack& r) { r.setAmp(true, modern, closed4x12); },
        [](engine::Rack& r) { r.setAmp(true, british, open1x12); },
        [](engine::Rack& r) { r.setOrder(std::array{drive, gate}, std::array{echo, reverb}); }};
    for (std::size_t n = 0; n < changes.size(); ++n)
    {
        engine::GuitarEngine engine;
        engine.rack().setAmp(true, british, closed4x12);
        engine.rack().setOrder(std::array{gate, drive}, std::array{echo, reverb});
        for (const PedalId id : {drive, echo, reverb})
        {
            engine.rack().setPedal(id, true);
        }
        engine.rack().setPedal(echo, 2, 10.0f);
        ready(engine, 64);
        run(engine, note, 64);
        const float before = sharpest(run(engine, note, 64).left);
        changes[n](engine.rack());
        const float during = sharpest(run(engine, note, 64).left); // the first two repeats fall in here
        run(engine, note, 64);
        run(engine, note, 64);
        run(engine, note, 64);
        const float after = sharpest(run(engine, note, 64).left);
        INFO("#" << n << ": before " << before << ", during " << during << ", after " << after);
        CHECK(during <= 1.6f * std::max(before, after) + 0.0005f);
    }
}

TEST_CASE("A pedal put back on the board does not play old sound")
{
    engine::GuitarEngine engine;
    engine.rack().setOrder({}, std::array{echo});
    engine.rack().setPedal(echo, true);
    ready(engine, 64);
    run(engine, guitar(48000.0, 0.5), 64);
    engine.rack().setOrder({}, {});
    const std::vector<float> silence(9600, 0.0f);
    run(engine, silence, 64);
    engine.rack().setOrder({}, std::array{echo});
    CHECK(peak(run(engine, std::vector<float>(48000, 0.0f), 64).left) == 0.0f);
}

TEST_CASE("A board with every place taken, and pedals named twice, still ends")
{
    engine::GuitarEngine engine;
    engine.rack().setOrder(all, all);
    ready(engine, 64);
    CHECK(finite(run(engine, guitar(48000.0, 0.1), 64).left));
}

TEST_CASE("A recording made for another sample rate is not played")
{
    engine::GuitarEngine engine;
    engine.rack().setAmp(true, engine::AmpChoice::american, engine::CabinetChoice::recording);
    engine.rack().give(std::make_unique<dsp::Impulse>(std::vector<float>(64, 0.1f), 48000.0, 48000.0));
    ready(engine, 64, 96000.0);
    const float raw = rms(run(engine, guitar(96000.0, 0.5), 64).left);
    engine.rack().give(std::make_unique<dsp::Impulse>(std::vector<float>{0.0f}, 48000.0, 96000.0));
    run(engine, guitar(96000.0, 0.5), 64);
    CHECK(raw > 0.01f);                                               // the wrong one is left out
    CHECK(rms(run(engine, guitar(96000.0, 0.5), 64).left) < 0.0001f); // the right one is used: here, silence
}
