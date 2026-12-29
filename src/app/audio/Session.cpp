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
std::string pipePath()
{
    const char* folder = std::getenv("XDG_RUNTIME_DIR"); // NOLINT(concurrency-mt-unsafe): nobody changes it
    return (folder != nullptr ? std::string(folder) : "/tmp") + "/guitar-and-mic-" + std::to_string(getuid());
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

Session::Session(engine::Processor& guitar, engine::Processor& mic, const std::string& folder)
    : guitar_(guitar), mic_(mic), speakers_(folder + "/speakers-to-restore"),
      virtualMic_(folder + "/mic-to-restore", pipePath())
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
            speakers_.comeBack();
            speakers_.comeBack(); // once more to be sure, as there is no later
            return;
        }
        reservation_.answer();
        if (wanted != active)
        {
            active = wanted;
            stop();
            wasRunning = false;
            {
                const std::lock_guard lock(mutex_);
                status_.mode = active.mode;
            }
            if (active.mode != Mode::guitar)
            {
                speakers_.comeBack();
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
            continue;
        }
        if (wasRunning) // the card went away
        {
            wasRunning = false;
            publish(State::noCard, active.mode == Mode::guitar ? stream_.error() : 0);
            stop();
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
            wasRunning = running();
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
            publish(State::noCard);
            return;
        }
        startGuitar(wish, *card);
    }
}

void Session::startGuitar(const Wish& wish, const Card& card)
{
    if (!reservation_.take(card.number))
    {
        publish(State::busy);
        return;
    }
    speakers_.leave(card.number); // after the claim, so that a busy card changes nothing
    const int error = stream_.start({card.pcm, card.pcm, wish.input, wish.rate, wish.period}, guitar_);
    if (error < 0)
    {
        reservation_.release();
        speakers_.comeBack();
        publish(error == -EBUSY ? State::busy : State::failed, error);
        return;
    }
    publish(State::running);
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
}
} // namespace rig::app::audio
