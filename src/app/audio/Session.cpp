#include "app/audio/Session.h"

#include <chrono>
#include <utility>

namespace rig::app::audio
{
using namespace std::chrono_literals;

Session::Session(engine::Processor& processor, std::string memoryFile)
    : processor_(processor), speakers_(std::move(memoryFile))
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
    status_.dropouts = stream_.dropouts();
    status_.realtime = stream_.realtime();
    status_.format = stream_.format();
}

void Session::run()
{
    using Clock = std::chrono::steady_clock;
    speakers_.repairOldCrash();
    Wish active;
    Clock::time_point tryAgain{};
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
            speakers_.comeBack();
            speakers_.comeBack(); // once more to be sure, as there is no later
            return;
        }
        reservation_.answer();
        if (wanted != active)
        {
            active = wanted;
            stop();
            if (!wanted.on)
            {
                speakers_.comeBack();
                publish(State::off);
            }
            tryAgain = Clock::now();
        }
        if (stream_.running())
        {
            publish(State::running);
            continue;
        }
        if (stream_.error() < 0) // it was running, and the card went away
        {
            publish(State::noCard, stream_.error());
            stop();
            tryAgain = Clock::now() + 1s;
        }
        if (Clock::now() >= tryAgain)
        {
            tryAgain = Clock::now() + 2s;
            if (active.on)
            {
                start(active);
            }
            else
            {
                speakers_.comeBack();                        // does nothing unless something is left to put back
                const std::vector<Card> cards = findCards(); // keeps the list in Settings current
                const std::lock_guard lock(mutex_);
                status_.cards = cards;
            }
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
        // Keep showing the reason while trying again.
        status_.state = card == nullptr                                                  ? State::noCard
                        : status_.state == State::busy || status_.state == State::failed ? status_.state
                                                                                         : State::starting;
    }
    if (card == nullptr)
    {
        return;
    }
    if (!reservation_.take(card->number))
    {
        publish(State::busy);
        return;
    }
    speakers_.leave(card->number); // after the claim, so that a busy card changes nothing
    const int error = stream_.start({card->pcm, card->pcm, wish.input, wish.rate, wish.period}, processor_);
    if (error < 0)
    {
        reservation_.release();
        speakers_.comeBack();
        publish(error == -EBUSY ? State::busy : State::failed, error);
        return;
    }
    publish(State::running);
}

void Session::stop()
{
    stream_.stop();
    reservation_.release();
}
} // namespace rig::app::audio
