# Guitar Mint

A Linux app that turns an audio interface into a guitar pedalboard, or into a clean microphone for calls.

**Guitar:** eight pedals in any order before and after the amp, four amps with one for bass, three cabinets, your own
[Neural Amp Modeler](https://www.neuralampmodeler.com) captures and speaker recordings, six presets, tuner for
every instrument and tuning.

**Mic:** noise filter, low cut, gate, compressor, EQ, de-esser and reverb. Calls see it as a mic named "Processed mic".

One is live at a time. In guitar mode the app has the interface to itself, for a short delay. In mic mode it shares it.

**Status: early development.** It works on the one computer and interface it was written with. See the
[roadmap](docs/ROADMAP.md).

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
- Plug headphones into the interface first. The first start is muted.
- `1` to `9` press the footswitches, `M` mutes, `T` opens the tuner, `Ctrl+Z` undoes, `Ctrl+Q` quits.
- Closing the window keeps the mic working. The icon in the panel brings it back, and quits.
- Needs PulseAudio, or PipeWire with its PulseAudio service (not tested yet).

## Licence
[AGPLv3](LICENSE). Third-party software: [THIRD_PARTY.md](THIRD_PARTY.md).
