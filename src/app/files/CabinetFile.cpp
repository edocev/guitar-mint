#include "app/files/CabinetFile.h"

#include <exception>
#include <juce_audio_formats/juce_audio_formats.h>

namespace rig::app
{
namespace
{
constexpr const char* unreadable = "This file could not be read as a speaker recording";

LoadedCabinet load(const juce::File& file, double sampleRate)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || !(reader->sampleRate >= 8000.0) ||
        reader->sampleRate > 768000.0 || reader->numChannels == 0 || reader->numChannels > 32)
    {
        return {nullptr, unreadable};
    }
    // Only the start is used, so a song chosen by mistake does no harm.
    const auto length = static_cast<int>(
        juce::jmin<juce::int64>(reader->lengthInSamples, static_cast<juce::int64>(reader->sampleRate * 0.1)));
    juce::AudioBuffer<float> sound(static_cast<int>(reader->numChannels), length);
    if (!reader->read(&sound, 0, length, 0, true, true) || sound.getMagnitude(0, 0, length) < 1e-6f)
    {
        return {nullptr, "This recording is silent"};
    }
    const std::span<const float> first(sound.getReadPointer(0), static_cast<std::size_t>(length));
    return {std::make_unique<dsp::Impulse>(first, reader->sampleRate, sampleRate), {}};
}
} // namespace

LoadedCabinet loadCabinet(const juce::File& file, double sampleRate)
{
    try
    {
        return load(file, sampleRate);
    }
    catch (const std::exception&) // sizes in the file that no computer has room for
    {
        return {nullptr, unreadable};
    }
}
} // namespace rig::app
