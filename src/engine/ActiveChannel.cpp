#include "engine/ActiveChannel.h"

namespace rig::engine
{
void ActiveChannel::select(Channel channel) noexcept
{
    channel_.store(channel, std::memory_order_release);
}

Channel ActiveChannel::current() const noexcept RIG_NONBLOCKING
{
    return channel_.load(std::memory_order_acquire);
}
} // namespace rig::engine
