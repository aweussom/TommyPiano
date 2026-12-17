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

## The modelled grand on one thread, or as the default

**Verdict: no.** 131 % of real time on one core of a Ryzen 9 5950X (2026-12-17), so it cannot keep up. Two threads 76 %, three 54-74 %,
four 45-49 % on average. 16 partials instead of 24 gain little (122 %). No single hot spot: strings 30 %, board 28 %, the strings'
tension 25 %, air 6 %.

## Leaving the loops to MSVC's `omp simd`

**Verdict: no.** 300 % of real time; the same loops written with AVX2 intrinsics 131 %.

## Level through Resonant Grand's own gain

**Verdict: no.** The modelled voices are about 10 dB below the sampled ones, but the engine's output stage saturates, so a higher gain
would colour loud chords. The trim comes after it.

## The upright's loops as the SFZ has them

**Verdict: no.** The level of a loop is constant, so a held note would never end. `tools/make_upright.py` writes them out with the decay
the note had before: C3 falls from -31 to -80 dB in ten seconds (2026-12-17).

Build and shell: `../../common/TODONT.md`.
