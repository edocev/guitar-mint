/* Included before nlohmann/json when building Neural Amp Modeler Core. The library treats a missing entry in a damaged
   file as a programming error: it aborts, or in release builds reads through a bad pointer. This makes it an ordinary
   exception, which app/files/Capture.cpp turns into a message. */
#pragma once
#include <stdexcept>
/* Some checks sit in functions that cannot throw. Those are about the library itself, not about the file. */
#ifdef __clang__
#pragma clang diagnostic ignored "-Wexceptions"
#else
#pragma GCC diagnostic ignored "-Wterminate"
#endif
#define JSON_ASSERT(x) ((x) ? static_cast<void>(0) : throw std::runtime_error("damaged file"))
