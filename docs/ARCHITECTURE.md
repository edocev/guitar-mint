# Architecture

Status: agreed design. Only the parts marked *built* exist.

## Modules
| Folder | Job | May include |
|---|---|---|
| `src/dsp` | Effects and signal maths, pure C++ | standard library |
| `src/engine` | Channels, effect chain, parameters, limiter | `dsp` |
| `src/app` | JUCE: devices, PulseAudio, MIDI, presets | `engine`, `dsp`, JUCE |
| `src/ui` | Windows and controls, plus the entry point | everything above |

`scripts/check_layers.py` enforces this and runs as a test (*built*).

## Signal flow
```
input -> Guitar/Mic switch -> that channel's chain -> level, pan -> limiter -> mute -> output
```
- One channel is live at a time (`engine/ActiveChannel`, *built*). The other uses no CPU. Switching crossfades.
- **Guitar mode** reserves the audio interface from PulseAudio through the D-Bus device reservation protocol and opens it
  directly, for low delay. The reservation ends with the process, so a crash returns the device.
- **Mic mode** shares the interface through PulseAudio, so calls stay audible, and publishes the processed mic as a
  virtual source. Hearing yourself in headphones is optional and off by default.

## Threads
| Thread | Does | Never does |
|---|---|---|
| Audio | `process()`, reads parameters, writes meters | anything that can block or allocate |
| Message (UI) | Controls, drawing, builds new chains, frees old ones | waits for the audio thread |

- Parameters: one atomic each, smoothed on the audio thread.
- Chain edits: the message thread prepares the new chain and passes it through a lock-free queue. The audio thread
  crossfades to it, then hands the old one back to be freed.
- Meters: atomics written by the audio thread and polled by the UI.
