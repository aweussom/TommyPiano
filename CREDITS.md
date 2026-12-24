# TommyPiano: credits and licences

TommyPiano as a whole is under the GNU General Public License, version 3 or later (`../../common/LICENSE`).

The repository began as a fork of [Resonant Grand](https://github.com/cyrcule/ResonantGand) by Nefoxya (MIT, `LICENSE`).

**Modelled grands (Concert to Brass): Resonant Grand's physical model by Nefoxya, MIT** (`engine/grand`, with `LICENSE` beside it).
Changed: three changes that make it cheaper to run, and AVX2 intrinsics for MSVC (`engine/grand/README.md`).

Panel, effects and the light upright's engine: [ToneWerk](https://github.com/Michi71/ToneWerk) by Michi71 (GPL-3.0-or-later).
Framework: [JUCE](https://juce.com) (AGPLv3). Font: [Inter](https://github.com/rsms/inter) by Rasmus Andersson (SIL Open Font License 1.1).

**Salamander Grand: Salamander Grand Piano V3 by Alexander Holm, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)**, from the
FLAC edition by kinwie ([sfzinstruments](https://github.com/sfzinstruments/SalamanderGrandPiano)). Changed: cut, put in phase, levels
and tuning smoothed, 16 bits (`tools/make_salamander.py`). This credit must go with every copy of the plug-in.

**Electric Grand CP80: Yamaha CP80 by Greg Sullivan, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)**, from
[GregSullivan.E-Pianos](https://github.com/sfzinstruments/GregSullivan.E-Pianos), SFZ by kinwie. Changed: put in phase, levels and tuning
smoothed, the notes prolonged past the end of the files, 16 bits (`tools/make_pack.py`). This credit must go with every copy of the plug-in.

**Upright Piano and Upright Dark:** "Upright Piano Nr. 1" and "Upright Piano" from [VSCO 2 Community Edition](https://github.com/sgossner/VSCO-2-CE) by Versilian Studios,
[CC0](https://creativecommons.org/publicdomain/zero/1.0/). Changed as the CP80 (`tools/make_pack.py`). Chosen by ear over the Kawai, 2026-12-18.

**Upright Light:** "Upright Piano KW" by Gonzalo and Roberto for
[FreePats](http://freepats.zenvoid.org/Piano/acoustic-grand-piano.html#UprightKW), [CC0](https://creativecommons.org/publicdomain/zero/1.0/).
