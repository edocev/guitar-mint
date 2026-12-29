#include "app/audio/Stream.h"

#include "app/audio/SystemBus.h"
#include "dsp/core/Denormals.h"

#include <algorithm>
#include <alsa/asoundlib.h>
#include <array>
#include <chrono>
#include <sys/syscall.h>
#include <system_error>
#include <unistd.h>
#include <utility>

// Chains of ALSA calls that stop at the first error. NOLINTBEGIN(bugprone-assignment-in-if-condition)
namespace rig::app::audio
{
namespace
{
constexpr std::array<std::pair<snd_pcm_format_t, dsp::SampleFormat>, 4> formats{
    {{SND_PCM_FORMAT_S32_LE, dsp::SampleFormat::int32},
     {SND_PCM_FORMAT_S24_3LE, dsp::SampleFormat::int24Packed},
     {SND_PCM_FORMAT_S24_LE, dsp::SampleFormat::int24},
     {SND_PCM_FORMAT_S16_LE, dsp::SampleFormat::int16}}};
constexpr snd_pcm_uframes_t queuedBlocks = 2; // played ahead of time, so one late block is not heard

struct Agreed
{
    dsp::SampleFormat format = dsp::SampleFormat::int32;
    unsigned channels = 0, rate = 0;
    snd_pcm_uframes_t period = 0;
};

int configure(snd_pcm_t* pcm, snd_pcm_hw_params_t* params, unsigned channels, snd_pcm_uframes_t blocks, Agreed& agreed)
{
    int e = snd_pcm_hw_params_any(pcm, params);
    if (e < 0 || (e = snd_pcm_hw_params_set_rate_resample(pcm, params, 0)) < 0 ||
        (e = snd_pcm_hw_params_set_access(pcm, params, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0)
    {
        return e;
    }
    const auto* found = std::ranges::find_if(formats, [&](const auto& f)
                                             { return snd_pcm_hw_params_test_format(pcm, params, f.first) == 0; });
    if (found == formats.end())
    {
        return -EINVAL;
    }
    agreed.format = found->second;
    agreed.channels = channels;
    snd_pcm_uframes_t buffer = 0;
    if ((e = snd_pcm_hw_params_set_format(pcm, params, found->first)) < 0 ||
        (e = snd_pcm_hw_params_set_channels_near(pcm, params, &agreed.channels)) < 0 ||
        (e = snd_pcm_hw_params_set_rate_near(pcm, params, &agreed.rate, nullptr)) < 0 ||
        (e = snd_pcm_hw_params_set_period_size_near(pcm, params, &agreed.period, nullptr)) < 0)
    {
        return e;
    }
    buffer = agreed.period * blocks;
    if ((e = snd_pcm_hw_params_set_buffer_size_near(pcm, params, &buffer)) < 0 ||
        (e = snd_pcm_hw_params(pcm, params)) < 0)
    {
        return e;
    }
    return buffer >= agreed.period * 2 ? 0 : -EINVAL;
}

/// Both directions are started by us, never by the first write.
int startByHand(snd_pcm_t* pcm)
{
    snd_pcm_sw_params_t* params = nullptr;
    int e = snd_pcm_sw_params_malloc(&params);
    if (e < 0)
    {
        return e;
    }
    snd_pcm_uframes_t boundary = 0;
    e = snd_pcm_sw_params_current(pcm, params);
    e = e < 0 ? e : snd_pcm_sw_params_get_boundary(params, &boundary);
    e = e < 0 ? e : snd_pcm_sw_params_set_start_threshold(pcm, params, boundary);
    e = e < 0 ? e : snd_pcm_sw_params(pcm, params);
    snd_pcm_sw_params_free(params);
    return e;
}

int openWhenFree(snd_pcm_t** pcm, const std::string& name, snd_pcm_stream_t direction)
{
    int e = -EBUSY;
    for (int attempt = 0; attempt < 40 && e == -EBUSY; ++attempt) // the sound server may need a moment to let go
    {
        if (attempt > 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        e = snd_pcm_open(pcm, name.c_str(), direction, SND_PCM_NONBLOCK);
    }
    return e;
}

bool gone(int e) noexcept
{
    return e == -ENODEV || e == -EBADFD || e == -ENOENT || e == -ENOTTY;
}
} // namespace

void Stream::Closer::operator()(_snd_pcm* pcm) const noexcept
{
    snd_pcm_close(pcm);
}

Stream::~Stream()
{
    stop();
}

int Stream::open(const StreamSetup& setup)
{
    snd_pcm_t* capture = nullptr;
    snd_pcm_t* playback = nullptr;
    int e = openWhenFree(&capture, setup.capture, SND_PCM_STREAM_CAPTURE);
    in_.pcm.reset(capture);
    if (e < 0)
    {
        return e;
    }
    e = openWhenFree(&playback, setup.playback, SND_PCM_STREAM_PLAYBACK);
    out_.pcm.reset(playback);
    if (e < 0 || (e = snd_pcm_nonblock(capture, 0)) < 0 || (e = snd_pcm_nonblock(playback, 0)) < 0)
    {
        return e;
    }

    snd_pcm_hw_params_t* params = nullptr;
    if ((e = snd_pcm_hw_params_malloc(&params)) < 0)
    {
        return e;
    }
    // Capture has a long buffer: only playback adds delay, and a late start loses nothing.
    Agreed in{.rate = setup.rate, .period = setup.period};
    e = configure(capture, params, setup.input + 1, 8, in);
    Agreed out{.rate = in.rate, .period = in.period};
    e = e < 0 ? e : configure(playback, params, 2, queuedBlocks + 1, out);
    snd_pcm_hw_params_free(params);
    e = e < 0 ? e : in.rate != out.rate || in.period != out.period ? -EINVAL : 0;
    e = e < 0 ? e : startByHand(capture);
    e = e < 0 ? e : startByHand(playback);
    if (e < 0)
    {
        return e;
    }
    in_.format = in.format;
    in_.channels = in.channels;
    in_.bytes.assign(in.period * in.channels * dsp::bytesPer(in.format), std::byte{0});
    out_.format = out.format;
    out_.channels = out.channels;
    out_.bytes.assign(out.period * out.channels * dsp::bytesPer(out.format), std::byte{0});
    input_ = std::min(setup.input, in.channels - 1);
    const auto period = static_cast<unsigned>(in.period);
    format_ = {in.rate, period, in.channels, out.channels, 1000.0 * (1.0 + queuedBlocks) * period / in.rate};
    dry_.assign(period, 0.0f);
    left_.assign(period, 0.0f);
    right_.assign(period, 0.0f);
    return 0;
}

int Stream::start(const StreamSetup& setup, engine::Processor& processor)
{
    stop();
    const int e = open(setup);
    if (e < 0)
    {
        close();
        return e;
    }
    processor.setStopping(false);
    processor.prepare(format_.rate, format_.period);
    processor_ = &processor;
    stop_.store(false);
    error_.store(0);
    dropouts_.store(0);
    threadId_.store(0);
    realtime_ = false;
    running_.store(true);
    try
    {
        thread_ = std::thread([this, &processor] { loop(processor); });
    }
    catch (const std::system_error&) // the system is out of threads
    {
        running_.store(false);
        close();
        return -EAGAIN;
    }
    threadId_.wait(0);
    if (setup.realtime)
    {
        allowRealtime();
        realtime_ = makeRealtime(threadId_.load());
    }
    return 0;
}

void Stream::close()
{
    in_.pcm.reset();
    out_.pcm.reset();
}

void Stream::stop()
{
    if (thread_.joinable())
    {
        processor_->setStopping(true);
        stop_.store(true);
        thread_.join();
        close();
    }
}

int Stream::restart() noexcept
{
    snd_pcm_drop(in_.pcm.get());
    snd_pcm_drop(out_.pcm.get());
    int e = snd_pcm_prepare(in_.pcm.get());
    e = e < 0 ? e : snd_pcm_prepare(out_.pcm.get());
    std::ranges::fill(out_.bytes, std::byte{0});
    for (snd_pcm_uframes_t i = 0; i < queuedBlocks && e >= 0; ++i)
    {
        e = static_cast<int>(snd_pcm_writei(out_.pcm.get(), out_.bytes.data(), format_.period));
    }
    e = e < 0 ? e : snd_pcm_start(in_.pcm.get());
    return e < 0 ? e : snd_pcm_start(out_.pcm.get());
}

int Stream::block(engine::Processor& processor) noexcept
{
    const auto frames = static_cast<snd_pcm_sframes_t>(format_.period);
    const int ready = snd_pcm_wait(in_.pcm.get(), 500);
    if (ready <= 0)
    {
        return ready == 0 ? -EPIPE : ready;
    }
    const snd_pcm_sframes_t got = snd_pcm_readi(in_.pcm.get(), in_.bytes.data(), format_.period);
    if (got != frames)
    {
        return got < 0 ? static_cast<int>(got) : -EPIPE;
    }
    using Clock = std::chrono::steady_clock;
    const Clock::time_point began = Clock::now();
    dsp::readChannel(in_.bytes, in_.format, in_.channels, input_, dry_);
    processor.process(dry_, left_, right_);
    dsp::writeChannel(left_, out_.format, out_.channels, 0, out_.bytes);
    dsp::writeChannel(right_, out_.format, out_.channels, 1, out_.bytes);
    const std::chrono::duration<float> spent = Clock::now() - began;
    const float load = spent.count() * static_cast<float>(format_.rate) / static_cast<float>(format_.period);
    if (load > load_.load(std::memory_order_relaxed))
    {
        load_.store(load, std::memory_order_relaxed);
    }
    const snd_pcm_sframes_t put = snd_pcm_writei(out_.pcm.get(), out_.bytes.data(), format_.period);
    return put == frames ? 0 : put < 0 ? static_cast<int>(put) : -EPIPE;
}

void Stream::loop(engine::Processor& processor) noexcept
{
    const dsp::FlushDenormals guard;
    threadId_.store(static_cast<int>(syscall(SYS_gettid)));
    threadId_.notify_one();
    int e = restart();
    int failuresInARow = 0;
    // Closing throws away what is still queued, so the end of the fade has to be played first.
    for (snd_pcm_uframes_t quiet = 0; e >= 0 && quiet <= queuedBlocks + 1;)
    {
        quiet = stop_.load(std::memory_order_acquire) && processor.silent() ? quiet + 1 : 0;
        e = block(processor);
        failuresInARow = e < 0 ? failuresInARow + 1 : 0;
        if (e < 0 && !gone(e) && failuresInARow < 20)
        {
            dropouts_.fetch_add(1, std::memory_order_relaxed);
            e = restart();
        }
        if (failuresInARow > 0 && stop_.load(std::memory_order_acquire))
        {
            break; // nothing is playing, so nothing can click
        }
    }
    error_.store(e < 0 ? e : 0, std::memory_order_release);
    running_.store(false, std::memory_order_release);
}
} // namespace rig::app::audio
// NOLINTEND(bugprone-assignment-in-if-condition)
