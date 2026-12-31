#pragma once

#include "app/Preferences.h"
#include "app/RigModel.h"
#include "engine/ActiveChannel.h"
#include "engine/GuitarEngine.h"
#include "engine/MicEngine.h"

#include <array>
#include <atomic>
#include <future>
#include <optional>

namespace rig::app
{
/// Everything between the window and the sound card. Message thread only.
class Sound
{
public:
    explicit Sound(const juce::File& folder);
    ~Sound(); // saves, fades out and gives the card back
    Sound(const Sound&) = delete;
    Sound& operator=(const Sound&) = delete;
    Sound(Sound&&) = delete;
    Sound& operator=(Sound&&) = delete;

    /// The saved sounds go into the model, and from then on every change of the model is heard and saved.
    void use(RigModel& model);
    void update(const Rig& rig);
    void release(); // saves, and forgets the model

    void play(engine::Channel channel);
    void setMuted(bool guitar, bool mic) noexcept;
    void setHear(bool hear);
    void setVolume(float percent);
    void setMusic(float percent); // other programs, in guitar mode

    /// Changes how the card is used, and remembers it. The sound restarts by itself.
    void change(const Preferences& preferences);
    [[nodiscard]] const Preferences& preferences() const noexcept { return preferences_; }
    [[nodiscard]] bool firstStart() const noexcept { return firstStart_; }

    /// The player's own amp and cabinet. They load in the background.
    void openCapture(const juce::File& file);
    void openCabinet(const juce::File& file);
    /// Also true while it is still loading, or could not be read.
    [[nodiscard]] bool hasCapture() const noexcept { return !preferences_.capture.empty(); }
    [[nodiscard]] bool hasCabinet() const noexcept { return !preferences_.cabinet.empty(); }
    [[nodiscard]] juce::String captureName() const { return nameOf(preferences_.capture); }
    [[nodiscard]] juce::String cabinetName() const { return nameOf(preferences_.cabinet); }
    [[nodiscard]] const juce::String& captureProblem() const noexcept { return captureProblem_; }
    [[nodiscard]] const juce::String& cabinetProblem() const noexcept { return cabinetProblem_; }

    /// Call a few times a second: finishes loading, frees old amps, and writes changed sounds to disk.
    void poll();
    [[nodiscard]] audio::Status status() const { return session_.status(); }
    float takeInputPeak() noexcept;
    float takeOutputPeak() noexcept;
    /// The pitch of the guitar in Hz, if there is a clear note.
    [[nodiscard]] std::optional<float> pitch() const;

private:
    void apply();
    void save();
    void loadCaptureNow();
    void loadCabinetNow();
    void skipWhatCrashed();
    [[nodiscard]] static juce::String nameOf(const std::string& path);

    juce::File file_, soundsFile_;
    juce::File openingCapture_, openingCabinet_; // exist only while such a file is being read
    Preferences preferences_;
    bool firstStart_ = false, hear_ = false, unsaved_ = false;
    RigModel* model_ = nullptr;
    engine::Channel channel_ = engine::Channel::mic;
    unsigned rate_ = 48000; // what the captures and cabinets are made for
    juce::String captureProblem_, cabinetProblem_;
    engine::GuitarEngine guitar_;
    engine::MicEngine mic_;
    std::future<juce::String> loadingCapture_, loadingCabinet_; // each gives a problem, or nothing
    audio::Session session_;                                    // last: it uses the engines until the end
};
} // namespace rig::app
