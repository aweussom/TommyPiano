# TommyGrand

Acoustic pianos as one VST3 plug-in for Windows 11. GPL-3.0-or-later. Nothing to download, no account.

- **Salamander Grand**, a Yamaha C5 sampled in full: 16 strengths, to the end of the ring, with pedal, half pedal, sostenuto, soft
  pedal and the ring of the undamped strings (**Sympathetic**; -100 % is off).
- **Upright Piano**, a Kawai in a living room: two strengths, blended by the touch.
- **Upright Light**, the same Kawai with computed strings, so it can be detuned (honky-tonk) and softened (felt).
- **Electric Grand CP80**, a Yamaha CP80 from its pickups: four strengths, blended by the touch.

**Load, share of one core (Ryzen 9 5950X, 48 kHz, blocks of 256, 2026-12-17):** about 1 % in normal playing, 5 % in a storm of 500
notes a second under the pedal.

## Building

From `instruments/`, with what `common/README.md` lists:

```
pwsh -File common\build.ps1 piano\TommyGrand -Test
```

The recordings lie beside this folder. The first build makes each set into one file in the plug-in's folder under `Contents/Resources`
(Python with NumPy, and ffmpeg); it is mapped into memory once for all instances.

| Folder | From | Becomes |
|---|---|---|
| `../SalamanderGrandPiano` (750 MB) | `git clone https://github.com/sfzinstruments/SalamanderGrandPiano`, commit `3382bf9` | `salamander.pack`, 1.3 GB |
| `../UprightPianoKW` (32 MB) | freepats.zenvoid.org, 2022-02-21 | `upright.pack`, 128 MB |
| `../GregSullivan.E-Pianos` (CP80: 11 MB) | `git clone https://github.com/sfzinstruments/GregSullivan.E-Pianos` | `cp80.pack`, 314 MB |

`product/Product.cpp` is the panel and the presets. Credits: `CREDITS.md`.
