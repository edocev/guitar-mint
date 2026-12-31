# Status

Updated: 2026-12-31

## Now
The app works from end to end on the computer it was written with. Guitar mode, mic mode, eight pedals, four amps (one for bass),
three cabinets, own captures and speaker recordings, tuner, saved presets, panel icon, start with the computer.
**Nobody has listened to it yet.** Everything below is measured, not heard.

The bass amp is on branch `bass`. How it was made: `docs/decisions/0007-bass.md`.

In guitar mode other programs are heard through the app, with their own volume: `docs/decisions/0008-music-while-playing.md`.

- `src/app/Sound` joins the window, the settings on disk and the engines. `src/app/audio/Session` owns the sound card.
- Files: `~/.config/guitar-mint/settings.json` and `sounds.json`. `RIG_CONFIG=<folder>` uses another folder.
- `scripts/install.sh` puts the app in the user's menu.
- `tools/card-check` streams silence through the real card. `tools/render <folder>` measures presets and writes WAV files.

## Measured
- Delay shown: 8.0 ms at 48 kHz with 128 samples, 4.0 ms with 64. Calculated from the buffers, not measured with a cable.
- Time used per block: typical presets 4 to 7%, everything on 10.5%, a standard capture 27 to 30%.
- Presets are within 2 dB of each other.
- Tested on the real card: start, quit, `kill`, crash and restart, the virtual mic vanishing, a second launch, closing to
  the panel. The default mic and speakers came back each time.

## Not verified yet
- The sound itself: `docs/LISTENING.md`.
- A real call with "Processed mic", "Hear myself", and unplugging the card while playing.
- The questions and menus of the panel icon were not clicked by a test.
- PipeWire, other interfaces, other desktops.
- CI has never run, because the repository is not published. RealtimeSanitizer runs only there. Locally a test counts
  memory requests while playing, and finds none.

## Next step
1. The listening checklist, and fixing what it finds.
2. 30 minutes of playing without a dropout.
3. Publishing, once approved. The name is Guitar Mint (`RIG_PRODUCT_NAME` in `CMakeLists.txt`). Whether anyone else
   uses that name has not been checked.

## Known issues
- After a crash, calls hear silence until the app starts again, and after a crash in guitar mode so do the speakers.
  See ADR 0006 and 0008.
- Switching back to a capture may let through a little of the last note played with it, as it has no quick reset.
- A damaged capture is refused with a message. A WaveNet file made to lie about its size on purpose could still crash
  the app, as the library reads its numbers before it counts them. Worth reporting to its authors.
- Captures play only at the sample rate they were made for.
- On processors without AVX2 captures may be too slow. There is no ARM version of the fast path.
- JUCE's helper tool must be built with our compiler, not the system default. Handled in `cmake/Dependencies.cmake`.
- JUCE cannot blur what is behind a menu, so menus are solid dark instead of the mockup's smoked glass.
- Animations are turned off only by `--calm`. Following the desktop's reduced motion setting is still to do.
