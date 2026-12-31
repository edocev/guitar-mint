# Roadmap

Stop for approval after each phase.

- [x] **0. Plan:** questions, risks, stack, architecture
- [x] **1. Scaffold:** structure, build, tests, CI, CLAUDE.md, rules, skill, agent
- [x] **2. Clean pass-through:** any ALSA interface, realtime priority, meters, limiter, mute, muted first start
  - [ ] Latency test with an output-to-input cable. The delay shown is calculated from the buffers.
- [x] **3. Engine:** effects, order, smoothed controls, render tool
- [x] **4. Guitar effects:** eight pedals, amps, cabinets, captures, speaker recordings, tuner
- [x] **5. Mic channel:** virtual mic, eight sections, mute, hear myself, Guitar/Mic switch
- [x] **6. Presets and interface:** saved sounds, undo, panel icon, start with the computer
- [x] **Bass:** amp with blend, growl and bite, 4x10 cabinet, preset, tuner that knows every note
- [ ] **7. Listening and long runs:** [checklist](LISTENING.md), 30 minutes of playing
- [ ] **8. Publish:** repository, first CI run

## Later
- Foot controller over MIDI
- Captures at other sample rates
- Repair after a crash without starting the app again
- Follow the desktop's reduced motion setting

## Targets
- Under 10 ms measured round trip at 48 kHz with 64 samples, hardware permitting
- Full chain under 30% of the buffer time
- No dropouts in 30 minutes

## Out of scope for V1
Recording, cloud sync, accounts, mobile, AI tone matching, Windows and macOS.
