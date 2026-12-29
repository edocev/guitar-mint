---
paths:
  - "src/dsp/**"
  - "src/engine/**"
---
# Audio-thread code

- No JUCE includes. C++20 standard library only.
- Allocate and compute sizes in `prepare(sampleRate, maxBlock)`. `process()` and anything it calls is `noexcept RIG_NONBLOCKING`.
- In `process()`: no allocation, locks, I/O, logging, exceptions or unbounded loops. No `std::function`, `std::string` or growing containers.
- Accept any block size from 0 to `maxBlock`, and any rate from 44.1 to 192 kHz. Never assume 48 kHz in a constant.
- Smooth continuous parameters over time, not per block, so results do not depend on block size.
- Flush denormals, and never let NaN or Inf leave (`removeNonFinite`). Never use `-ffast-math`.
- Oversample nonlinear stages. Return added latency in samples from the effect.
- `reset()` returns to exactly the state after `prepare()`.
- After any change here, run the realtime-reviewer agent and the `asan` preset.
