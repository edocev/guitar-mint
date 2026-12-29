#include "dsp/core/Sanitise.h"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <limits>

using rig::dsp::removeNonFinite;

TEST_CASE("Non-finite samples become silence")
{
    constexpr float inf = std::numeric_limits<float>::infinity();
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    std::array samples{0.5f, nan, -inf, inf, -1.0f};

    CHECK(removeNonFinite(samples) == 3);
    CHECK(samples == std::array{0.5f, 0.0f, 0.0f, 0.0f, -1.0f});
}

TEST_CASE("Finite samples pass unchanged, however extreme")
{
    using Limits = std::numeric_limits<float>;
    const std::array original{0.0f, Limits::max(), Limits::lowest(), Limits::denorm_min()};
    auto samples = original;

    CHECK(removeNonFinite(samples) == 0);
    CHECK(samples == original);
}

TEST_CASE("An empty block is fine")
{
    CHECK(removeNonFinite({}) == 0);
}
