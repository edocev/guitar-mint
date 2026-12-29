# 1. C++20, JUCE 9 and AGPLv3

Date: 2026-12-29. Status: accepted.

**Decision.** JUCE 9.0.7 for devices, MIDI and UI; CMake; Catch2 3.16.1. The project is open source under AGPLv3, one of the two licences JUCE offers.

**Why.** JUCE covers audio devices, MIDI and UI, and keeps VST3 possible. AGPLv3 costs nothing and suits a public project.

**Rejected.** Growing the earlier Python/C prototype: quicker, but a poor fit for reorderable chains, MIDI and VST3.

**Consequences.** Anyone who shares a modified version must share its source. Every dependency and bundled audio file must be compatible with AGPLv3.
