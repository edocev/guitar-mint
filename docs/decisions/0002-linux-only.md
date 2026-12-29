# 2. Linux only, two audio paths

Date: 2026-12-29. Status: accepted.

**Decision.** V1 supports Linux only. Guitar mode opens ALSA directly after reserving the device from PulseAudio. Mic mode goes through PulseAudio.

**Why.** Guitar needs low delay. Calls need the interface shared so the other side stays audible.

**Consequences.** No ASIO or AU. Linux code stays in `src/app`, so another platform would not touch `engine` or `dsp`.
