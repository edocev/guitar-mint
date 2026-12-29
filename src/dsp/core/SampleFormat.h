#pragma once

#include "dsp/core/Realtime.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace rig::dsp
{
/// The little-endian sample layouts sound cards use.
enum class SampleFormat : std::uint8_t
{
    int16,
    int24Packed, // 3 bytes
    int24,       // in the low 3 of 4 bytes
    int32
};

[[nodiscard]] constexpr std::size_t bytesPer(SampleFormat format) noexcept
{
    return format == SampleFormat::int16 ? 2 : format == SampleFormat::int24Packed ? 3 : 4;
}

/// Reads one channel out of interleaved bytes. to.size() is the number of frames.
void readChannel(std::span<const std::byte> from, SampleFormat format, std::size_t channels, std::size_t channel,
                 std::span<float> to) noexcept RIG_NONBLOCKING;
/// Writes one channel into interleaved bytes. Values beyond full scale are clipped, NaN becomes silence.
void writeChannel(std::span<const float> from, SampleFormat format, std::size_t channels, std::size_t channel,
                  std::span<std::byte> to) noexcept RIG_NONBLOCKING;
} // namespace rig::dsp
