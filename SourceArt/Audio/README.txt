Escape the Dungeon - Original Generated Audio

Provenance: Original deterministic mathematical synthesis by Codex for this project.
No downloaded media, sampled recordings, third-party sounds, or external source assets.
Synthesizer: work/audio_generation/generate_audio.py (Python standard library only).
PCM WAV, mono, signed 16-bit little endian, 44100 Hz, uncompressed.
Effects have smooth attack/release envelopes and silent first/last samples.
Moderate peak levels leave mixing headroom; no full-scale clipped samples.

VERIFIED FROM WRITTEN WAV FILES:
File             Seconds  Frames   Peak FS   Peak dBFS  RMS dBFS
Pickup.wav         0.30   13230   0.23999     -12.40    -24.30
Door.wav           0.40   17640   0.22000     -13.15    -24.35
Lever.wav          0.25   11025   0.22000     -13.15    -26.94
Attack.wav         0.18    7938   0.19000     -14.42    -25.02
Hurt.wav           0.20    8820   0.25000     -12.04    -22.20
Checkpoint.wav     0.70   30870   0.23999     -12.40    -24.98
Win.wav            1.30   57330   0.25998     -11.70    -26.98
Lose.wav           0.80   35280   0.20999     -13.56    -25.15
Ambience.wav      12.00  529200   0.07501     -22.50    -31.47

AMBIENCE LOOP:
All component frequencies and amplitude modulation are exactly periodic over 12 s.
Loop the entire Ambience.wav from sample 0 through frame 529199, with no inserted gap.
No crossfade is necessary. Do not add leading/trailing silence or trim the loop.
Unreal: enable Looping on the Sound Wave (or a looping Sound Cue Wave Player).
Use a single instance as a 2D background bed. Suggested volume multiplier: 0.5 to 1.0.
Use an optional 0.5-1 second fade when starting/stopping playback, not on each loop.
Loop boundary step: 0.00057983 FS; largest internal step: 0.00094604 FS.

CHECKS: WAV headers, exact frame counts/durations, all peaks, no full-scale samples,
silent effect endpoints, and ambient boundary within ordinary adjacent-sample variation: PASS.
Auditory playtest/in-game mix balance remains to be checked in the target game.

SHA-256:
4ae3c3a1e4b2e954690850f5fd1282ca92e3578331245e8d51c3991a32163310  Pickup.wav
05a54baf3c3b2cad0220d932ab128675ecd7fbc9d95f5129113a39e277cd12a9  Door.wav
5b9d7b81c7734e60a744e2745af13bde143634fc7676d907ad41191d4c14146f  Lever.wav
d8b86ea1e15f05ba8cb3706dbc38790b9ac74d3a66dc12bf5d41773c7d53f885  Attack.wav
79dafcd5df52b4ec821a8381ad43e8e4fe572ed0082eb2654d3396e44144f37f  Hurt.wav
95b041fbef00b43a4e91bfa0f19ae63fdf8e9f2a8f86c78eff6a66c0b012f554  Checkpoint.wav
9e256e559fc81ce67d2920ef912c098eba717004dbdef34712e61c26f8162389  Win.wav
8d30135358d535e7dfb131ab5bb40d9a4a18bfdca33fa19b09b7a6724504b9f0  Lose.wav
3b4826139f70c6b5e72f0ba98d145507eae16439267032f128010f9ea0640005  Ambience.wav
