#include "app/audio/Session.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <unistd.h>
#include <utility>

namespace rig::app::audio
{
using namespace std::chrono_literals;

namespace
{
std::string pipePath(const std::string& fallback)
{
    const char* folder = std::getenv("XDG_RUNTIME_DIR"); // NOLINT(concurrency-mt-unsafe): nobody changes it
    // Never in /tmp, where other people on this computer could put something in its place.
    return (folder != nullptr ? std::string(folder) : fallback) + "/guitar-mint-" + std::to_string(getuid());
}
} // namespace

const ServerDevice* chooseMic(const std::vector<ServerDevice>& sources, const std::vector<Card>& cards,
                              const std::string& remembered)
{
    const auto on = [&sources](const Card* card) -> const ServerDevice*
    {
        const auto found = std::ranges::find_if(sources, [card](const ServerDevice& s)
                                                { return card != nullptr && !s.monitor && s.card == card->number; });
        return found == sources.end() ? nullptr : &*found;
    };
    const Card* card = chooseCard(cards, remembered);
    if (!remembered.empty())
    {
        return on(card);
    }
    if (const ServerDevice* mic = card != nullptr && card->usb ? on(card) : nullptr)
    {
        return mic;
    }
    const auto any = std::ranges::find_if(sources, [](const ServerDevice& s) { return !s.monitor && s.card >= 0; });
    return any == sources.end() ? nullptr : &*any;
}

Session::Session(engine::Processor& guitar, engine::Processor& mic, const std::string& folder, engine::Music* music)
    : guitar_(guitar), mic_(mic), music_(music), speakers_(folder + "/speakers-to-restore"),
      musicSink_(folder + "/music-to-remove"), virtualMic_(folder + "/mic-to-restore", pipePath(folder))
{
    thread_ = std::thread([this] { run(); });
}

Session::~Session()
{
    {
        const std::lock_guard lock(mutex_);
        quit_ = true;
    }
    changed_.notify_one();
    thread_.join();
}

void Session::wish(const Wish& wish)
{
    {
        const std::lock_guard lock(mutex_);
        wish_ = wish;
    }
    changed_.notify_one();
}

Status Session::status() const
{
    const std::lock_guard lock(mutex_);
    return status_;
}

void Session::publish(State state, int error)
{
    const std::lock_guard lock(mutex_);
    status_.state = state;
    status_.error = error;
    if (status_.mode == Mode::guitar)
    {
        status_.dropouts = stream_.dropouts();
        status_.realtime = stream_.realtime();
        status_.format = stream_.format();
    }
}

void Session::run()
{
    using Clock = std::chrono::steady_clock;
    speakers_.repairOldCrash();
    giveSpeakersBack();
    virtualMic_.repairOldCrash();
    Wish active;
    Clock::time_point tryAgain{};
    bool wasRunning = false;
    for (bool first = true;; first = false)
    {
        Wish wanted;
        bool quit = false;
        {
            std::unique_lock lock(mutex_);
            if (!first)
            {
                changed_.wait_for(lock, 200ms, [&] { return quit_ || wish_ != active; });
            }
            wanted = wish_;
            quit = quit_;
        }
        if (quit)
        {
            stop();
            virtualMic_.close();
            giveSpeakersBack();
            return;
        }
        reservation_.answer();
        if (wanted != active)
        {
            active = wanted;
            stop();
            refused_ = false;
            wasRunning = false;
            {
                const std::lock_guard lock(mutex_);
                status_.mode = active.mode;
            }
            if (active.mode != Mode::guitar)
            {
                giveSpeakersBack();
            }
            publish(active.mode == Mode::off ? State::off : State::starting);
            tryAgain = Clock::now();
        }
        if (micStream_.running() && virtualMic_.lost())
        {
            stop();
            wasRunning = false;
            tryAgain = Clock::now();
        }
        if (running())
        {
            wasRunning = true;
            if (active.mode == Mode::guitar || micStream_.recording())
            {
                publish(State::running);
            }
            tendMusic();
            continue;
        }
        if (wasRunning) // the card went away
        {
            wasRunning = false;
            publish(State::noCard, active.mode == Mode::guitar ? stream_.error() : 0);
            stop();
            giveSpeakersBack(); // or other programs would play for nobody
            tryAgain = Clock::now() + 1s;
        }
        if (Clock::now() >= tryAgain)
        {
            tryAgain = Clock::now() + 2s;
            if (active.mode != Mode::guitar)
            {
                speakers_.comeBack(); // does nothing unless something is left to put back
            }
            start(active);
            tryAgain = Clock::now() + 2s; // from now, as a card that is held elsewhere takes long to say so
            wasRunning = running() || status().state == State::running; // or it stopped at once
        }
    }
}

void Session::start(const Wish& wish)
{
    const std::vector<Card> cards = findCards();
    const Card* card = chooseCard(cards, wish.card);
    {
        const std::lock_guard lock(mutex_);
        status_.cards = cards;
        status_.card = card != nullptr ? *card : Card{-1, wish.card, {}, false};
    }
    if (wish.mode == Mode::mic)
    {
        startMic(wish, cards);
    }
    else if (wish.mode == Mode::guitar)
    {
        if (card == nullptr)
        {
            if (heldCard_ >= 0) // it was there a moment ago, and other programs play for nobody now
            {
                stop();
                giveSpeakersBack();
            }
            publish(State::noCard);
            return;
        }
        startGuitar(wish, *card);
    }
}

void Session::startGuitar(const Wish& wish, const Card& card)
{
    musicStream_.stop();
    if (music_ != nullptr)
    {
        music_->prepare(wish.rate); // while neither of its two threads is there
    }
    // Programs whose card is taken away under them may stop for good, so they move first. If the last try failed, they
    // move only once the card really plays, so that trying again and again disturbs nobody.
    const bool moveFirst = !refused_;
    if (moveFirst)
    {
        moveMusic(wish, card);
    }
    const bool claimed = reservation_.take(card.number);
    const int error = claimed ? stream_.start({card.pcm, card.pcm, wish.input, wish.rate, wish.period}, guitar_) : 0;
    refused_ = !claimed || error < 0;
    if (refused_)
    {
        stop();
        giveSpeakersBack();
        publish(!claimed || error == -EBUSY ? State::busy : State::failed, error);
        return;
    }
    if (!moveFirst)
    {
        moveMusic(wish, card);
    }
    if (stream_.format().rate != wish.rate)
    {
        musicStream_.stop(); // the card only knows another rate: tendMusic() starts it again with that one
        musicAgain_ = {};
    }
    publish(State::running);
}

/// Other programs play through us from now on, or through other speakers if that is not possible.
void Session::moveMusic(const Wish& wish, const Card& card)
{
    heldCard_ = card.number;
    if (music_ != nullptr && musicSink_.open(card.number))
    {
        musicStream_.start(MusicSink::name, musicSink_.cardSink(), wish.rate, *music_);
        for (int i = 0; i < 100 && musicStream_.running(); ++i)
        {
            if (musicStream_.takeNews())
            {
                speakers_.gather(card.number, MusicSink::name);
                return;
            }
            std::this_thread::sleep_for(10ms);
        }
        musicStream_.stop();
        giveSpeakersBack();
        heldCard_ = card.number;
    }
    speakers_.leave(card.number);
}

/// Everything back as it was before guitar mode.
void Session::giveSpeakersBack()
{
    speakers_.leaveOurs(MusicSink::name);
    musicSink_.close();
    heldCard_ = -1;
}

/// Keeps other programs audible: also those that start later, are sent to the card, or outlive the sound server.
void Session::tendMusic()
{
    if (music_ == nullptr || !stream_.running())
    {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (musicStream_.running())
    {
        if (musicStream_.takeNews())
        {
            speakers_.gather(heldCard_, MusicSink::name);
        }
    }
    else if (now >= musicAgain_)
    {
        musicAgain_ = now + 2s;
        if (musicSink_.open(heldCard_))
        {
            musicStream_.start(MusicSink::name, musicSink_.cardSink(), stream_.format().rate, *music_);
        }
    }
}

void Session::startMic(const Wish& wish, const std::vector<Card>& cards)
{
    const std::vector<ServerDevice> sources = parseDevices(pactl({"list", "sources"}));
    const ServerDevice* source = chooseMic(sources, cards, wish.card);
    if (source == nullptr)
    {
        publish(State::noCard);
        return;
    }
    if (const auto card = std::ranges::find(cards, source->card, &Card::number); card == cards.end())
    {
        const std::lock_guard lock(mutex_);
        status_.card = {source->card, source->description, {}, false};
    }
    if (!virtualMic_.open() || !micStream_.start(*source, wish.input, wish.hear, mic_))
    {
        publish(State::failed);
        return;
    }
    {
        const std::lock_guard lock(mutex_);
        status_.format.inputs = source->channels;
    } // "running" is shown once sound arrives
}

void Session::stop()
{
    stream_.stop();
    micStream_.stop();
    reservation_.release();
    if (musicStream_.running())
    {
        std::this_thread::sleep_for(300ms); // until the sound server has the card again, for the programs that go back
    }
    musicStream_.stop();
}
} // namespace rig::app::audio
