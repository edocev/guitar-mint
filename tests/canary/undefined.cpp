#include <limits>

int main(int argc, char**)
{
    volatile int big = std::numeric_limits<int>::max();
    return big + argc; // signed overflow
}
