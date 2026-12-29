# Guitar Mint: guitar effects and mic controller

Real-time audio app for Linux: a guitar pedal chain and a processed mic for calls, one live at a time.
C++20, JUCE 9.0.7, CMake, Catch2. Licence: AGPLv3. This repository is meant to be public.

## Start and end of a session
- Start: read `docs/STATUS.md` and `docs/ROADMAP.md`.
- End: update `docs/STATUS.md` so a fresh session can continue.

## Commands
- Setup once: `scripts/setup.sh`
- Build: `cmake --preset debug && cmake --build --preset debug`
- Test: `ctest --preset debug` (one test: add `-R <name>`; without a display: `-LE gui`)
- Sanitizers: the same three commands with `asan`. `rtsan` needs Clang 20+ and runs in CI.
- Format: `scripts/format.sh`. Lint: `scripts/lint.sh`.

## Layout
`src/ui -> src/app -> src/engine -> src/dsp`. Includes only point that way, and `dsp` and `engine` never include JUCE.
Details: `docs/ARCHITECTURE.md`. Reasons for major choices: `docs/decisions/`.

## Hard rules
1. On the audio thread: no allocation, locks, file or network I/O, logging, exceptions, or unbounded loops. Allocate in `prepare()`.
2. UI and audio threads communicate only through atomics or lock-free queues.
3. Smooth every continuous parameter. Bypass and preset changes must not click.
4. Handle any sample rate from 44.1 to 192 kHz, and variable block sizes.
5. Prevent denormals. NaN or Inf must never reach the output.
6. Oversample nonlinear effects. Report any latency an effect adds.
7. Protect hearing and speakers: the master limiter is always on, output starts muted on first launch, and the app warns
   about feedback when a live mic is routed to speakers.

## How to work
- One small task at a time: plan -> tests -> code -> build and test -> review -> commit.
- New or reworked effect: use the `add-effect` skill.
- Run the `realtime-reviewer` agent on every change to `src/dsp` or `src/engine`.
- Never weaken or delete a test to make it pass.
- Ask before adding a dependency, installing system packages, changing the architecture, expanding scope or pushing.
- After two failed fixes, stop and explain what is known instead of guessing.
- Nobody here can hear the output through tests. Never claim something "sounds good": give measurements and a listening checklist.
- Stop for approval at the end of each roadmap phase.
- Never commit personal data: names of people, email addresses, home folder paths, device serials.
- Only add audio files and impulse responses whose licence allows redistribution, and list them in `THIRD_PARTY.md`.

Keep this file under 120 lines. Details go in `docs/` or `.claude/rules/`.
