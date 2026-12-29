#include "app/audio/VirtualMic.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <utility>
#include <vector>

namespace rig::app::audio
{
VirtualMic::VirtualMic(std::string memoryFile, std::string pipe, Server server)
    : file_(std::move(memoryFile)), pipe_(std::move(pipe)), server_(std::move(server))
{
}

VirtualMic::~VirtualMic()
{
    close();
}

std::string VirtualMic::defaultSource() const
{
    return parseInfo(server_({"info"}), "Default Source");
}

void VirtualMic::unload() const
{
    const std::string modules = server_({"list", "short", "modules"});
    std::size_t from = 0;
    while (from < modules.size())
    {
        const std::size_t end = std::min(modules.find('\n', from), modules.size());
        const std::string line = modules.substr(from, end - from);
        if (line.find(std::string("source_name=") + name) != std::string::npos)
        {
            server_({"unload-module", line.substr(0, line.find('\t'))});
        }
        from = end + 1;
    }
}

bool VirtualMic::open()
{
    if (descriptor_ >= 0)
    {
        if (server_({"list", "short", "modules"}).find(std::string("source_name=") + name) != std::string::npos)
        {
            return true;
        }
        ::close(descriptor_); // the sound server was restarted, and our mic went with it
        descriptor_ = -1;
    }
    lost_.store(false);
    unload();
    std::error_code ignored;
    if (!std::filesystem::exists(file_, ignored)) // else the mic to give back is known, from before the trouble
    {
        original_ = defaultSource();
        if (original_ == name || original_.ends_with(".monitor"))
        {
            original_.clear();
        }
    }
    std::filesystem::create_directories(std::filesystem::path(file_).parent_path(), ignored);
    std::ofstream(file_) << original_ << '\n';
    std::filesystem::remove(pipe_, ignored);
    const std::string module = server_({"load-module", "module-pipe-source", std::string("source_name=") + name,
                                        "file=" + pipe_, "format=s16le", "rate=48000", "channels=1", "channel_map=mono",
                                        std::string("source_properties=\"device.description='") + description + "'\""});
    descriptor_ = module.empty() ? -1 : ::open(pipe_.c_str(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (descriptor_ < 0)
    {
        close();
        return false;
    }
    std::signal(SIGPIPE, SIG_IGN);          // the sound server may go away while we write
    fcntl(descriptor_, F_SETPIPE_SZ, 4096); // 43 ms at most between us and the call
    server_({"set-default-source", name});
    return true;
}

void VirtualMic::close()
{
    std::error_code ignored;
    if (descriptor_ >= 0)
    {
        ::close(descriptor_);
        descriptor_ = -1;
    }
    else if (!std::filesystem::exists(file_, ignored))
    {
        return;
    }
    const std::string current = defaultSource();
    if (current.empty())
    {
        return; // no server right now: the file stays, for the next start
    }
    if (current == name && !original_.empty()) // a mic chosen by hand meanwhile stays
    {
        server_({"set-default-source", original_});
    }
    unload();
    std::filesystem::remove(pipe_, ignored);
    std::filesystem::remove(file_, ignored);
    original_.clear();
}

bool VirtualMic::inUse(const Server& server)
{
    // "15 guitar_and_mic module..." and then "outputs: number, source number, ..."
    const auto lines = [&server](const char* what)
    {
        std::istringstream all(server({"list", "short", what}));
        std::vector<std::array<std::string, 2>> rows;
        for (std::string line; std::getline(all, line);)
        {
            std::istringstream row(line);
            rows.emplace_back();
            row >> rows.back()[0] >> rows.back()[1];
        }
        return rows;
    };
    const auto sources = lines("sources");
    const auto ours = std::ranges::find_if(sources, [](const auto& row) { return row[1] == name; });
    return ours != sources.end() &&
           std::ranges::any_of(lines("source-outputs"), [&](const auto& row) { return row[1] == (*ours)[0]; });
}

void VirtualMic::repairOldCrash()
{
    std::ifstream in(file_);
    if (std::getline(in, original_))
    {
        in.close();
        close();
    }
}

void VirtualMic::write(std::span<const float> samples) noexcept
{
    std::array<std::int16_t, 480> block{};
    while (descriptor_ >= 0 && !samples.empty())
    {
        const std::size_t count = std::min(samples.size(), block.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            block[i] = static_cast<std::int16_t>(std::lround(std::clamp(samples[i], -1.0f, 1.0f) * 32767.0f));
        }
        if (::write(descriptor_, block.data(), count * sizeof(std::int16_t)) < 0)
        {
            lost_.store(errno == EPIPE, std::memory_order_relaxed); // else it is full, as no program listens
            return;
        }
        samples = samples.subspan(count);
    }
}
} // namespace rig::app::audio
