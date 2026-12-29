#pragma once

#include <memory>
#include <string>

namespace rig::app::audio
{
/// Asks the desktop's sound server to let go of a card, and holds it until release() or the end of the process.
/// Protocol: org.freedesktop.ReserveDevice1, known by PulseAudio and PipeWire. Not for the audio thread.
class Reservation
{
public:
    Reservation();
    ~Reservation();
    Reservation(const Reservation&) = delete;
    Reservation& operator=(const Reservation&) = delete;
    Reservation(Reservation&&) = delete;
    Reservation& operator=(Reservation&&) = delete;

    /// False if another program refuses to let go. True without a message bus: then nothing can hold it for us.
    [[nodiscard]] bool take(int card);
    void release();
    void answer(); // call now and then, so that programs asking us get a reply

private:
    struct Bus;
    std::unique_ptr<Bus> bus_;
    std::string name_;
};

/// Raises one of our threads above normal programs through RealtimeKit. False if the system does not allow it.
[[nodiscard]] bool makeRealtime(int threadId);
/// RealtimeKit's condition: a runaway realtime thread is stopped by the system instead of freezing the computer.
void allowRealtime();
} // namespace rig::app::audio
