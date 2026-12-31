#include "app/Sound.h"

#include "app/Apply.h"
#include "app/SoundsFile.h"
#include "app/files/CabinetFile.h"
#include "app/files/Capture.h"

#include <chrono>
#include <utility>

namespace rig::app
{
namespace
{
bool ready(const std::future<juce::String>& work)
{
    return work.valid() && work.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}
} // namespace

Sound::Sound(const juce::File& folder)
    : file_(folder.getChildFile("settings.json")), soundsFile_(folder.getChildFile("sounds.json")),
      openingCapture_(folder.getChildFile("opening-capture")), openingCabinet_(folder.getChildFile("opening-cabinet")),
      preferences_(Preferences::load(file_)), firstStart_(!preferences_.startedBefore), rate_(preferences_.rate),
      session_(guitar_, mic_, folder.getFullPathName().toStdString(), &guitar_.music())
{
    setVolume(preferences_.volume);
    setMusic(preferences_.music);
    preferences_.startedBefore = true;
    skipWhatCrashed();
    loadCaptureNow();
    loadCabinetNow();
}

/// A file that ended the program last time would do so at every start.
void Sound::skipWhatCrashed()
{
    for (const auto& [opening, path] :
         {std::pair{&openingCapture_, &preferences_.capture}, std::pair{&openingCabinet_, &preferences_.cabinet}})
    {
        if (opening->existsAsFile())
        {
            path->clear();
            static_cast<void>(preferences_.save(file_)); // first, in case the program is ended now
            opening->deleteFile();
        }
    }
}

Sound::~Sound()
{
    static_cast<void>(preferences_.save(file_)); // nothing useful can be done about a full disk while closing
    release();
}

void Sound::release()
{
    save();
    model_ = nullptr;
}

void Sound::use(RigModel& model)
{
    model_ = &model;
    if (soundsFile_.existsAsFile() && !soundsFromText(soundsFile_.loadFileAsString(), model))
    {
        soundsFile_.moveFileTo(soundsFile_.getNonexistentSibling()); // damaged: keep it aside, do not overwrite
    }
    update(model.rig());
    unsaved_ = false;
}

void Sound::update(const Rig& rig)
{
    app::apply(rig, guitar_.rack());
    app::apply(rig, mic_);
    unsaved_ = true;
}

void Sound::save()
{
    if (unsaved_ && model_ != nullptr)
    {
        unsaved_ = !soundsFile_.replaceWithText(soundsToText(*model_)); // through a temporary file
    }
}

void Sound::play(engine::Channel channel)
{
    channel_ = channel;
    preferences_.mic = channel == engine::Channel::mic;
    apply();
}

void Sound::setMuted(bool guitar, bool mic) noexcept
{
    guitar_.setMuted(guitar);
    mic_.setMuted(mic);
}

void Sound::setHear(bool hear)
{
    hear_ = hear;
    apply();
}

void Sound::setVolume(float percent)
{
    preferences_.volume = percent;
    guitar_.setVolume(percent);
    session_.setHearGain(engine::GuitarEngine::volumeGain(percent));
}

void Sound::setMusic(float percent)
{
    preferences_.music = percent;
    guitar_.music().setVolume(percent);
}

void Sound::change(const Preferences& preferences)
{
    preferences_ = preferences;
    static_cast<void>(preferences_.save(file_));
    if (rate_ != preferences_.rate) // captures and cabinets are made for one rate
    {
        rate_ = preferences_.rate;
        loadCaptureNow();
        loadCabinetNow();
    }
    apply();
}

void Sound::apply()
{
    session_.wish({channel_ == engine::Channel::guitar ? audio::Mode::guitar : audio::Mode::mic, preferences_.card,
                   preferences_.input, preferences_.period, preferences_.rate, hear_});
}

juce::String Sound::nameOf(const std::string& path)
{
    return path.empty() ? juce::String()
                        : juce::File(juce::String::fromUTF8(path.c_str())).getFileNameWithoutExtension();
}

void Sound::openCapture(const juce::File& file)
{
    preferences_.capture = file.getFullPathName().toStdString();
    static_cast<void>(preferences_.save(file_));
    loadCaptureNow();
}

void Sound::openCabinet(const juce::File& file)
{
    preferences_.cabinet = file.getFullPathName().toStdString();
    static_cast<void>(preferences_.save(file_));
    loadCabinetNow();
}

void Sound::loadCaptureNow()
{
    captureProblem_.clear();
    if (!preferences_.capture.empty())
    {
        loadingCapture_ =
            std::async(std::launch::async,
                       [this, before = std::move(loadingCapture_), path = preferences_.capture, rate = rate_]() mutable
                       {
                           if (before.valid())
                           {
                               before.wait(); // so that an older file never overtakes a newer one
                           }
                           openingCapture_.create();
                           LoadedCapture loaded = loadCapture(path, rate);
                           openingCapture_.deleteFile();
                           if (loaded.capture != nullptr)
                           {
                               guitar_.rack().give(std::move(loaded.capture));
                           }
                           return juce::String::fromUTF8(loaded.problem.c_str());
                       });
    }
}

void Sound::loadCabinetNow()
{
    cabinetProblem_.clear();
    if (!preferences_.cabinet.empty())
    {
        loadingCabinet_ =
            std::async(std::launch::async,
                       [this, before = std::move(loadingCabinet_),
                        path = juce::String::fromUTF8(preferences_.cabinet.c_str()), rate = rate_]() mutable
                       {
                           if (before.valid())
                           {
                               before.wait(); // so that an older file never overtakes a newer one
                           }
                           openingCabinet_.create();
                           LoadedCabinet loaded = loadCabinet(juce::File(path), rate);
                           openingCabinet_.deleteFile();
                           if (loaded.impulse != nullptr)
                           {
                               guitar_.rack().give(std::move(loaded.impulse));
                           }
                           return loaded.problem;
                       });
    }
}

void Sound::poll()
{
    if (ready(loadingCapture_))
    {
        captureProblem_ = loadingCapture_.get();
    }
    if (ready(loadingCabinet_))
    {
        cabinetProblem_ = loadingCabinet_.get();
    }
    guitar_.rack().collect();
    save();
}

float Sound::takeInputPeak() noexcept
{
    return channel_ == engine::Channel::guitar ? guitar_.takeInputPeak() : mic_.takeInputPeak();
}

float Sound::takeOutputPeak() noexcept
{
    return channel_ == engine::Channel::guitar ? guitar_.takeOutputPeak() : mic_.takeOutputPeak();
}

std::optional<float> Sound::pitch() const
{
    std::array<float, dsp::PitchTap::window> window{};
    return guitar_.tuner().read(window) ? dsp::findPitch(window, guitar_.tuner().rate()) : std::nullopt;
}
} // namespace rig::app
