// Plays silence through a real sound card for a few seconds and prints what happened. For bug reports and for
// testing by hand: the card is borrowed from the desktop and given back, as in the app.
#include "app/audio/Cards.h"
#include "app/audio/SoundServer.h"
#include "app/audio/Stream.h"
#include "app/audio/SystemBus.h"
#include "engine/GuitarEngine.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>

using namespace rig::app::audio;

int main(int count, char** arguments)
{
    const auto argument = [&](int i, int fallback) { return count > i ? std::atoi(arguments[i]) : fallback; };
    const auto period = static_cast<unsigned>(argument(1, 128));
    const auto rate = static_cast<unsigned>(argument(2, 48000));
    const int seconds = argument(3, 5);
    const std::vector<Card> cards = findCards();
    for (const Card& card : cards)
    {
        std::printf("card %d: %s, %s%s\n", card.number, card.name.c_str(), card.pcm.c_str(), card.usb ? ", USB" : "");
    }
    const Card* card = chooseCard(cards, count > 4 ? arguments[4] : "");
    if (card == nullptr)
    {
        std::puts("No card can record and play at the same time.");
        return 1;
    }
    StandInSpeakers speakers((std::filesystem::temp_directory_path() / "rig-card-check").string());
    Reservation reservation;
    speakers.leave(card->number);
    int result = 0;
    if (!reservation.take(card->number))
    {
        std::puts("Another program is using the card and will not let go.");
        result = 1;
    }
    else
    {
        rig::engine::GuitarEngine engine; // muted, so the output is silence
        Stream stream;
        result = stream.start({card->pcm, card->pcm, 0, rate, period}, engine);
        if (result < 0)
        {
            std::printf("%s could not start: error %d\n", card->name.c_str(), result);
        }
        else
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            stream.takeLoad();
            engine.takeInputPeak();
            std::this_thread::sleep_for(std::chrono::seconds(seconds));
            const StreamFormat& f = stream.format();
            std::printf("%s: %u Hz, %u samples, %u in, %u out, %.1f ms of buffers, realtime %s\n", card->name.c_str(),
                        f.rate, f.period, f.inputs, f.outputs, f.delayMs, stream.realtime() ? "yes" : "NO");
            std::printf("dropouts %d, busiest block %.1f%%, loudest input %.1f dB, error %d\n", stream.dropouts(),
                        static_cast<double>(stream.takeLoad()) * 100.0,
                        20.0 * std::log10(std::max(1e-9, static_cast<double>(engine.takeInputPeak()))), stream.error());
            stream.stop();
        }
    }
    reservation.release();
    speakers.comeBack();
    speakers.comeBack();
    return result == 0 ? 0 : 1;
}
