#include "app/SingleInstance.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>

namespace rig::app
{
namespace
{
template <typename Call> int with(const std::string& name, Call call)
{
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    // The empty first byte stays: such names live in the kernel and not on the disk.
    const std::size_t length = std::min(name.size(), sizeof(address.sun_path) - 1);
    std::copy_n(name.begin(), length, std::begin(address.sun_path) + 1);
    return call(reinterpret_cast<const sockaddr*>(&address), // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
                static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + 1 + length));
}
} // namespace

SingleInstance::SingleInstance(const std::string& name, const std::string& lockFile)
    : address_(name + "-" + std::to_string(getuid())),
      socket_(socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)),
      lock_(open(lockFile.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600))
{
    first_ = lock_ < 0 || flock(lock_, LOCK_EX | LOCK_NB) == 0 || errno != EWOULDBLOCK;
    if (socket_ >= 0 && first_)
    {
        with(address_, [this](const sockaddr* to, socklen_t size) { return bind(socket_, to, size); });
    }
}

SingleInstance::~SingleInstance()
{
    for (const int descriptor : {socket_, lock_})
    {
        if (descriptor >= 0)
        {
            close(descriptor);
        }
    }
}

void SingleInstance::askToShow() const noexcept
{
    with(address_, [this](const sockaddr* to, socklen_t size)
         { return static_cast<int>(sendto(socket_, "show", 4, 0, to, size)); });
}

bool SingleInstance::asked() const noexcept
{
    std::array<char, 16> message{};
    bool any = false;
    for (int i = 0; i < 16 && recv(socket_, message.data(), message.size(), 0) > 0; ++i)
    {
        any = true;
    }
    return any;
}
} // namespace rig::app
