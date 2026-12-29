#pragma once

#include "dsp/core/SampleFormat.h"
#include "engine/Processor.h"

#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

struct _snd_pcm; // NOLINT(bugprone-reserved-identifier): ALSA's own name for snd_pcm_t

namespace rig::app::audio
{
struct StreamSetup
{
    std::string capture; // ALSA names, "hw:1,0"
    std::string playback;
    unsigned input = 0; // which input channel to listen to
    unsigned rate = 48000;
    unsigned period = 128; // samples per block
    bool realtime = true;
};

/// What the hardware agreed to.
struct StreamFormat
{
    unsigned rate = 0;
    unsigned period = 0;
    unsigned inputs = 0;
    unsigned outputs = 0;
    double delayMs = 0.0; // blocks and buffers in this computer; converters add a little more
};

/// Reads one input, runs the processor and plays the result, on its own thread straight to the sound card.
class Stream
{
public:
    Stream() = default;
    ~Stream();
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;
    Stream(Stream&&) = delete;
    Stream& operator=(Stream&&) = delete;

    /// Opens the card and starts. Returns 0 or an ALSA error (negative).
    [[nodiscard]] int start(const StreamSetup& setup, engine::Processor& processor);
    /// Fades out, then closes the card.
    void stop();

    [[nodiscard]] bool running() const noexcept { return running_.load(std::memory_order_acquire); }
    [[nodiscard]] int error() const noexcept { return error_.load(std::memory_order_acquire); }
    [[nodiscard]] int dropouts() const noexcept { return dropouts_.load(std::memory_order_relaxed); }
    /// The busiest block since the last call, as a part of the time available. Above 1 there is a dropout.
    float takeLoad() noexcept { return load_.exchange(0.0f, std::memory_order_relaxed); }
    [[nodiscard]] bool realtime() const noexcept { return realtime_; }
    [[nodiscard]] const StreamFormat& format() const noexcept { return format_; }

private:
    struct Closer
    {
        void operator()(_snd_pcm* pcm) const noexcept;
    };
    using Pcm = std::unique_ptr<_snd_pcm, Closer>;
    struct Side
    {
        Pcm pcm;
        dsp::SampleFormat format = dsp::SampleFormat::int32;
        unsigned channels = 0;
        std::vector<std::byte> bytes;
    };

    [[nodiscard]] int open(const StreamSetup& setup);
    void close();
    [[nodiscard]] int restart() noexcept;
    [[nodiscard]] int block(engine::Processor& processor) noexcept;
    void loop(engine::Processor& processor) noexcept;

    Side in_, out_;
    unsigned input_ = 0;
    StreamFormat format_;
    std::vector<float> dry_, left_, right_;
    std::thread thread_;
    std::atomic<bool> running_{false}, stop_{false};
    std::atomic<int> error_{0}, dropouts_{0}, threadId_{0};
    std::atomic<float> load_{0.0f};
    bool realtime_ = false;
    engine::Processor* processor_ = nullptr;
};
} // namespace rig::app::audio
