#pragma once

// Marks a function that runs on the audio thread. Under the rtsan preset, RealtimeSanitizer
// aborts if such a function allocates, locks or makes a blocking system call.
#if defined(__clang__) && __has_cpp_attribute(clang::nonblocking)
#define RIG_NONBLOCKING [[clang::nonblocking]]
#else
#define RIG_NONBLOCKING
#endif
