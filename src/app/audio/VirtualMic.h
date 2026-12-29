#pragma once

#include "app/audio/SoundServer.h"

#include <span>

namespace rig::app::audio
{
/// A microphone other programs can choose, fed by us through a pipe. While it exists it is also the default one.
/// Works with PulseAudio, and with PipeWire through its PulseAudio side.
class VirtualMic
{
public:
    using Server = StandInSpeakers::Server;
    static constexpr const char* name = "guitar_and_mic";
    static constexpr const char* description = "Processed mic";

    VirtualMic(std::string memoryFile, std::string pipe, Server server = pactl);
    ~VirtualMic();
    VirtualMic(const VirtualMic&) = delete;
    VirtualMic& operator=(const VirtualMic&) = delete;
    VirtualMic(VirtualMic&&) = delete;
    VirtualMic& operator=(VirtualMic&&) = delete;

    [[nodiscard]] bool open(); // true if it is there, also when it already was
    void close();              // removes it, and gives the default back to the mic that had it
    void repairOldCrash();     // call once at the start
    /// Audio side. Never waits: if nobody reads, the sound is dropped.
    void write(std::span<const float> samples) noexcept;

private:
    [[nodiscard]] std::string defaultSource() const;
    void unload() const;

    std::string file_, pipe_;
    Server server_;
    std::string original_;
    int descriptor_ = -1;
};
} // namespace rig::app::audio
