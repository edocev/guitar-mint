---
paths:
  - "src/ui/**"
---
# UI code

- No DSP logic. Reach audio only through `app/` and `engine/` types made for it (atomics, lock-free queues).
- Never block the message thread on the audio thread, or the reverse. Poll meters on a timer.
- Every control works by keyboard and has an accessible name.
- Do not rely on colour alone: clipping, mute and bypass also need text or shape.
