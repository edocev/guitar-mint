#include "app/audio/SoundServer.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <utility>

namespace rig::app::audio
{
namespace
{
std::vector<std::string_view> lines(std::string_view text)
{
    std::vector<std::string_view> out;
    while (!text.empty())
    {
        const std::size_t end = std::min(text.find('\n'), text.size());
        out.push_back(text.substr(0, end));
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    return out;
}

std::string_view trimmed(std::string_view text)
{
    const std::size_t from = text.find_first_not_of(" \t");
    return from == std::string_view::npos ? std::string_view{} : text.substr(from);
}

/// The value if the line is `key: value` or `key = "value"`.
bool valueOf(std::string_view line, std::string_view start, std::string& value)
{
    if (!line.starts_with(start))
    {
        return false;
    }
    line.remove_prefix(start.size());
    if (line.size() >= 2 && line.front() == '"' && line.back() == '"')
    {
        line = line.substr(1, line.size() - 2);
    }
    value = line;
    return true;
}
} // namespace

namespace
{
/// Real speakers on another card. Screens over HDMI are often listed but silent, so they come last.
const ServerDevice* bestOther(const std::vector<ServerDevice>& sinks, int card)
{
    const ServerDevice* best = nullptr;
    const auto screen = [](const ServerDevice& d)
    {
        return d.name.find("hdmi") != std::string::npos || d.description.find("HDMI") != std::string::npos ||
               d.description.find("DisplayPort") != std::string::npos;
    };
    for (const ServerDevice& sink : sinks)
    {
        if (sink.card >= 0 && sink.card != card && (best == nullptr || (screen(*best) && !screen(sink))))
        {
            best = &sink;
        }
    }
    return best;
}
} // namespace

std::vector<ServerDevice> parseDevices(std::string_view text)
{
    std::vector<ServerDevice> devices;
    for (const std::string_view raw : lines(text))
    {
        const std::string_view line = trimmed(raw);
        std::string value;
        if (valueOf(line, "Name: ", value))
        {
            devices.push_back({value, value, -1, value.ends_with(".monitor"), 1, {}});
        }
        else if (!devices.empty() && valueOf(line, "Description: ", value))
        {
            devices.back().description = value;
        }
        else if (!devices.empty() && valueOf(line, "Channel Map: ", value))
        {
            devices.back().channelMap = value; // "front-left,front-right"
            devices.back().channels = 1 + static_cast<unsigned>(std::ranges::count(value, ','));
        }
        else if (!devices.empty() && valueOf(line, "Mute: ", value))
        {
            devices.back().muted = value == "yes";
        }
        else if (!devices.empty() && valueOf(line, "Volume: ", value)) // "front-left: 42588 /  65% / ..."
        {
            const std::size_t at = std::min(value.find(": "), value.size());
            unsigned volume = 0;
            const char* end = value.data() + value.size();
            if (at < value.size() && std::from_chars(value.data() + at + 2, end, volume).ec == std::errc())
            {
                devices.back().volume = volume;
            }
        }
        else if (!devices.empty() && valueOf(line, "Flags: ", value))
        {
            devices.back().hardwareVolume = value.find("HW_VOLUME_CTRL") != std::string::npos;
        }
        else if (!devices.empty() && valueOf(line, "alsa.card = ", value))
        {
            devices.back().card = !value.empty() && value.size() < 4 &&
                                          std::ranges::all_of(
                                              value, [](char c) { return c >= '0' && c <= '9'; })
                                      ? std::stoi(value)
                                      : -1;
        }
    }
    return devices;
}

std::string parseInfo(std::string_view text, std::string_view key)
{
    const std::string start = std::string(key) + ": ";
    std::string value;
    for (const std::string_view line : lines(text))
    {
        if (valueOf(line, start, value))
        {
            return value;
        }
    }
    return {};
}

std::string runProgram(const std::vector<std::string>& command)
{
    using Clock = std::chrono::steady_clock;
    std::array<int, 2> ends{};
    if (command.empty() || pipe2(ends.data(), O_CLOEXEC) != 0)
    {
        return {};
    }
    std::vector<std::string> copy = command;
    std::vector<char*> arguments;
    arguments.reserve(copy.size() + 1);
    for (std::string& part : copy)
    {
        arguments.push_back(part.data());
    }
    arguments.push_back(nullptr);
    std::vector<char*> environment;
    std::string english = "LC_ALL=C"; // pactl translates its labels
    for (char* const* entry = environ; *entry != nullptr; ++entry)
    {
        if (!std::string_view(*entry).starts_with("LC_ALL="))
        {
            environment.push_back(*entry);
        }
    }
    environment.push_back(english.data());
    environment.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, ends[1], STDOUT_FILENO);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    pid_t child = 0;
    const int failed = posix_spawnp(&child, arguments.front(), &actions, nullptr, arguments.data(), environment.data());
    posix_spawn_file_actions_destroy(&actions);
    close(ends[1]);
    std::string output;
    bool complete = false;
    const Clock::time_point deadline = Clock::now() + std::chrono::seconds(3);
    while (failed == 0 && !complete)
    {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        pollfd waiting{ends[0], POLLIN, 0};
        const int ready = left <= 0 ? 0 : poll(&waiting, 1, static_cast<int>(left));
        if (ready < 0 && errno == EINTR)
        {
            continue;
        }
        if (ready <= 0)
        {
            break;
        }
        std::array<char, 4096> buffer{};
        const ssize_t got = read(ends[0], buffer.data(), buffer.size());
        if (got > 0)
        {
            output.append(buffer.data(), static_cast<std::size_t>(got));
        }
        else if (got == 0 || errno != EINTR)
        {
            complete = got == 0;
            break;
        }
    }
    close(ends[0]);
    if (failed != 0)
    {
        return {};
    }
    if (!complete)
    {
        kill(child, SIGKILL);
    }
    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR)
    {
    }
    return complete && WIFEXITED(status) && WEXITSTATUS(status) == 0 ? output : std::string{};
}

std::string pactl(std::vector<std::string> arguments)
{
    arguments.insert(arguments.begin(), "pactl");
    return runProgram(arguments);
}

StandInSpeakers::StandInSpeakers(std::string memoryFile, Server server)
    : file_(std::move(memoryFile)), server_(std::move(server))
{
}

std::string StandInSpeakers::defaultSink() const
{
    return parseInfo(server_({"info"}), "Default Sink");
}

/// Sends new sound to the given playback device, and moves what is playing now.
void StandInSpeakers::switchSink(const std::string& from, const std::string& to) const
{
    server_({"set-default-sink", to});
    movePlaying(from, to);
}

void StandInSpeakers::movePlaying(const std::string& from, const std::string& to) const
{
    const auto idsWhere = [this](const char* kind, const std::string& secondColumn)
    {
        std::vector<std::string> ids;
        const std::string table = server_({"list", "short", kind});
        for (const std::string_view line : lines(table))
        {
            const std::size_t tab = line.find('\t');
            if (tab != std::string_view::npos && line.substr(tab + 1).starts_with(secondColumn + "\t"))
            {
                ids.emplace_back(line.substr(0, tab));
            }
        }
        return ids;
    };
    for (const std::string& sink : idsWhere("sinks", from))
    {
        for (const std::string& playing : idsWhere("sink-inputs", sink))
        {
            server_({"move-sink-input", playing, to});
        }
    }
}

void StandInSpeakers::forget()
{
    std::error_code ignored;
    std::filesystem::remove(file_, ignored);
    original_.clear();
    standIn_.clear();
    settling_ = false;
}

void StandInSpeakers::leave(int card)
{
    if (settling_)
    {
        forget();
    }
    const std::string current = defaultSink();
    const std::vector<ServerDevice> sinks = parseDevices(server_({"list", "sinks"}));
    const auto now = std::ranges::find(sinks, current, &ServerDevice::name);
    if (away() || now == sinks.end() || now->card != card)
    {
        return; // sound already goes somewhere else
    }
    const ServerDevice* best = bestOther(sinks, card);
    if (best != nullptr && adopt(current, best->name))
    {
        switchSink(original_, standIn_);
    }
}

/// Remembers, also in the file. False if a crash could not be repaired: then it is better not to switch at all.
bool StandInSpeakers::adopt(const std::string& original, const std::string& standIn)
{
    std::error_code ignored;
    std::filesystem::create_directories(std::filesystem::path(file_).parent_path(), ignored);
    std::ofstream memory(file_);
    memory << original << '\n' << standIn << '\n';
    memory.close();
    if (!memory)
    {
        return false;
    }
    original_ = original;
    standIn_ = standIn;
    settling_ = false;
    return true;
}

void StandInSpeakers::gather(int card, const std::string& ours)
{
    const std::string current = defaultSink();
    const std::vector<ServerDevice> sinks = parseDevices(server_({"list", "sinks"}));
    const auto now = std::ranges::find(sinks, current, &ServerDevice::name);
    if (now != sinks.end() && now->card == card)
    {
        if (adopt(current, ours))
        {
            switchSink(current, ours);
        }
    }
    else if (away() && current == standIn_ && standIn_ != ours && adopt(original_, ours)) // plugged in again
    {
        switchSink(current, ours);
    }
    for (const ServerDevice& sink : sinks)
    {
        if (sink.card == card)
        {
            movePlaying(sink.name, ours); // it would freeze there
        }
    }
}

void StandInSpeakers::leaveOurs(const std::string& ours)
{
    comeBack();
    comeBack(); // the server sometimes changes its mind once
    if (defaultSink() != ours)
    {
        return;
    }
    const std::vector<ServerDevice> sinks = parseDevices(server_({"list", "sinks"}));
    const ServerDevice* best = bestOther(sinks, -1);
    if (best != nullptr && (original_.empty() || adopt(original_, best->name)))
    {
        switchSink(ours, best->name);
    }
}

void StandInSpeakers::comeBack()
{
    for (int attempt = 0; attempt < 20 && away(); ++attempt) // the server may need a moment to pick the card up
    {
        const std::string current = defaultSink();
        if (!current.empty() && current != standIn_)
        {
            if (current == original_ && !settling_)
            {
                settling_ = true; // the server sometimes changes its mind once
                return;
            }
            forget();
            return;
        }
        const std::vector<ServerDevice> sinks = parseDevices(server_({"list", "sinks"}));
        if (std::ranges::find(sinks, original_, &ServerDevice::name) == sinks.end())
        {
            return; // unplugged, or no server right now
        }
        switchSink(standIn_, original_);
        if (defaultSink() != original_)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

void StandInSpeakers::repairOldCrash()
{
    std::ifstream in(file_);
    if (std::getline(in, original_) && std::getline(in, standIn_) && !original_.empty() && !standIn_.empty())
    {
        comeBack();
        return;
    }
    original_.clear();
    standIn_.clear();
}

MusicSink::MusicSink(std::string memoryFile, StandInSpeakers::Server server)
    : file_(std::move(memoryFile)), server_(std::move(server))
{
}

bool MusicSink::open(int card)
{
    const std::vector<ServerDevice> sinks = parseDevices(server_({"list", "sinks"}));
    const auto own = std::ranges::find(sinks, card, &ServerDevice::card);
    if (own != sinks.end())
    {
        cardSink_ = own->name; // else it may just be missing after the server restarted, as we hold the card
    }
    if (std::ranges::find(sinks, name, &ServerDevice::name) != sinks.end())
    {
        return true;
    }
    std::error_code ignored;
    std::filesystem::create_directories(std::filesystem::path(file_).parent_path(), ignored);
    if (!(std::ofstream(file_) << name << '\n' << std::flush))
    {
        return false; // it could not be cleared away after a crash
    }
    const std::string module =
        server_({"load-module", "module-null-sink", std::string("sink_name=") + name, "rate=48000", "channels=2",
                 "channel_map=stereo", std::string("sink_properties=\"device.description='") + description + "'\""});
    if (module.empty())
    {
        std::filesystem::remove(file_, ignored);
        return false;
    }
    if (own != sinks.end())
    {
        server_(
            {"set-sink-volume", name, std::to_string(own->hardwareVolume ? 65536U : std::min(own->volume, 65536U))});
        server_({"set-sink-mute", name, own->muted ? "1" : "0"});
    }
    return true;
}

void MusicSink::close()
{
    std::error_code ignored;
    if (!std::filesystem::exists(file_, ignored) || parseInfo(server_({"info"}), "Default Sink").empty())
    {
        return; // not ours to remove, or no server right now
    }
    const std::string modules = server_({"list", "short", "modules"});
    for (const std::string_view line : lines(modules))
    {
        if (line.find(std::string("sink_name=") + name) != std::string_view::npos)
        {
            server_({"unload-module", std::string(line.substr(0, line.find('\t')))});
        }
    }
    cardSink_.clear();
    std::filesystem::remove(file_, ignored);
}
} // namespace rig::app::audio
