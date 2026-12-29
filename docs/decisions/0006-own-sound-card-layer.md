# 6. Our own code for the sound card and the sound server

Date: 2026-12-29. Status: accepted.

**Decision.** Guitar mode streams through ALSA directly. Mic mode records through PulseAudio's client library.
JUCE's audio devices are not used.

**Why.**
- JUCE opens the card without asking the sound server to let go of it, so it fails whenever a call or browser holds it.
  We ask through `org.freedesktop.ReserveDevice1`, which PulseAudio and PipeWire both know.
- The default user limits allow no realtime priority. We ask RealtimeKit for it, which every desktop has.
- Calls need the opposite: the card stays shared, so mic mode is an ordinary recording program.

**How.**
- libdbus is loaded at run time from the system. Without it the app still works if the card is free.
- The processed mic is a `module-pipe-source` fed through a FIFO, because it needs nothing installed.
- The previous default mic and speakers are written to a small file first, so the next start repairs a crash.

**Limits.** After a crash, calls hear silence until the app starts again. A normal quit, logging out and `kill` restore
everything.
