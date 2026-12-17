# TommyGrand

Acoustic pianos as one VST3 plug-in for Windows 11. **Salamander Grand**, a Yamaha C5
sampled in full: 16 strengths, to the end of the ring, with pedal, half pedal, sostenuto and soft pedal. Beside it three light pianos
with a sampled attack (from ToneWerk), and ten voicings of one modelled grand, a fork of
[Resonant Grand](https://github.com/cyrcule/ResonantGand). GPL-3.0-or-later as a whole. Nothing to download, no account.

**Load, share of real time (Ryzen 9 5950X, 48 kHz, blocks of 256, 2026-12-17):** Salamander Grand about 1 % of one core with 24
keys held, 5 % in a storm of 500 notes a second under the pedal; the light pianos 2-5 %. The modelled
grand is heavy whatever is played, since every string is always coupled to the board: about 40-70 % of the time on four cores, single
blocks over 100 % when many keys are struck at once. That can crackle live. It suits rendering to file; play the sampled ones.

## Building

From `instruments/`, with what `common/README.md` lists:

```
pwsh -File common\build.ps1 piano\TommyGrand -Test
```

**Upright Piano** is the Upright Piano KW (a Kawai, CC0) in the same player: two strengths, blended by the touch. Its samples lie in
`../UprightPianoKW` (32 MB, from freepats.zenvoid.org, 2022-02-21) and become `upright.pack` (128 MB).

**Sympathetic** (STRINGS) is how much the undamped strings ring along, most with the pedal down. -100 % is off.

The samples lie beside this folder, in `../SalamanderGrandPiano` (750 MB):
`git clone https://github.com/sfzinstruments/SalamanderGrandPiano`, commit `3382bf9`. The first build makes them into one file,
`salamander.pack` (1.3 GB, half a minute; Python with NumPy, ffmpeg), which lies in the plug-in's folder under `Contents/Resources`. It
is mapped into memory once for all instances. The first build also computes the soundboard, about 40 s. `engine/grand` is Resonant Grand's model,
`engine/grand_engine.cpp` joins it to the shell (`../../common`), `product/Product.cpp` is the panel. Credits: `CREDITS.md`.
