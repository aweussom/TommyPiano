# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes salamander.pack, what engine/sampled_engine.cpp plays, from the Salamander Grand Piano's FLAC files.

  python tools/make_salamander.py <SalamanderGrandPiano folder> <salamander.pack>

Needs NumPy and ffmpeg on the build machine. What it does to the recordings, and why (measured 2026-12-17):
- Starts: the sound sets in 3 to 32 ms into the files. Every strike is cut to 3 ms before it, and the 16 strengths of a note are laid
  in phase with each other, so the player can blend two of them.
- Level: every strike's loudness is measured; a curve smoothed over the keys is stored beside it, at most 3 dB from the recording.
- Tuning: a smooth stretch curve. The recordings wander by 5 cents between neighbours and end at +60 at C8.
- 16 bits, every file at full scale: the recordings end near -100 dBFS, so nothing audible is lost against their 24 bits.
"""
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

for s in (sys.stdout, sys.stderr):
    s.reconfigure(encoding="utf-8", errors="replace")

RATE, PAD = 48000, 16
NOTE, RESONANCE, KEY_NOISE, PEDAL_DOWN, PEDAL_UP = range(5)
SEMITONE = {"C": 0, "D#": 3, "F#": 6, "A": 9}
ROOTS = list(range(21, 109, 3))
# the strength at the middle of each layer's range in the SFZ (Data/notes.txt)
CENTRES = [13, 30.5, 35.5, 40, 45, 48.5, 53.5, 60.5, 68.5, 76.5, 84.5, 92.5, 100.5, 108.5, 116.5, 124]
# cents from equal temperament: near the recordings' own, smooth, less extreme at the top
STRETCH = ([21, 36, 48, 60, 72, 84, 96, 108], [-13, -9, -4, 0, 2.5, 7, 17, 35])


def name(midi):
    return {v: k for k, v in SEMITONE.items()}[midi % 12] + str(midi // 12 - 1)


def read(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-threads", "1", "-i", str(path), "-ar", str(RATE), "-ac", "2", "-f", "f32le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).reshape(-1, 2)


def onset(x):
    m = np.abs(x).max(1)
    return int(np.argmax(m > m.max() * 10 ** (-30 / 20)))


def cents(x, midi):
    """The fundamental's distance from equal temperament; None where it is too weak to trust (the lowest notes)."""
    if midi < 30:
        return None
    y = x[2400:2400 + (1 << 17)].sum(1)
    n = 1 << 19
    spectrum = np.abs(np.fft.rfft(y * np.hanning(len(y)), n))
    f, bin_ = 440 * 2 ** ((midi - 69) / 12), RATE / n
    lo, hi = int(f * 0.96 / bin_), int(f * 1.045 / bin_)
    k = lo + int(spectrum[lo:hi].argmax())
    a, c, d = np.log(spectrum[k - 1:k + 2])
    return 1200 * np.log2((k + 0.5 * (a - d) / (a - 2 * c + d)) * bin_ / f)


def lag(a, b):
    """How many frames later b's waveform lies than a's, within 20 ms."""
    n = 1 << 17
    c = np.fft.irfft(np.conj(np.fft.rfft(a[:48000].sum(1), n)) * np.fft.rfft(b[:48000].sum(1), n))
    reach = 960
    c = np.concatenate([c[-reach:], c[:reach + 1]])
    return int(c.argmax()) - reach


def cut(x, start, floor_db=-96.0):
    """From `start`, with a 2 ms rise, to where it has sunk under the recording's noise, with a 50 ms fall."""
    x = x[max(0, start):].copy()
    blocks = len(x) // 2400
    level = 10 * np.log10((x[:blocks * 2400].reshape(blocks, -1) ** 2).mean(1) + 1e-20) if blocks else np.array([0.0])
    last = int(np.nonzero(level > floor_db)[0].max(initial=0)) + 1
    x = x[:max(last * 2400, min(len(x), 2400))]
    rise, fall = 96, min(2400, len(x) // 2)
    x[:rise] *= np.linspace(0, 1, rise, dtype=np.float32)[:, None]
    x[-fall:] *= np.linspace(1, 0, fall, dtype=np.float32)[:, None] ** 2
    return x


def main(source, target):
    samples = source / "Samples"
    noise = np.random.default_rng(1)
    entries = []  # kind, root, layer, low key, high key, tune, centre, level, aim, scale, offset, frames
    out = open(target.with_suffix(".tmp"), "wb")
    out.write(bytes(64 + 64 * 1024))

    def add(kind, root, layer, low, high, x, tune=0.0, centre=0.0, level=0.0, aim=0.0):
        peak = float(np.abs(x).max()) or 1.0
        scaled = x * (32700.0 / peak) + noise.random(x.shape, np.float32) - noise.random(x.shape, np.float32)
        data = np.zeros((len(x) + 2 * PAD, 2), "<i2")
        data[PAD:-PAD] = np.clip(np.rint(scaled), -32768, 32767)
        out.write(bytes(-out.tell() % 64))
        entries.append((kind, root, layer, low, high, tune, centre, level, aim, peak / 32700.0, out.tell() + PAD * 4, len(x)))
        out.write(data.tobytes())

    with ThreadPoolExecutor(4) as pool:
        levels = np.zeros((len(ROOTS), 16))
        strikes = []
        for i, root in enumerate(ROOTS):
            layers = list(pool.map(read, [samples / f"{name(root)}v{v}.flac" for v in range(1, 17)]))
            # silence before the file: some strikes begin so early that the cut would lie before its first frame
            layers = [np.concatenate([np.zeros((1200, 2), np.float32), x]) for x in layers]
            starts = [onset(x) for x in layers]
            # in phase with the layer above it, from the loudest down
            place = [0] * 15 + [starts[15]]
            for v in range(14, -1, -1):
                above, here = layers[v + 1][max(0, place[v + 1] - 144):], layers[v][max(0, starts[v] - 144):]
                place[v] = starts[v] + (lag(above, here) if root < 84 else 0)
            done = [cut(x, p - 144) for x, p in zip(layers, place)]
            levels[i] = [10 * np.log10((x[144:144 + RATE // 2] ** 2).mean()) for x in done]
            pitch = [c for c in (cents(x, root) for x in done[7:12]) if c is not None]
            strikes.append((root, float(np.median(pitch)) if pitch else None))
            for v, x in enumerate(done):
                add(NOTE, root, v, root - 1, root + 1, x)
            print(name(root), "start", starts, "->", place, "cents", strikes[-1][1], flush=True)

        # the levels aimed at: smoothed over the keys, rising with the strength, at most 3 dB from the recording
        edge = np.pad(levels, ((2, 2), (0, 0)), mode="edge")
        smooth = sum(w * edge[k:k + len(ROOTS)] for k, w in enumerate((0.1, 0.2, 0.4, 0.2, 0.1)))
        smooth = np.maximum.accumulate(np.clip(smooth, levels - 3, levels + 3), axis=1)
        for k, (kind, root, v, low, high, _, _, _, _, scale, offset, frames) in enumerate(entries):
            i = ROOTS.index(root)
            found = strikes[i][1]
            tune = float(np.interp(root, *STRETCH)) - found if found is not None else 0.0
            entries[k] = (kind, root, v, low, high, tune, CENTRES[v], levels[i, v], smooth[i, v], scale, offset, frames)

        # the strings let go by the damper (three strengths), the keys' noise, the pedal's
        for layer, kind in enumerate(("harmS", "harmV3", "harmL")):
            for root in ROOTS[:23]:
                x = read(samples / f"{kind}{name(root)}.flac")
                add(RESONANCE, root, layer, root - 1, root + 1, cut(x, 0))
        for key in range(21, 109):
            add(KEY_NOISE, key, 0, key, key, cut(read(samples / f"rel{key - 20}.flac"), 0))
        for kind, letter in ((PEDAL_DOWN, "D"), (PEDAL_UP, "U")):
            for k in (1, 2):
                add(kind, 0, k - 1, 0, 127, cut(read(samples / f"pedal{letter}{k}.flac"), 0))

    size = out.tell()
    assert len(entries) <= 1024
    out.seek(0)
    out.write(struct.pack("<8sIIQ", b"TMYPIANO", 1, len(entries), size))
    for k, (kind, root, layer, low, high, tune, centre, level, aim, scale, offset, frames) in enumerate(entries):
        out.seek(64 + 64 * k)
        out.write(struct.pack("<5B3x5fQI", kind, root, layer, max(21, low), min(108, high) if kind < PEDAL_DOWN else 127,
                              tune, centre, level, aim, scale, offset, frames))
    out.close()
    target.unlink(missing_ok=True)
    target.with_suffix(".tmp").rename(target)
    print(f"{target}: {len(entries)} recordings, {size / 1e9:.2f} GB")


main(Path(sys.argv[1]), Path(sys.argv[2]))
