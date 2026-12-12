# Credits

Tiberium Beats is free software under the GNU GPL v3.0 or later.

## Code we use

| Project | License | Used for |
|---|---|---|
| [Oboe](https://github.com/google/oboe) | Apache 2.0 | Low-latency audio output on Android |
| Jetpack Compose, AndroidX | Apache 2.0 | The app's screens |
| kotlinx.serialization, kotlinx.coroutines | Apache 2.0 | Saving beats, background work |

## Sounds

All built-in drum sounds are synthesized in code by the app. No sample files are included yet.
When sample packs are added, each one is listed here with its license.

## Methods

- Loudness measurement follows ITU-R BS.1770-4 (K-weighting, gating).
- Filters use the formulas from Robert Bristow-Johnson's Audio EQ Cookbook.
- Hi-hat oscillator ratios follow the classic analog drum machine design.
