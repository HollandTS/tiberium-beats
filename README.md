# Tiberium Beats

A simple music maker for Android. You build a loop first, one thing at a time,
then turn it into a song and export it ready to publish.

**Status: Phase 1, the drum sequencer.**

## What works now

- FL Studio style step sequencer: 8, 16 or 32 steps, tap to add a hit, drag to paint
  or erase, hold a step to set its velocity and chance to play
- Quick fills per row: all, every 2, every 4, every 8, off-beats, invert, clear
- 8 synthesized drum sounds (kick, snare, clap, closed and open hat, two toms, metal perc)
  with pitch, length, tone and drive, plus your own samples (WAV, MP3, OGG, FLAC, M4A)
- Kits (808 Dark, Industrial, Breakbeat) and starter beats
- Swing, tap tempo, mute and solo, undo
- Master chain on every sound: low cut, mono bass, air, glue compressor, soft clipper
  and a true-peak limiter (-1 dBTP)
- Export of the whole song as WAV (24-bit 48 kHz or 16-bit 44.1 kHz), matched to
  -14 LUFS (streaming) or -9 LUFS (loud), saved to Music/Tiberium Beats
- Beats save themselves; you can keep many beats

Coming next: keyboard and synth, mic recording, song timeline, effects per track,
stutter effects, more export formats. See the plan.

## How it is built

- `engine/`: the sound engine in C++17. No Android code, so it is tested on a normal
  computer: `cmake -S engine -B build && cmake --build build && build/tb_tests`
- `android/`: the app in Kotlin with Jetpack Compose. It talks to the engine over JNI
  and plays sound with [Oboe](https://github.com/google/oboe).
- GitHub Actions runs the engine tests and builds the APK on every push.

Build the APK yourself: install the Android SDK and NDK, then `cd android && ./gradlew assembleRelease`.

## License

GNU General Public License v3.0 or later. See `LICENSE` and `CREDITS.md`.
