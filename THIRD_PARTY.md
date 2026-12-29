# Third-party software

Downloaded at build time, not stored in this repository.

| Name | Version | Licence | Used for |
|---|---|---|---|
| [JUCE](https://github.com/juce-framework/JUCE) | 9.0.7 | AGPLv3 (its commercial option is not used) | Application |
| [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) | commit 98e6836 | MIT | Amp captures |
| [Eigen](https://gitlab.com/libeigen/eigen) | commit bc3b398 | MPL-2.0 | Matrix maths for the captures |
| [nlohmann/json](https://github.com/nlohmann/json) | bundled with NeuralAmpModelerCore | MIT | Reading `.nam` files |
| [RNNoise](https://github.com/xiph/rnnoise) | 0.2 | BSD-3-Clause | Noise filter for the mic, with its trained model |
| [Catch2](https://github.com/catchorg/Catch2) | 3.16.1 | BSL-1.0 | Tests only |

JUCE bundles further libraries, listed in its `JUCE.spdx.json`.

Used from the system: ALSA (LGPL-2.1), libpulse (LGPL-2.1), libdbus (AFL-2.1 or GPL-2.0), and what JUCE needs.

Stored in this repository, in `assets/fonts/`:

| Name | Licence | Used for |
|---|---|---|
| Sofia Sans, Condensed and Extra Condensed | SIL OFL 1.1 | All lettering |
