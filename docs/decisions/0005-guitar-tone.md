# 5. Built-in amps, and captures of real ones

Date: 2026-12-29. Status: accepted.

**Decision.** Three amps and two cabinets are our own code. The fourth amp plays the user's `.nam` file with
[NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore), and the third cabinet plays the user's
speaker recording (WAV, AIFF or FLAC, the first 0.1 s at most).

**Why.** The app sounds complete without downloading anything, and captures are there for those who want one exact amp.
NAM Core is MIT, reads every kind of file, and is what the captures are made with.

**Cost**, as a share of the time available, on a laptop from 2020 at 48 kHz and 64 samples:

| | Average | Worst block |
|---|---|---|
| Built-in amp with a typical preset | 4 to 7% | |
| Everything on | 10.5% | 18% |
| Standard capture (A1) | 27 to 30% | 47 to 69% |
| New small capture (A2) | 9 to 14% | |

**Limits.**
- A capture plays only at the sample rate it was made for, nearly always 48 kHz. The app says so instead of resampling.
- [TONE3000](https://www.tone3000.com/api/terms), the large capture library, forbids bundling its content without
  written permission. Users load the files they download.
- Anything we bundle must be captured by us or carry a licence that allows it.
- On processors without AVX2 captures need far more time. `RIG_AVX2` is chosen by the computer that builds.
