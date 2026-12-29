# 4. Pinned, verified dependencies

Date: 2026-12-29. Status: accepted.

**Decision.** Dependencies are downloaded by commit, checked by SHA-256 and shared by all presets in `.deps/` (`cmake/Dependencies.cmake`). JUCE is compiled once into `rig_juce`, so our strict warnings apply only to our code.

**Why.** Reproducible builds, no large submodules, and faster sanitizer builds.
