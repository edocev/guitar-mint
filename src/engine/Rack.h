#pragma once

#include "dsp/amp/Amp.h"
#include "dsp/amp/Cabinet.h"
#include "dsp/amp/Capture.h"
#include "dsp/core/Ramp.h"
#include "dsp/effects/Effect.h"
#include "engine/Handover.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace rig::engine
{
enum class PedalId : std::uint8_t // same order as the app's catalogue
{
    gate,
    wah,
    drive,
    fuzz,
    chorus,
    phaser,
    echo,
    reverb
};
inline constexpr std::size_t pedalCount = 8;
inline constexpr std::size_t ampControls = 5;

enum class AmpChoice : std::uint8_t
{
    british,
    american,
    modern,
    capture // without a loaded file the signal passes unchanged
};
enum class CabinetChoice : std::uint8_t
{
    closed4x12,
    open1x12,
    recording
};

/// The pedalboard: pedals before the amp, the amp with its cabinet, pedals after it.
/// Setters are for the message thread. Every change is smoothed or faded, so nothing clicks.
class Rack
{
public:
    Rack();

    void prepare(double sampleRate);
    /// Works in place on at most `tick` samples; only the last block before a stop may be shorter.
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING;

    void setPedal(PedalId pedal, bool on) noexcept;
    void setPedal(PedalId pedal, std::size_t control, float value) noexcept;
    void setAmp(bool on, AmpChoice amp, CabinetChoice cabinet) noexcept;
    void setAmp(std::size_t control, float value) noexcept;
    /// Pedals not named are off the board.
    void setOrder(std::span<const PedalId> before, std::span<const PedalId> after) noexcept;
    void give(std::unique_ptr<dsp::Capture> capture) { capture_.give(std::move(capture)); }
    void give(std::unique_ptr<dsp::Impulse> impulse) { impulse_.give(std::move(impulse)); }
    void collect();

    /// Delay added by what is switched on now.
    [[nodiscard]] float latency() const noexcept { return latency_.load(std::memory_order_relaxed); }

private:
    static constexpr std::size_t mostControls = ampControls;
    struct Slot
    {
        std::unique_ptr<dsp::Effect> effect;
        std::size_t controls = 0;
        std::atomic<bool> on{false};
        std::array<std::atomic<float>, mostControls> target{};
        std::array<float, mostControls> value{};
        dsp::Ramp mix;
        bool running = false;
    };
    /// The amp, a cabinet, and which of them is in use.
    class AmpWithCabinet;

    void run(Slot& slot, std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING;
    void rearrange() noexcept RIG_NONBLOCKING;

    static constexpr std::uint64_t ampSlot = pedalCount;
    static constexpr std::uint64_t nothing = 15;

    double rate_ = 48000.0;
    float smoothing_ = 1.0f;
    std::array<Slot, pedalCount + 1> slots_;
    std::atomic<std::uint64_t> wantedOrder_{0}; // four bits for each place in the chain
    std::atomic<std::uint32_t> wantedAmp_{0};
    std::uint64_t order_ = 0;
    std::uint32_t ampChoice_ = 0;
    dsp::Ramp duck_; // closes for a moment while the chain is rebuilt
    Handover<dsp::Capture> capture_;
    Handover<dsp::Impulse> impulse_;
    AmpWithCabinet* amp_ = nullptr;
    std::atomic<float> latency_{0.0f};
};
} // namespace rig::engine
