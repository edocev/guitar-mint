#include "engine/ActiveChannel.h"

#include <catch2/catch_test_macros.hpp>

using rig::engine::ActiveChannel;
using rig::engine::Channel;

TEST_CASE("Mic is live at start, so calls work straight away")
{
    CHECK(ActiveChannel{}.current() == Channel::mic);
}

TEST_CASE("Selecting a channel replaces the other one")
{
    ActiveChannel active;
    active.select(Channel::guitar);
    CHECK(active.current() == Channel::guitar);
    active.select(Channel::mic);
    CHECK(active.current() == Channel::mic);
}
