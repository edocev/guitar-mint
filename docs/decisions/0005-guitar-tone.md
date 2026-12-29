# 5. Real amp tones through Neural Amp Modeler files

Date: 2026-12-29. Status: proposed. Needs approval before any dependency is added.

**Proposal.** The Amp pedal loads two files: a `.nam` capture of a real amp and an impulse response (IR) of a speaker cabinet.

| Need | Candidate | Licence |
|---|---|---|
| Amp captures | [NeuralAudio](https://github.com/mikeoliphant/NeuralAudio) or [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) | MIT |
| Speaker IRs | [FFTConvolver](https://github.com/HiFi-LoFi/FFTConvolver) | MIT |
| Klon-style overdrive | [KlonCentaur](https://github.com/jatinchowdhury18/KlonCentaur) as reference | BSD-3-Clause |
| Other pedal circuits | [chowdsp_wdf](https://github.com/Chowdhury-DSP/chowdsp_wdf) building blocks | BSD-3-Clause |

**Limits.**
- [TONE3000](https://www.tone3000.com/api/terms), the large capture library, forbids bundling its content without written
  permission. Users can load files they download. In-app browsing is possible later under its API terms.
- Anything we bundle must be captured by us or carry a licence that allows it.
- Avoid copying GPLv3-only code (BYOD, some chowdsp modules) unless the licence mix with AGPLv3 is checked.

**Open questions.** CPU cost on a modest laptop at 64 samples: benchmark both amp libraries before choosing.
