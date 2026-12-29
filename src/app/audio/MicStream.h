#pragma once

#include "app/audio/SoundServer.h"
#include "app/audio/VirtualMic.h"
#include "engine/Processor.h"

#include <array>
#include <atomic>
#include <vector>

struct pa_context;
struct pa_stream;
struct pa_threaded_mainloop;

namespace rig::app::audio
{
/// Records a mic through the desktop's sound server, so that calls keep working, runs the processor, and sends the
/// result to the virtual mic and, if wanted, to the headphones. Calls do not need the low delay of guitar mode.
class MicStream
{
public:
    explicit MicStream(VirtualMic& mic) : virtualMic_(mic) {}
    ~MicStream();
    MicStream(const MicStream&) = delete;
    MicStream& operator=(const MicStream&) = delete;
    MicStream(MicStream&&) = delete;
    MicStream& operator=(MicStream&&) = delete;

    [[nodiscard]] bool start(const ServerDevice& source, unsigned input, bool hear, engine::Processor& processor);
    void stop();
    void setHearGain(float gain) noexcept { hearGain_.store(gain, std::memory_order_relaxed); }
    [[nodiscard]] bool recording() const noexcept { return recording_.load(std::memory_order_acquire); }
    [[nodiscard]] bool running() const noexcept { return running_.load(std::memory_order_acquire); }

private:
    static constexpr std::size_t block = 480; // 10 ms, what the noise filter works in
    static void contextChanged(pa_context* context, void* self);
    static void streamChanged(pa_stream* stream, void* self);
    static void arrived(pa_stream* stream, std::size_t bytes, void* self);
    void take(std::span<const float> samples);
    void finishBlock();
    [[nodiscard]] bool connect();

    VirtualMic& virtualMic_;
    engine::Processor* processor_ = nullptr;
    pa_threaded_mainloop* loop_ = nullptr;
    pa_context* context_ = nullptr;
    pa_stream* record_ = nullptr;
    pa_stream* play_ = nullptr;
    ServerDevice source_;
    unsigned input_ = 0;
    bool hear_ = false;
    std::atomic<float> hearGain_{0.0f};
    float heardGain_ = 0.0f;
    std::atomic<bool> running_{false};
    std::atomic<bool> recording_{false}; // sound has arrived
    std::array<float, block> in_{}, left_{}, right_{};
    std::size_t filled_ = 0;
};
} // namespace rig::app::audio
