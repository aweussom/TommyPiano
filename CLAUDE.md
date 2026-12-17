# TommyGrand

Acoustic pianos: a fork of Resonant Grand (2026-12-17, from its branch `bypass-note`, `d6e6448`; branch `tommy`, remote `upstream`)
with a fully sampled grand of our own making and ToneWerk's three light pianos beside it. The name is provisional. The directions, the bar ("good enough") and the rules for
all our instruments are in `../../elpiano/TommyTines/CLAUDE.md`; the shell's rules in `../../common/CLAUDE.md`.

- `engine/grand` is Resonant Grand's model. Ours there: `wire_simd.hpp` and a few lines of `piano.cpp` and `board.cpp` are AVX2
  intrinsics for MSVC. **Do not change the order of the sums:** the result feeds the next sample.
- **Salamander Grand is the piano** (the user, 2026-12-17: "we need a working piano"; size does not matter on a modern PC). It comes
  first and is what a new instance plays.
- `engine/sampled_engine.cpp` is written for this plug-in. Nothing is copied from the host sampler in the main repo: that code
  has no licence yet, and this plug-in is GPL-3.
- Two neighbouring strengths are blended, which works only because `tools/make_salamander.py` lays them in phase. After a change
  there, run `[sampled]`.
- Build with `GRAND_DETAILED=1`: the coarse soundboard is silent at 44.1 kHz.
- It runs on up to four threads (upstream's number), with 24 partials and the 16-point bridge, what Resonant Grand calls "Live".
- Its output saturates, so a level goes after the engine (`trimDb`), not into `Settings::gain`.
- The controls act on top of a voicing; all at 0 is the voicing as made.
