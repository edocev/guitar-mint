#include "app/audio/MusicStream.h"

#include "app/audio/PulseHold.h"

#include <chrono>
#include <pulse/ext-stream-restore.h>
#include <pulse/pulseaudio.h>
#include <thread>
#include <utility>

namespace rig::app::audio
{
MusicStream::~MusicStream()
{
    stop();
}

void MusicStream::start(std::string ours, std::string cardSink, unsigned rate, engine::Music& music)
{
    stop();
    ours_ = std::move(ours);
    cardSink_ = std::move(cardSink);
    rate_ = rate;
    music_ = &music;
    news_.store(false);
    sending_ = 0;
    loop_ = pa_threaded_mainloop_new();
    context_ = pa_context_new(pa_threaded_mainloop_get_api(loop_), "Guitar Mint");
    pa_context_set_state_callback(context_, contextChanged, this);
    running_.store(true);
    if (pa_context_connect(context_, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0 ||
        pa_threaded_mainloop_start(loop_) < 0)
    {
        stop();
    }
}

void MusicStream::stop()
{
    if (loop_ == nullptr)
    {
        return;
    }
    if (running_.load() && !cardSink_.empty())
    {
        {
            const PulseHold hold(loop_);
            if (pa_context_get_state(context_) == PA_CONTEXT_READY)
            {
                sendPrograms(ours_, cardSink_);
            }
        }
        for (int i = 0; i < 60; ++i) // it answers within milliseconds, if at all
        {
            {
                const PulseHold hold(loop_);
                if (sending_ <= 0)
                {
                    break;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    running_.store(false);
    {
        const PulseHold hold(loop_);
        if (record_ != nullptr)
        {
            pa_stream_set_state_callback(record_, nullptr, nullptr);
            pa_stream_set_read_callback(record_, nullptr, nullptr);
            pa_stream_disconnect(record_);
            pa_stream_unref(record_);
            record_ = nullptr;
        }
        pa_context_set_state_callback(context_, nullptr, nullptr);
        pa_context_set_subscribe_callback(context_, nullptr, nullptr);
        pa_context_disconnect(context_);
        pa_context_unref(context_);
        context_ = nullptr;
    }
    pa_threaded_mainloop_stop(loop_);
    pa_threaded_mainloop_free(loop_);
    loop_ = nullptr;
}

bool MusicStream::connect()
{
    const auto done = [](pa_operation* operation)
    {
        if (operation != nullptr)
        {
            pa_operation_unref(operation);
        }
    };
    pa_context_set_subscribe_callback(
        context_,
        [](pa_context*, pa_subscription_event_type_t, std::uint32_t, void* self)
        {
            auto& me = *static_cast<MusicStream*>(self);
            if (me.record_ != nullptr && pa_stream_get_state(me.record_) == PA_STREAM_READY)
            {
                me.news_.store(true, std::memory_order_release);
            }
        },
        this);
    // The library's flags are made to be combined. NOLINTBEGIN(clang-analyzer-optin.core.EnumCastOutOfRange)
    constexpr auto programs =
        static_cast<pa_subscription_mask_t>(PA_SUBSCRIPTION_MASK_SINK_INPUT | PA_SUBSCRIPTION_MASK_SERVER);
    // NOLINTEND(clang-analyzer-optin.core.EnumCastOutOfRange)
    done(pa_context_subscribe(context_, programs, nullptr, nullptr));

    const pa_sample_spec spec{PA_SAMPLE_FLOAT32NE, rate_, 2};
    record_ = pa_stream_new(context_, "Music", &spec, nullptr);
    if (record_ == nullptr)
    {
        return false;
    }
    pa_stream_set_state_callback(record_, streamChanged, this);
    pa_stream_set_read_callback(record_, arrived, this);
    constexpr auto automatic = static_cast<std::uint32_t>(-1);
    const pa_buffer_attr size{automatic, automatic, automatic, automatic,
                              static_cast<std::uint32_t>(sizeof(float) * 2 * (rate_ / 100))}; // 10 ms
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    constexpr auto stay = static_cast<pa_stream_flags_t>(PA_STREAM_DONT_MOVE | PA_STREAM_ADJUST_LATENCY);
    return pa_stream_connect_record(record_, (ours_ + ".monitor").c_str(), &size, stay) >= 0;
}

/// Changes where the sound server remembers programs to play, for all that are remembered at `from`. What plays now is
/// moved by StandInSpeakers.
void MusicStream::sendPrograms(const std::string& from, const std::string& to)
{
    from_ = from;
    to_ = to;
    pa_operation* operation = pa_ext_stream_restore_read(context_, remembered, this);
    if (operation != nullptr)
    {
        ++sending_;
        pa_operation_unref(operation);
    }
}

void MusicStream::remembered(pa_context* context, const pa_ext_stream_restore_info* info, int end, void* self)
{
    auto& me = *static_cast<MusicStream*>(self);
    if (end != 0) // the last one, or a server that does not remember
    {
        --me.sending_;
        return;
    }
    if (info == nullptr || info->device == nullptr || me.from_ != info->device)
    {
        return;
    }
    pa_ext_stream_restore_info changed = *info;
    changed.device = me.to_.c_str();
    if (pa_operation* operation = pa_ext_stream_restore_write(
            context, PA_UPDATE_REPLACE, &changed, 1, 0,
            [](pa_context*, int, void* that) { --static_cast<MusicStream*>(that)->sending_; }, self))
    {
        ++me.sending_;
        pa_operation_unref(operation);
    }
}

void MusicStream::contextChanged(pa_context* context, void* self)
{
    auto& me = *static_cast<MusicStream*>(self);
    const pa_context_state_t state = pa_context_get_state(context);
    if (state == PA_CONTEXT_FAILED || state == PA_CONTEXT_TERMINATED || (state == PA_CONTEXT_READY && !me.connect()))
    {
        me.running_.store(false, std::memory_order_release);
    }
}

void MusicStream::streamChanged(pa_stream* stream, void* self)
{
    auto& me = *static_cast<MusicStream*>(self);
    const pa_stream_state_t state = pa_stream_get_state(stream);
    if (state == PA_STREAM_FAILED || state == PA_STREAM_TERMINATED) // someone removed our output
    {
        me.running_.store(false, std::memory_order_release);
    }
    else if (state == PA_STREAM_READY)
    {
        // A new output first plays two seconds of silence in one go. Pausing it for a moment skips that.
        const auto go = [&me](int pause, pa_context_success_cb_t then)
        {
            if (pa_operation* operation =
                    pa_context_suspend_sink_by_name(me.context_, me.ours_.c_str(), pause, then, &me))
            {
                pa_operation_unref(operation);
            }
        };
        go(1, nullptr);
        go(0,
           [](pa_context*, int, void* that)
           {
               auto& music = *static_cast<MusicStream*>(that);
               if (!music.cardSink_.empty())
               {
                   music.sendPrograms(music.cardSink_, music.ours_);
               }
               music.news_.store(true, std::memory_order_release); // now programs may come
           });
    }
}

void MusicStream::arrived(pa_stream* stream, std::size_t /*bytes*/, void* self)
{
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
            static_cast<MusicStream*>(self)->music_->push({static_cast<const float*>(data), bytes / sizeof(float)});
        }
        pa_stream_drop(stream);
    }
}
} // namespace rig::app::audio
