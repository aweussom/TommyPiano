# engine/grand: Resonant Grand, with our CPU changes

The physical model of [Resonant Grand](https://github.com/cyrcule/ResonantGand) by Nefoxya (MIT, `LICENSE` here), from upstream commit
`1f0ba8f` (v12.1.0, 2026-12-16): `include/grand/*.hpp` are the three headers here, `src/` is `src/`, `model/` is `model/`.

Two layers of changes lie on top, both only in `src/`:

1. **Cheaper to run** (kept as commits on the branch `cpu-experiments` of our clone, `piano/ResonantGand-cpu`, in upstream's own form
   for GCC, so they can be shown to upstream and measured against it):
   - a key at rest with under 1e-12 J left sleeps until a strike or its damper wakes it (`LOD_SLEEP`, `LOD_WAKEALL`);
   - a string whose tension modulation is under 1e-5 skips the quadratic longitudinal projection (`LOD_AXIAL`, `LOD_AXIAL_DROP`);
   - a key whose damper is seated and that nobody touches runs its first two mode groups per string and no longitudinal part
     (`exp_::get() & 1`; here a constant, on the branch the environment variable `GRAND_EXP`).
2. **MSVC**: `wire_simd.hpp` and the loops that used GCC's vector types and `#pragma omp simd` are written as AVX2 and FMA
   intrinsics (commit `8bb5a35` here). Same lanes, same order. Without it MSVC's build is four to five times slower.

Measured 2026-12-24, Live quality (24 partials, compact bridge), Chopin's Prelude 20 (92 s) and Grieg's Kobold (87 s):
GCC on one thread 117.8 and 126.8 s before, 79.2 and 80.5 s after; this plug-in on four threads 36 and 43 s. Against upstream's
output the difference lies 36 and 30 dB under the music, all of it from the seated keys.

**When upstream changes** (a daily check runs in the working session; v13 is announced as new maths): merge upstream into
`cpu-experiments`, measure there, then merge its `src/` here over this one with the MSVC layer on top
(`git merge-file ours upstream-base msvc-port`, as on 2026-12-24).
