# Guitar effects and mic controller

A Linux app that turns an audio interface into a guitar pedalboard, or into a clean microphone for calls.

**Status: early development.** The project builds and opens an empty window. It does not process audio yet. See the
[roadmap](docs/ROADMAP.md).

## Build
Needs Linux, CMake 3.25+, GCC 13 and Python 3 with `venv`. On Ubuntu 24.04:

```sh
sudo apt install g++-13 cmake python3-venv libasound2-dev libfontconfig1-dev libfreetype-dev libx11-dev \
  libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev libxrender-dev libegl-dev
scripts/setup.sh
cmake --preset release && cmake --build --preset release && ctest --preset release
```

The first build downloads JUCE and Catch2 at fixed versions.

## Licence
[AGPLv3](LICENSE). Third-party software: [THIRD_PARTY.md](THIRD_PARTY.md).
