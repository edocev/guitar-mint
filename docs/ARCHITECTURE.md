# Architecture

Status: built.

## Modules
| Folder | Job | May include |
|---|---|---|
| `src/dsp` | Effects and signal maths, pure C++ | standard library |
| `src/engine` | Channels, effect chain, parameters, limiter | `dsp` |
| `src/app` | Sound card, sound server, files, settings. `app/audio` and the model are free of JUCE | `engine`, `dsp`, JUCE |
| `src/ui` | Windows and controls, plus the entry point | everything above |

`scripts/check_layers.py` enforces this and runs as a test.

## Signal flow
```
guitar: ALSA -> pedals, amp, pedals (Rack)  -> volume -> mute -> (+) -> limiter -> ALSA
music:  other programs -> "Guitar Mint" output -> Music volume --^   only in guitar mode, see ADR 0008
mic:    PulseAudio -> eight sections (MicEngine) -> mute -> limiter -> virtual mic, and headphones if wanted
```
- One channel is live at a time (`app/audio/Session`). The other uses no CPU. Changing over takes a moment, as the
  card changes hands.
- **Guitar mode** reserves the audio interface from PulseAudio through the D-Bus device reservation protocol and opens it
  directly, for low delay. The reservation ends with the process, so a crash returns the device.
- **Mic mode** shares the interface through PulseAudio, so calls stay audible, and publishes the processed mic as a
  virtual source. Hearing yourself in headphones is optional and off by default.

## Threads
| Thread | Does | Never does |
|---|---|---|
| Audio | `process()`, reads parameters, writes meters | anything that can block or allocate |
| Session | Borrows and returns the card, starts streams, recovers from unplugging | touch the window |
| Message (UI) | Controls, drawing, builds new chains, frees old ones | waits for the audio thread |

- Parameters: one atomic each, smoothed on the audio thread.
- Effects run in ticks of 16 samples. An effect that is off costs nothing.
- All pedals always exist, so their order is one atomic number. While it changes, the sound closes for a moment between
  all pedals, or an echo would repeat the jump.
- Captures and cabinet recordings load on a worker and reach the audio thread through `engine/Handover`, which also
  brings the old one back to be freed.
- Meters: atomics written by the audio thread and polled by the UI.
