#pragma once

#include "app/Preferences.h"
#include "engine/ActiveChannel.h"
#include "engine/GuitarEngine.h"

namespace rig::app
{
/// Everything between the window and the sound card. Message thread only.
class Sound
{
public:
    explicit Sound(const juce::File& folder);
    ~Sound();
    Sound(const Sound&) = delete;
    Sound& operator=(const Sound&) = delete;
    Sound(Sound&&) = delete;
    Sound& operator=(Sound&&) = delete;

    void play(engine::Channel channel);
    void setMuted(bool muted) noexcept { guitar_.setMuted(muted); }
    void setVolume(float percent);

    /// Changes how the card is used, and remembers it. The sound restarts by itself.
    void change(const Preferences& preferences);
    [[nodiscard]] const Preferences& preferences() const noexcept { return preferences_; }
    [[nodiscard]] bool firstStart() const noexcept { return firstStart_; }

    [[nodiscard]] audio::Status status() const { return session_.status(); }
    [[nodiscard]] float takeInputPeak() noexcept { return guitar_.takeInputPeak(); }
    [[nodiscard]] float takeOutputPeak() noexcept { return guitar_.takeOutputPeak(); }

private:
    void apply();

    juce::File file_;
    Preferences preferences_;
    bool firstStart_ = false;
    engine::Channel channel_ = engine::Channel::mic;
    engine::GuitarEngine guitar_;
    audio::Session session_; // last: it uses the engine until the end
};
} // namespace rig::app
