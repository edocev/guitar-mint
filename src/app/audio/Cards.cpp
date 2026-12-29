#include "app/audio/Cards.h"

#include <algorithm>
#include <alsa/asoundlib.h>
#include <filesystem>

namespace rig::app::audio
{
namespace
{
/// The lowest device number on the card that goes in this direction, or -1.
int firstDevice(snd_ctl_t* control, snd_pcm_stream_t direction)
{
    snd_pcm_info_t* info = nullptr;
    snd_pcm_info_malloc(&info);
    int found = -1;
    for (int device = -1; snd_ctl_pcm_next_device(control, &device) == 0 && device >= 0 && found < 0;)
    {
        snd_pcm_info_set_device(info, static_cast<unsigned>(device));
        snd_pcm_info_set_subdevice(info, 0);
        snd_pcm_info_set_stream(info, direction);
        if (snd_ctl_pcm_info(control, info) == 0)
        {
            found = device;
        }
    }
    snd_pcm_info_free(info);
    return found;
}
} // namespace

std::vector<Card> findCards()
{
    std::vector<Card> cards;
    for (int number = -1; snd_card_next(&number) == 0 && number >= 0;)
    {
        const std::string hw = "hw:" + std::to_string(number);
        snd_ctl_t* control = nullptr;
        if (snd_ctl_open(&control, hw.c_str(), SND_CTL_NONBLOCK) < 0)
        {
            continue;
        }
        const int in = firstDevice(control, SND_PCM_STREAM_CAPTURE);
        const int out = firstDevice(control, SND_PCM_STREAM_PLAYBACK);
        snd_ctl_close(control);
        char* name = nullptr;
        if (in >= 0 && in == out && snd_card_get_name(number, &name) == 0)
        {
            Card card{number, name, hw + "," + std::to_string(in), false};
            card.usb = std::filesystem::exists("/proc/asound/card" + std::to_string(number) + "/usbid");
            cards.push_back(std::move(card));
        }
        std::free(name); // NOLINT(cppcoreguidelines-no-malloc): allocated by ALSA
    }
    return cards;
}

const Card* chooseCard(const std::vector<Card>& cards, const std::string& remembered)
{
    const auto pick = [&cards](auto matches)
    {
        const auto found = std::ranges::find_if(cards, matches);
        return found == cards.end() ? nullptr : &*found;
    };
    if (!remembered.empty())
    {
        return pick([&remembered](const Card& card) { return card.name == remembered; });
    }
    const Card* usb = pick([](const Card& card) { return card.usb; });
    return usb != nullptr ? usb : pick([](const Card&) { return true; });
}
} // namespace rig::app::audio
