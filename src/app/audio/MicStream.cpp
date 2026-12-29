#include "app/audio/MicStream.h"

#include "dsp/core/Denormals.h"

#include <algorithm>
#include <chrono>
#include <pulse/pulseaudio.h>
#include <thread>

namespace rig::app::audio
{
namespace
{
constexpr std::uint32_t rate = 48000;
constexpr auto automatic = static_cast<std::uint32_t>(-1);

/// The sound server's thread stands still while one of these lives.
class Hold
{
public:
    explicit Hold(pa_threaded_mainloop* loop) : loop_(loop) { pa_threaded_mainloop_lock(loop_); }
    ~Hold() { pa_threaded_mainloop_unlock(loop_); }
    Hold(const Hold&) = delete;
    Hold& operator=(const Hold&) = delete;
    Hold(Hold&&) = delete;
    Hold& operator=(Hold&&) = delete;

private:
    pa_threaded_mainloop* loop_;
};
} // namespace

MicStream::~MicStream()
{
    stop();
}

bool MicStream::start(const ServerDevice& source, unsigned input, bool hear, engine::Processor& processor)
{
    stop();
    source_ = source;
    input_ = std::min(input, std::max(1U, source.channels) - 1);
    hear_ = hear;
    processor_ = &processor;
    filled_ = 0;
    recording_.store(false);
    processor.setStopping(false);
    processor.prepare(rate, block);

    loop_ = pa_threaded_mainloop_new();
    context_ = pa_context_new(pa_threaded_mainloop_get_api(loop_), "Guitar and Mic");
    pa_context_set_state_callback(context_, contextChanged, this);
    running_.store(true);
    if (pa_context_connect(context_, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0 ||
        pa_threaded_mainloop_start(loop_) < 0)
    {
        stop();
        return false;
    }
    return true; // whether it really runs shows a moment later, in running()
}

void MicStream::stop()
{
    if (loop_ == nullptr)
    {
        return;
    }
    if (running_.load())
    {
        processor_->setStopping(true);
        for (int i = 0; i < 20 && running_.load() && !processor_->silent(); ++i)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    running_.store(false);
    {
        const Hold hold(loop_);
        for (pa_stream** stream : {&record_, &play_})
        {
            if (*stream != nullptr)
            {
                pa_stream_set_state_callback(*stream, nullptr, nullptr);
                pa_stream_set_read_callback(*stream, nullptr, nullptr);
                pa_stream_disconnect(*stream);
                pa_stream_unref(*stream);
                *stream = nullptr;
            }
        }
        pa_context_set_state_callback(context_, nullptr, nullptr);
        pa_context_disconnect(context_);
        pa_context_unref(context_);
        context_ = nullptr;
    }
    pa_threaded_mainloop_stop(loop_);
    pa_threaded_mainloop_free(loop_);
    loop_ = nullptr;
}

bool MicStream::connect()
{
    // All of the card's inputs, in its own order, so that the server does not mix them together.
    const pa_sample_spec spec{PA_SAMPLE_FLOAT32NE, rate, static_cast<std::uint8_t>(std::max(1U, source_.channels))};
    pa_channel_map map;
    const bool known =
        pa_channel_map_parse(&map, source_.channelMap.c_str()) != nullptr && map.channels == spec.channels;
    record_ = pa_stream_new(context_, "Mic", &spec, known ? &map : nullptr);
    if (record_ == nullptr)
    {
        return false;
    }
    pa_stream_set_state_callback(record_, streamChanged, this);
    pa_stream_set_read_callback(record_, arrived, this);
    const pa_buffer_attr recordSize{automatic, automatic, automatic, automatic,
                                    static_cast<std::uint32_t>(block * sizeof(float) * spec.channels)};
    if (pa_stream_connect_record(record_, source_.name.c_str(), &recordSize,
                                 static_cast<pa_stream_flags_t>(PA_STREAM_DONT_MOVE | PA_STREAM_ADJUST_LATENCY)) < 0)
    {
        return false;
    }
    if (hear_)
    {
        const pa_sample_spec mono{PA_SAMPLE_FLOAT32NE, rate, 1};
        play_ = pa_stream_new(context_, "Hear myself", &mono, nullptr);
        const pa_buffer_attr playSize{automatic, static_cast<std::uint32_t>(3 * block * sizeof(float)), automatic,
                                      automatic, automatic};
        if (play_ != nullptr)
        {
            pa_stream_connect_playback(play_, nullptr, &playSize,
                                       // never moves from headphones to the speakers, where it would howl
                                       static_cast<pa_stream_flags_t>(PA_STREAM_DONT_MOVE | PA_STREAM_ADJUST_LATENCY),
                                       nullptr, nullptr);
        }
    }
    return true;
}

void MicStream::contextChanged(pa_context* context, void* self)
{
    auto& stream = *static_cast<MicStream*>(self);
    const pa_context_state_t state = pa_context_get_state(context);
    if (state == PA_CONTEXT_FAILED || state == PA_CONTEXT_TERMINATED ||
        (state == PA_CONTEXT_READY && !stream.connect()))
    {
        stream.running_.store(false, std::memory_order_release);
    }
}

void MicStream::streamChanged(pa_stream* stream, void* self)
{
    const pa_stream_state_t state = pa_stream_get_state(stream);
    if (state == PA_STREAM_FAILED || state == PA_STREAM_TERMINATED) // unplugged, or the server went away
    {
        static_cast<MicStream*>(self)->running_.store(false, std::memory_order_release);
    }
}

void MicStream::arrived(pa_stream* stream, std::size_t /*bytes*/, void* self)
{
    auto& me = *static_cast<MicStream*>(self);
    const dsp::FlushDenormals guard;
    while (pa_stream_readable_size(stream) > 0)
    {
        const void* data = nullptr;
        std::size_t bytes = 0;
        if (pa_stream_peek(stream, &data, &bytes) < 0 || bytes == 0)
        {
            return;
        }
        if (data != nullptr) // null is a gap in the recording
        {
            me.recording_.store(true, std::memory_order_release);
            me.take({static_cast<const float*>(data), bytes / sizeof(float)});
        }
        pa_stream_drop(stream);
    }
}

void MicStream::take(std::span<const float> samples)
{
    const std::size_t channels = std::max(1U, source_.channels);
    for (std::size_t i = input_; i < samples.size(); i += channels)
    {
        in_[filled_] = samples[i];
        if (++filled_ == block)
        {
            filled_ = 0;
            finishBlock();
        }
    }
}

void MicStream::finishBlock()
{
    processor_->process(in_, left_, right_);
    virtualMic_.write(left_);
    // Only for one's own ears. Glides over one block, and can only turn the limited sound down.
    const float gain = std::clamp(hearGain_.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float step = (gain - heardGain_) / static_cast<float>(block);
    for (float& sample : left_)
    {
        heardGain_ += step;
        sample *= heardGain_;
    }
    heardGain_ = gain;
    if (play_ != nullptr && pa_stream_get_state(play_) == PA_STREAM_READY &&
        pa_stream_writable_size(play_) != static_cast<std::size_t>(-1) &&
        pa_stream_writable_size(play_) >= sizeof(left_)) // skipping a block keeps the delay short
    {
        pa_stream_write(play_, left_.data(), sizeof(left_), nullptr, 0, PA_SEEK_RELATIVE);
    }
}
} // namespace rig::app::audio
