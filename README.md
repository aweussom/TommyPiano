# TommyPiano

**[Download TommyPiano for Windows (TommyPiano-Setup.exe, 880 MB)](https://github.com/aweussom/TommyPiano/releases/latest/download/TommyPiano-Setup.exe)**,
or [all the Tommy instruments at once](https://github.com/aweussom/TommyCommon/releases/latest/download/TommyInstruments-Setup.exe) (a small installer that lets you tick the ones you want and fetches them).
Windows 10 or 11, 64-bit; it installs the VST3 plug-in where every host looks for it. Windows may say the installer is from an
unknown publisher (it is not code-signed): click *More info*, then *Run anyway*. Uninstall it under *Settings > Apps*.

Acoustic pianos and an electric grand as one VST3 instrument for Windows 11. GPL-3.0-or-later.

- **Salamander Grand**, a Yamaha C5 sampled in full: 16 strengths, to the end of the ring, with pedal, half pedal, sostenuto, soft
  pedal and the ring of the undamped strings (**Sympathetic**; -100 % is off).
- **Upright Piano**, VSCO's Upright Nr. 1: three strengths, blended by the touch, two takes of each in turn.
- **Upright Dark**, VSCO's other upright: darker and rounder, three strengths.
- **Upright Light**, a Kawai with computed strings, so it can be detuned (honky-tonk) and softened (felt).
- **Electric Grand CP80**, a Yamaha CP80 from its pickups: four strengths, blended by the touch.
- **Ten modelled grands** (Concert, Studio, Velvet, Chamber, Stage, Gallery, Nocturne, Walnut, Session, Brass): the physical model of
  [Resonant Grand](https://github.com/cyrcule/ResonantGand), no samples. Hammers, strings, soundboard and air are computed as you
  play, so it answers the touch and the pedal as a piano does. It takes about one CPU core while it sounds (spread over up to four),
  where the sampled pianos take next to nothing, and little when it is at rest.

**What it is for.** It was made for playing along with the styles of the most famous arranger keyboard (and of its older siblings) in a fork of
[JJazzLab](https://github.com/jjazzboss/JJazzLab): the pianos those styles ask for most, at one level with the other Tommy instruments, chosen by program change or by name. It is an ordinary VST3 plug-in, though, and plays in any host, for anything.

## Installing

The plug-in is the folder `TommyPiano.vst3` (1.6 GB), with everything inside: no runtime, sample library or other file is needed.
`build.ps1 <folder> -Install` copies it to `%LOCALAPPDATA%\Programs\Common\VST3`. For another PC, copy the whole folder to the same place there,
not only the file of the same name inside it.

## Playing

Every control can be learned to a MIDI controller: right-click it. The panel has presets, reverb and an effect chain. CC11 is expression.

**Factory presets (24), with their MIDI program numbers from 0:** 0 Salamander Grand, 1 Salamander Room, 2 Salamander Hall, 3 Salamander Soft, 4 Salamander Bright, 5 Upright Piano, 6 Upright Room, 7 Upright Honky-Tonk, 8 Upright Felt, 9 CP80, 10 CP80 Chorus, 11 CP80 Bright, 12 Upright Dark, 13 Upright Dark Room, 14 Concert Grand, 15 Studio Grand, 16 Velvet Grand, 17 Chamber Grand, 18 Stage Grand, 19 Gallery Grand, 20 Nocturne Grand, 21 Walnut Grand, 22 Session Grand, 23 Brass Grand.

A program change loads one only when the parameter **MIDI Program Change** is on. It is off from the start and is found in the host's parameter list.

Load: about 1 % of one core in normal playing, 5 % in a storm of 500 notes a second under the pedal (Ryzen 9 5950X, 48 kHz, blocks of 256,
2026-12-17).

## Building

The folder belongs in `instruments/piano/`, beside `instruments/common`, which has the panel, the effects and the build script. From `instruments/`, with what
`common/README.md` lists:

```
pwsh -File common\build.ps1 piano\TommyPiano -Test
```

The recordings lie beside this folder. The first build makes each set into one file in the plug-in's folder under `Contents/Resources`
(Python with NumPy, and ffmpeg); it is mapped into memory once for all instances.

| Folder | From | Becomes |
|---|---|---|
| `../SalamanderGrandPiano` (750 MB) | `git clone https://github.com/sfzinstruments/SalamanderGrandPiano`, commit `3382bf9` | `salamander.pack`, 1.3 GB |
| `../../../ext/vsco2ce/VSCO-2-CE-1.1.0/Keys/Upright Nr1` | VSCO 2 CE 1.1.0, github.com/sgossner/VSCO-2-CE | `upright.pack`, 278 MB |
| `../../../ext/vsco2ce/VSCO-2-CE-1.1.0/Keys/Upright Piano` | the same | `upright2.pack`, 255 MB |
| `../UprightPianoKW` (32 MB) | freepats.zenvoid.org, 2022-02-21 | the Upright Light's bank (in the repo); `tools/make_pack.py upright_kw` |
| `../GregSullivan.E-Pianos` (CP80: 11 MB) | `git clone https://github.com/sfzinstruments/GregSullivan.E-Pianos` | `cp80.pack`, 314 MB |

`product/Product.cpp` is the panel and the presets.

Open work: `TODO.md`. Tried and dropped: `TODONT.md`. Credits: `CREDITS.md`.

## Privacy policy

This program will not transfer any information to other networked systems unless specifically requested by the
user or the person installing or operating it.

`tools/pack_vorbis.py <in.pack> <out.pack>` makes a copy of a pack with Ogg Vorbis inside (q2, about a twentieth of the size), for a small installation:
the engine decodes it into memory when the piano is loaded.
