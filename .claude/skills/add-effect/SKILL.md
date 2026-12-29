---
name: add-effect
description: Checklist for adding or substantially changing an audio effect in src/dsp. Use when asked to add, port or rework an effect.
---
# Add an effect

One effect per change. Stop and ask if it needs a new dependency or an architecture change.

1. **Plan.** State the algorithm, parameters (range, unit, default, smoothing), latency, and oversampling if nonlinear. Get agreement.
2. **Tests first**, in `tests/audio/<Effect>Test.cpp`:
   - silence in gives silence out, once any tail ends
   - impulse and sine sweep: finite, bounded, expected response
   - every parameter at both extremes, and moved while running: no jump larger than smoothing allows
   - identical output for block sizes 1, 17, 64 and 512
   - 44.1, 48, 96 and 192 kHz
   - `reset()` gives the same output as a fresh instance
   - bypass on and off without a click
   - NaN and Inf input recovers
3. **Code** in `src/dsp/<effect>/`, following `.claude/rules/dsp.md`.
4. **Check:** presets `debug` and `asan`, plus `rtsan` in CI; then `scripts/lint.sh`.
5. **Measure** with `tools/render`: peak, RMS, DC offset, THD, frequency response, CPU as % of the buffer time. Put the numbers in the commit message.
6. **Review** with the realtime-reviewer agent. Fix what it finds.
7. **Listening checklist** for the user: what to play, which settings, what to listen for. Never claim it sounds good.
8. Update `docs/ROADMAP.md` and `docs/STATUS.md`, then commit.
