# Status

Updated: 2026-12-29

## Now
The approved design runs as a real JUCE interface: pedalboard, four amps, mic desk, tuner, settings, undo, presets,
keyboard. It makes no sound yet, and says so. Run with `--demo` to see meters, lamps and valves move, `--calm` for no
animation.

- `src/app/RigModel` holds every sound setting, preset and undo step. It has no JUCE, so the sanitizers test it.
- `src/ui/MainView` is drawn at 1264 x 842 and scaled by the window. Heavy drawing is cached in `ui/Picture`.
- `tests/ui/InterfaceTest.cpp` presses the real controls. `RIG_SHOTS=<folder>` saves pictures of every screen.

Verified locally: `debug` and `release` (all tests), `asan`, lint, format. The realtime review found no faults.
Design rules: `docs/design/DESIGN.md`. Reference: `docs/design/mockup.html`. Tone proposal: ADR 0005.
The app must work with any audio interface. The earlier prototype app is retired only once this one matches it.

## Not verified yet
- CI has never run, because the repository is not published. RealtimeSanitizer runs only in CI, so it is unproven too.
- Interface tests send events to the controls directly, not through the window system.

## Next step
1. Approval of the interface.
2. Phase 2, sound. It starts with realtime priority: the default user limits allow none.
3. Before amps: approval of Neural Amp Modeler (ADR 0005), then a CPU benchmark.
4. Before publishing: choose the public name (`RIG_PRODUCT_NAME` in `CMakeLists.txt`). Avoid "Guitar Rig", an existing
   commercial product.

## Known issues
- JUCE's helper tool must be built with our compiler, not the system default. Handled in `cmake/Dependencies.cmake`.
- Settings are shown but disabled until sound exists. Saved presets last only until the app closes.
- JUCE cannot blur what is behind a menu, so menus are solid dark instead of the mockup's smoked glass.
- Animations are turned off only by `--calm`. Following the desktop's reduced motion setting is still to do.
