# TommyPiano

It was TommyGrand until 2026-12-18. That name stays inside, as `Product::name`: projects keep their settings by it, and user
presets lie in `Documents/TommyGrand/Presets`. The plug-in code `TmGr` stays too, so hosts know it as the same plug-in.

Acoustic pianos on the shared shell. The name is provisional. The directions, the bar ("good enough") and the rules for all our
instruments are in `../../elpiano/TommyEPiano/CLAUDE.md`; the shell's rules in `../../common/CLAUDE.md`.

- **Salamander Grand is the piano** (the user, 2026-12-17: "we need a working piano"; size does not matter on a modern PC). It comes
  first and is what a new instance plays.
- **The light grands are out** (the user, the same day). Only Upright Light stays, for honky-tonk and felt.
- **The modelled grands are back** (the user, 2026-12-24: on studio monitors they sound more like a piano than the sampled one, and
  pianists will hear it), as instruments and presets at the end. `engine/grand` is Resonant Grand (MIT) with two layers of our own
  on top, the CPU changes and the MSVC port: `engine/grand/README.md` says what they are and how to take in a new upstream version.
  Nothing else in `engine/grand` is changed; the CPU changes are made and measured on the branch `cpu-experiments` of
  `../ResonantGand-cpu` first. After a change there, run `[grand]` and, by hand, `[.grandcpu]`.
- `engine/sampled_engine.cpp` is written for this plug-in.
- Two neighbouring strengths are blended, which works only because the `tools/make_*.py` lay them in phase. After a change there, run
  `[sampled]`.
- The preset numbers stand in the JJazzLab fork's voice table: new presets go at the end.
