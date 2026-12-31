#include "dsp/amp/BassAmp.h"

namespace rig::dsp
{
namespace
{
constexpr float typicalPeak = 0.12f; // of a note, as in the other amps
constexpr float typicalDb = -18.4f;
constexpr float loudness = 1.8f; // level with the guitar presets

/// Straight almost up to the supply voltage (here 1), then flat. Harder than a valve.
float clip(float x) noexcept
{
    x = std::clamp(x, -1e4f, 1e4f);
    const float square = x * x;
    return x / std::sqrt(std::sqrt(1.0f + square * square));
}

template <std::size_t N> float chain(std::array<Biquad, N>& filters, float x) noexcept
{
    for (Biquad& filter : filters)
    {
        x = filter.process(x);
    }
    return x;
}
} // namespace

void BassAmp::prepare(double sampleRate)
{
    rate_ = sampleRate;
    oversampler_.prepare(sampleRate);
    const double fast = oversampler_.rate(sampleRate);
    const Design design(fast);
    // Both within 0.3 dB of the calculated circuit.
    tight_[0].set(design.highShelf(181.5f, -0.4f));
    tight_[1].set(design.peak(510.0f, 0.727f, -19.05f));
    tight_[2].set(design.lowPass(13850.0f, 0.153f));
    tight_[3].set(design.lowPass(3340.0f, 0.69f));
    raw_[0].set(design.highShelf(532.0f, -3.96f));
    raw_[1].set(design.peak(494.7f, 0.549f, -3.69f));
    raw_[2].set(design.lowPass(5414.0f, 0.499f));
    driveHigh_.setHz(fast, 10300.0f);
    notch_.set(Design(sampleRate).peak(1864.0f, 8.1f, -11.6f));
    dc_.setHz(sampleRate, 5.0f);
    attack_ = static_cast<float>(1.0 - std::exp(-1.0 / (0.002 * sampleRate)));
    release_ = static_cast<float>(1.0 - std::exp(-1.0 / (0.15 * sampleRate)));
    reset();
}

void BassAmp::reset() noexcept RIG_NONBLOCKING
{
    oversampler_.reset();
    for (OnePole* filter : {&growl_, &driveLow_, &driveHigh_, &dc_})
    {
        filter->reset();
    }
    for (Biquad* filter : {&bite_, &notch_, &bass_, &mid_, &treble_})
    {
        filter->reset();
    }
    for (Biquad& filter : tight_)
    {
        filter.reset();
    }
    for (Biquad& filter : raw_)
    {
        filter.reset();
    }
    for (Glide* glide : {&first_, &body_, &drive_, &voice_, &clean_, &dirty_, &threshold_, &slope_, &level_})
    {
        glide->reset();
    }
    envelope_ = 0.0f;
}

void BassAmp::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    const float amount = controls[0] / 10.0f;
    const float growl = controls[8];
    const double fast = oversampler_.rate(rate_);
    const Design high(fast);
    const float first = 2.0f * std::pow(3.2f, amount);
    const float body = 1.2f * std::pow(10.0f, (-5.0f + 3.5f * growl) / 20.0f);
    const float drive = 0.5f * std::pow(200.0f, amount);
    first_.set(first);
    body_.set(body);
    drive_.set(drive);
    growl_.setHz(fast, 90.0f * std::pow(0.4f, growl));
    // The more drive, the less of the lows it gets. The circuit goes on to 480 Hz, but then the lowest notes arrive so
    // much earlier than the clean side that they cancel some of it.
    driveLow_.setHz(fast, std::min(4.82f * drive, 200.0f));
    bite_.set(high.peak(2600.0f, 0.6f, 11.0f * controls[9]));

    // Follows a typical note through the stages, so that gain changes the dirt and not the loudness.
    const float note = clip(clip(body * clip(first * typicalPeak)) * (1.0f + drive));
    const float blend = controls[5] / 10.0f;
    clean_.set(1.0f - blend * blend); // stays strong up to the middle: it carries the lowest notes
    dirty_.set(blend * 1.6f * typicalPeak / note);
    voice_.set(controls[6] / 10.0f);

    slope_.set(0.08f * controls[7]);
    threshold_.set(typicalDb - 1.6f * controls[7]);

    const Design design(rate_);
    bass_.set(design.lowShelf(125.0f, (controls[1] - 5.0f) * 3.0f));
    mid_.set(design.peak(500.0f, 0.7f, (controls[2] - 5.0f) * 2.4f));
    treble_.set(design.highShelf(3500.0f, (controls[3] - 5.0f) * 2.8f));
    level_.set(loudness * std::pow(controls[4] / 6.0f, 2.0f));
}

float BassAmp::compress(float x, float threshold, float slope) noexcept RIG_NONBLOCKING
{
    const float loud = std::fabs(x);
    envelope_ += (loud - envelope_) * (loud > envelope_ ? attack_ : release_);
    const float now = std::max(envelope_, 0.5f * loud); // a hard first note does not slip past
    const float over = std::max(0.0f, 20.0f * std::log10(now + 1e-6f) - threshold);
    const float makeUp = typicalDb - threshold; // a typical note keeps its loudness
    return std::pow(10.0f, slope * (makeUp - over) / 20.0f);
}

float BassAmp::distort(float x, float first, float body, float drive) noexcept RIG_NONBLOCKING
{
    x = clip(first * x);
    x = clip(bite_.process(body * growl_.high(x)));
    return clip(x + drive * driveHigh_.low(driveLow_.high(x)));
}

void BassAmp::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float x = 0.5f * (left[i] + right[i]);
        const float first = first_.next();
        const float body = body_.next();
        const float drive = drive_.next();
        const float voice = voice_.next();
        const float dirty = dirty_.next();
        const float clean = clean_.next() * compress(x, threshold_.next(), slope_.next());
        // The clean side takes the same way, so that both arrive together.
        const float y = oversampler_.process(x,
                                             [&](float in) noexcept
                                             {
                                                 const float dirt = distort(in, first, body, drive);
                                                 const float tight = chain(tight_, dirt);
                                                 const float raw = chain(raw_, dirt);
                                                 return clean * in + dirty * (tight + (raw - tight) * voice);
                                             });
        left[i] = right[i] = treble_.process(mid_.process(bass_.process(notch_.process(dc_.high(y))))) * level_.next();
    }
}
} // namespace rig::dsp
