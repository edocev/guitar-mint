#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace rig::app::audio
{
/// One playback device or recording device known to PulseAudio or PipeWire.
struct ServerDevice
{
    std::string name;
    std::string description;
    int card = -1;
    bool monitor = false; // records what a playback device plays
    unsigned channels = 1;
    std::string channelMap{};

    friend bool operator==(const ServerDevice&, const ServerDevice&) = default;
};

/// Reads `pactl list sinks` or `pactl list sources`.
[[nodiscard]] std::vector<ServerDevice> parseDevices(std::string_view text);
/// Reads `Default Sink: name` style lines of `pactl info`.
[[nodiscard]] std::string parseInfo(std::string_view text, std::string_view key);

/// Runs a program without a shell and returns what it printed. Empty if it failed or took over 3 seconds.
[[nodiscard]] std::string runProgram(const std::vector<std::string>& command);
std::string pactl(std::vector<std::string> arguments);

/// While we hold a card, other sound plays through another one. Afterwards everything goes back.
/// The old choice is also kept in a file, so that a crash is repaired at the next start.
class StandInSpeakers
{
public:
    using Server = std::function<std::string(std::vector<std::string>)>;
    explicit StandInSpeakers(std::string memoryFile, Server server = pactl);

    void leave(int card); // call once the card is ours
    /// Call after giving the card back, and again now and then while away(). If the card is unplugged, the old choice
    /// is kept for later. If someone chose other speakers meanwhile, their choice stays.
    void comeBack();
    void repairOldCrash(); // call once at the start
    [[nodiscard]] bool away() const noexcept { return !original_.empty(); }

private:
    [[nodiscard]] std::string defaultSink() const;
    void switchSink(const std::string& from, const std::string& to) const;
    void forget();

    std::string file_;
    Server server_;
    std::string original_, standIn_;
    bool settling_ = false; // back already, to be checked once more
};
} // namespace rig::app::audio
