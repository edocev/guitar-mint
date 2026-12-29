#pragma once

#include "dsp/core/Realtime.h"

#include <atomic>
#include <cstdint>

namespace rig::engine
{
enum class Channel : std::uint8_t
{
    guitar,
    mic
};

/// Which channel is live. The UI thread selects, the audio thread reads. Never both channels at once.
class ActiveChannel
{
public:
    void select(Channel channel) noexcept;
    [[nodiscard]] Channel current() const noexcept RIG_NONBLOCKING;

private:
    std::atomic<Channel> channel_{Channel::mic};
    static_assert(std::atomic<Channel>::is_always_lock_free);
};
} // namespace rig::engine
