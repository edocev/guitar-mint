#pragma once

#include <pulse/thread-mainloop.h>

namespace rig::app::audio
{
/// The sound server's thread stands still while one of these lives.
class PulseHold
{
public:
    explicit PulseHold(pa_threaded_mainloop* loop) : loop_(loop) { pa_threaded_mainloop_lock(loop_); }
    ~PulseHold() { pa_threaded_mainloop_unlock(loop_); }
    PulseHold(const PulseHold&) = delete;
    PulseHold& operator=(const PulseHold&) = delete;
    PulseHold(PulseHold&&) = delete;
    PulseHold& operator=(PulseHold&&) = delete;

private:
    pa_threaded_mainloop* loop_;
};
} // namespace rig::app::audio
