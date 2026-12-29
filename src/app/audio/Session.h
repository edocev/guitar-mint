#pragma once

#include "app/audio/Cards.h"
#include "app/audio/SoundServer.h"
#include "app/audio/Stream.h"
#include "app/audio/SystemBus.h"

#include <condition_variable>
#include <mutex>

namespace rig::app::audio
{
/// What the user wants. An empty card means "choose for me".
struct Wish
{
    bool on = false;
    std::string card;
    unsigned input = 0;
    unsigned period = 128;
    unsigned rate = 48000;

    friend bool operator==(const Wish&, const Wish&) = default;
};

enum class State : std::uint8_t
{
    off,
    starting,
    running,
    noCard, // waits for it and starts by itself
    busy,   // another program holds it; tries again by itself
    failed  // the card refused; tries again by itself
};

struct Status
{
    State state = State::off;
    Card card;
    StreamFormat format;
    int dropouts = 0;
    int error = 0;
    bool realtime = false;
    std::vector<Card> cards;
};

/// Keeps the sound running as wished: borrows the card, starts the stream, and recovers when a card is unplugged.
/// All waiting happens on its own thread, so the window never freezes.
class Session
{
public:
    Session(engine::Processor& processor, std::string memoryFile);
    ~Session(); // fades out and gives the card back
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    Session(Session&&) = delete;
    Session& operator=(Session&&) = delete;

    void wish(const Wish& wish);
    [[nodiscard]] Status status() const;
    [[nodiscard]] float takeLoad() noexcept { return stream_.takeLoad(); }

private:
    void run();
    void start(const Wish& wish);
    void stop();
    void publish(State state, int error = 0);

    engine::Processor& processor_;
    Reservation reservation_;
    StandInSpeakers speakers_;
    Stream stream_;

    mutable std::mutex mutex_; // guards wish_, status_, quit_
    std::condition_variable changed_;
    Wish wish_;
    Status status_;
    bool quit_ = false;
    std::thread thread_;
};
} // namespace rig::app::audio
