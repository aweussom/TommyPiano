# TommyGrand

Acoustic pianos on the shared shell. The name is provisional. The directions, the bar ("good enough") and the rules for all our
instruments are in `../../elpiano/TommyTines/CLAUDE.md`; the shell's rules in `../../common/CLAUDE.md`.

- **Salamander Grand is the piano** (the user, 2026-12-17: "we need a working piano"; size does not matter on a modern PC). It comes
  first and is what a new instance plays.
- **The light and the modelled grands are out** (the user, the same day). Only Upright Light stays, for honky-tonk and felt. The
  modelled grand with its AVX2 port for MSVC is in commit `d16bed0`.
- `engine/sampled_engine.cpp` is written for this plug-in. Nothing is copied from the host sampler in the main repo: that code
  has no licence yet, and this plug-in is GPL-3.
- Two neighbouring strengths are blended, which works only because the `tools/make_*.py` lay them in phase. After a change there, run
  `[sampled]`.
- The preset numbers stand in the host's voice table: new presets go at the end.
