#pragma once

#include "app/audio/Cards.h"
#include "app/audio/MicStream.h"
#include "app/audio/MusicStream.h"
#include "app/audio/SoundServer.h"
#include "app/audio/Stream.h"
#include "app/audio/SystemBus.h"

#include <chrono>
#include <condition_variable>
#include <mutex>

namespace rig::app::audio
{
enum class Mode : std::uint8_t
{
    off,
    guitar, // the card is ours alone, for the shortest delay
    mic     // the card is shared, and calls hear the processed mic
};

/// What the user wants. An empty card means "choose for me".
struct Wish
{
    Mode mode = Mode::off;
    std::string card;
    unsigned input = 0;
    unsigned period = 128;
    unsigned rate = 48000; // guitar only, like the period
    bool hear = false;     // mic only: hear yourself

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
    Mode mode = Mode::off;
    Card card;
    StreamFormat format;
    int dropouts = 0;
    int error = 0;
    bool realtime = false;
    std::vector<Card> cards;
};

/// The microphone to use for calls: on the remembered card, else on a USB interface, else the default one.
[[nodiscard]] const ServerDevice* chooseMic(const std::vector<ServerDevice>& sources, const std::vector<Card>& cards,
                                            const std::string& remembered);

/// Keeps the sound running as wished: borrows the card, starts the stream, and recovers when a card is unplugged.
/// All waiting happens on its own thread, so the window never freezes.
class Session
{
public:
    /// Small files that must survive a crash go to the folder.
    /// With music, other programs are heard together with the guitar. Without it they move to other speakers.
    Session(engine::Processor& guitar, engine::Processor& mic, const std::string& folder,
            engine::Music* music = nullptr);
    ~Session(); // fades out and gives the card back
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    Session(Session&&) = delete;
    Session& operator=(Session&&) = delete;

    void wish(const Wish& wish);
    [[nodiscard]] Status status() const;
    void setHearGain(float gain) noexcept { micStream_.setHearGain(gain); }
    [[nodiscard]] float takeLoad() noexcept { return stream_.takeLoad(); }

private:
    void run();
    void start(const Wish& wish);
    void startGuitar(const Wish& wish, const Card& card);
    void startMic(const Wish& wish, const std::vector<Card>& cards);
    [[nodiscard]] bool running() const noexcept { return stream_.running() || micStream_.running(); }
    void stop();
    void giveSpeakersBack();
    void moveMusic(const Wish& wish, const Card& card);
    void tendMusic();
    void publish(State state, int error = 0);

    engine::Processor& guitar_;
    engine::Processor& mic_;
    Reservation reservation_;
    engine::Music* music_;
    StandInSpeakers speakers_;
    MusicSink musicSink_;
    MusicStream musicStream_;
    std::chrono::steady_clock::time_point musicAgain_{};
    int heldCard_ = -1;
    bool refused_ = false; // the last try to play on the card failed
    Stream stream_;
    VirtualMic virtualMic_;
    MicStream micStream_{virtualMic_};

    mutable std::mutex mutex_; // guards wish_, status_, quit_
    std::condition_variable changed_;
    Wish wish_;
    Status status_;
    bool quit_ = false;
    std::thread thread_;
};
} // namespace rig::app::audio
