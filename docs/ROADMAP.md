# Roadmap

Stop for approval after each phase.

- [x] **0. Plan:** questions, risks, stack, architecture
- [ ] **1. Scaffold:** structure, build, tests, CI, CLAUDE.md, rules, skill, agent
- [ ] **2. Clean pass-through** (guitar mode)
  - [ ] Realtime priority: check what JUCE gets here, use RealtimeKit or limits if needed
  - [ ] Device selection, with reservation from PulseAudio
  - [ ] Gain, meters, limiter, mute; muted on first launch
  - [ ] Latency test with an output-to-input cable
- [ ] **3. Engine:** effect interface, chain, parameters, render tool; one effect end to end
- [ ] **4. Guitar effects, one at a time:** tuner, gate, overdrive, amp/cab (IR loader), chorus, delay, reverb
- [ ] **5. Mic channel:** virtual mic for calls, gain, high-pass, noise suppression, gate, compressor, 3-band EQ, de-esser, reverb send, mute, feedback warning, Guitar/Mic switch
- [ ] **6. Presets, MIDI learn and full UI**
  - [x] Static interface, brought forward: design, controls, undo, factory presets
- [ ] **7. Optimisation, long-run stability, installer**

## Targets
- Under 10 ms measured round trip at 48 kHz with 64 samples, hardware permitting
- Full chain under 30% of the buffer time
- No dropouts in 30 minutes

## Out of scope for V1
Recording, cloud sync, accounts, mobile, AI tone matching, Windows and macOS.
