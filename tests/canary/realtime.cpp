#include "dsp/core/Realtime.h"

#include <cstdlib>

namespace
{
void* volatile sink;

void process() noexcept RIG_NONBLOCKING
{
    sink = std::malloc(64); // allocation on the audio thread
}
} // namespace

int main()
{
    process();
    std::free(sink);
}
