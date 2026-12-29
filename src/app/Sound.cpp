#include "app/Sound.h"

namespace rig::app
{
Sound::Sound(const juce::File& folder)
    : file_(folder.getChildFile("settings.json")), preferences_(Preferences::load(file_)),
      firstStart_(!preferences_.startedBefore),
      session_(guitar_, folder.getChildFile("speakers-to-restore").getFullPathName().toStdString())
{
    guitar_.setVolume(preferences_.volume);
    preferences_.startedBefore = true;
}

Sound::~Sound()
{
    static_cast<void>(preferences_.save(file_)); // nothing useful can be done about a full disk while closing
}

void Sound::play(engine::Channel channel)
{
    channel_ = channel;
    apply();
}

void Sound::setVolume(float percent)
{
    preferences_.volume = percent;
    guitar_.setVolume(percent);
}

void Sound::change(const Preferences& preferences)
{
    preferences_ = preferences;
    static_cast<void>(preferences_.save(file_));
    apply();
}

void Sound::apply()
{
    session_.wish({channel_ == engine::Channel::guitar, preferences_.card, preferences_.input, preferences_.period,
                   preferences_.rate});
}
} // namespace rig::app
