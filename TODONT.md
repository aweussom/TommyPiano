# Tried, or looked at, and not done

## VCSL Keys as the piano

**Verdict: no** (the user, 2026-12-17). CC0, but two to four strengths where Salamander has 16, and the makers say themselves that most of
the pianos "have had rough lives in practice rooms and rehearsal halls".

## Blending strengths without laying them in phase

**Verdict: no.** Neighbours lie up to 20 ms apart in the files. With eight bass pairs out of phase the level of A1 jumped by 3.7 dB from one
strength to the next; in phase (correlation 0.96-1.00 up to B5) every step is 0 to 1.1 dB. From C6 the strengths do not stay in phase,
so there the nearest one plays alone.

## Keeping the samples in 24 bits

**Verdict: no.** 1.9 GB against 1.3. The recordings end near -100 dBFS, and each file is stored at full scale.

## The modelled grand, and the light grands

**Verdict: no** (the user, 2026-12-17). The modelled one took 40-70 % of real time on four cores and could not keep up on one (131 %), with
AVX2 intrinsics; MSVC's own `omp simd` gave 300 %. The sampled grand takes 1 % and sounds better. Code and details: commit `8bb5a35`.

**Update 2026-12-24: the modelled grands are back; the light grands stay out.** The user compared them on studio monitors: every
modelled render sounded "more piano" than Salamander, and pianists will hear it. With three CPU changes (sleeping keys, the gated
longitudinal projection, reduced seated keys; `engine/grand/README.md`) one thread now keeps up: Chopin's Prelude 20 (92 s) renders
in 79 s and Grieg's Kobold (87 s) in 80.5 s with GCC, where they took 117.8 and 126.8 s; this plug-in on four threads takes 36 and
43 s. After the last key the cost falls to under a fifth within seconds, where it ran on in full for 10 to 16 s. What stays true:
it is some fifty times dearer than the sampled grand, so Salamander is still what a new instance plays.

## The upright's loops as the SFZ has them

**Verdict: no.** The level of a loop is constant, so a held note would never end. `tools/make_pack.py` writes them out with the decay
the note had before: C3 falls from -31 to -80 dB in ten seconds (2026-12-17).

## The CP80 recordings as they end

**Verdict: no.** They are cut 10 to 30 dB under the strike (A#1 after 5 to 10 s), so a held note would stop dead. `go_on` in
`tools/make_pack.py` repeats the last second where it fits the waveform, weaker each time: A#1 falls 38 dB in 19 s, and the largest rise
between two quarters of a second is 1.7 dB (2026-12-17).

Build and shell: `../../common/TODONT.md`.
