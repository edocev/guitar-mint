# Guitar Mint

A Linux app that turns an audio interface into a guitar pedalboard, or into a clean microphone for calls.

![The pedalboard: six pedals, an amp and two meters](docs/images/guitar.png)

## What it does
**Guitar and bass**
- Eight pedals in any order, before and after the amp: gate, auto-wah, overdrive, fuzz, chorus, phaser, echo, reverb
- Three guitar amps, a bass amp and three cabinets, or your own
  [Neural Amp Modeler](https://www.neuralampmodeler.com) captures and speaker recordings
- Six presets to start from, and a tuner that names any note, for every instrument and tuning
- Play along: a browser or music player is heard together with the guitar, with its own volume

**Mic for calls**
- Noise filter, low cut, gate, compressor, EQ, de-esser and reverb
- Calls see it as an ordinary microphone named "Processed mic"

One is live at a time. In guitar mode the app has the interface to itself, for a short delay. In mic mode it shares it.

| Bass | Mic |
|---|---|
| ![The bass amp](docs/images/bass.png) | ![The mic desk](docs/images/mic.png) |

**Status: early development.** It works on the one computer and interface it was written with (Linux Mint 20.3,
PulseAudio). The sound has been measured, but not yet judged by many ears. See the [roadmap](docs/ROADMAP.md).

## Build
Needs Linux, CMake 3.25+, GCC 13 and Python 3 with `venv`. On Ubuntu 24.04:

```sh
sudo apt install g++-13 cmake python3-venv libasound2-dev libpulse-dev libfontconfig1-dev libfreetype-dev libx11-dev \
  libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev libxrender-dev libegl-dev
scripts/setup.sh
cmake --preset release && cmake --build --preset release && ctest --preset release
```

The first build downloads its libraries at fixed versions. `scripts/install.sh` then adds the app to your menu, and
`scripts/install.sh --remove` takes it away.

## Use
1. Plug headphones into the interface, and turn them down. Guitar into input 1.
2. Start the app. The first start is muted: press `M`.
3. Turn up the interface's gain until hard strumming stays just below the red.

`1` to `9` press the footswitches, `M` mutes, `T` opens the tuner, `Ctrl+Z` undoes, `Ctrl+Q` quits.
The [guide](docs/GUIDE.md) explains the rest, and what to do when something does not work.

Needs PulseAudio, or PipeWire with its PulseAudio service (not tested yet).

## Privacy
The app has no accounts, no telemetry and never goes online. The mic is processed on your computer and is not recorded.
Only the first build downloads something: the libraries listed in [THIRD_PARTY.md](THIRD_PARTY.md), checked by hash.

## More
- [Guide](docs/GUIDE.md), [contributing](CONTRIBUTING.md), [security](SECURITY.md)
- [Architecture](docs/ARCHITECTURE.md) and [why it is built this way](docs/decisions)

## Licence
[AGPLv3](LICENSE), without any warranty. Product names belong to their owners, who have nothing to do with this project. Third-party software: [THIRD_PARTY.md](THIRD_PARTY.md).
