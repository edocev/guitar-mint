#include "dsp/core/SampleFormat.h"

#include <algorithm>
#include <cmath>

namespace rig::dsp
{
namespace
{
/// Bits of the sample itself, and the scale that maps them to -1..1.
constexpr int bitsOf(SampleFormat format) noexcept
{
    return format == SampleFormat::int16 ? 16 : format == SampleFormat::int32 ? 32 : 24;
}
} // namespace

void readChannel(std::span<const std::byte> from, SampleFormat format, std::size_t channels, std::size_t channel,
                 std::span<float> to) noexcept RIG_NONBLOCKING
{
    const std::size_t width = bytesPer(format);
    const auto used = static_cast<std::size_t>(bitsOf(format)) / 8;
    const std::size_t frame = width * channels;
    const std::size_t frames = channel < channels ? std::min(to.size(), from.size() / frame) : 0;
    for (std::size_t i = 0; i < frames; ++i)
    {
        const std::span<const std::byte> bytes = from.subspan(i * frame + channel * width, used);
        std::uint32_t bits = 0;
        for (std::size_t b = 0; b < used; ++b) // the sample ends up in the top bits, so its sign is right
        {
            bits |= std::to_integer<std::uint32_t>(bytes[b]) << (8 * (b + 4 - used));
        }
        to[i] = static_cast<float>(static_cast<std::int32_t>(bits)) * (1.0f / 2147483648.0f);
    }
    std::fill(to.begin() + static_cast<std::ptrdiff_t>(frames), to.end(), 0.0f);
}

void writeChannel(std::span<const float> from, SampleFormat format, std::size_t channels, std::size_t channel,
                  std::span<std::byte> to) noexcept RIG_NONBLOCKING
{
    const std::size_t width = bytesPer(format);
    const std::size_t frame = width * channels;
    const std::size_t frames = channel < channels ? std::min(from.size(), to.size() / frame) : 0;
    const double full = std::ldexp(1.0, bitsOf(format) - 1);
    for (std::size_t i = 0; i < frames; ++i)
    {
        const double sample = std::isfinite(from[i]) ? static_cast<double>(from[i]) : 0.0;
        const double scaled = std::clamp(std::round(sample * full), -full, full - 1.0);
        const auto bits = static_cast<std::uint32_t>(static_cast<std::int32_t>(scaled));
        for (std::size_t b = 0; b < width; ++b)
        {
            to[i * frame + channel * width + b] = static_cast<std::byte>((bits >> (8 * b)) & 0xffU);
        }
    }
}
} // namespace rig::dsp
