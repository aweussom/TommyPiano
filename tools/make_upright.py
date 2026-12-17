# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes upright.pack, in the format of make_salamander.py, from FreePats' Upright Piano KW (CC0).

  python tools/make_upright.py <UprightPianoKW folder> <upright.pack>

Two strengths were recorded, every third key. What it does, and why (measured 2026-12-17):
- The loud recording is brought to the soft one's pitch and laid in phase with it, so the player can blend the two: the touch goes from
  one to the other without a step (correlation 0.75 to 0.95 at the strike).
- The recordings are 4 to 13 seconds and the bass and middle end in a level loop, which would hold a note for ever. The loop is written
  out here and dies away at the rate the note had before it.
- Both strengths are nearly equally loud in the files, so how loud a touch plays is set here: 13 dB between them.
"""
import re
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np

for s in (sys.stdout, sys.stderr):
    s.reconfigure(encoding="utf-8", errors="replace")

RATE, PAD, LEAD = 48000, 16, 144
CENTRES, LEVELS = (48.0, 116.0), (-35.0, -22.0)


def read(path, low_pass):
    cmd = ["ffmpeg", "-v", "error", "-i", str(path)] + (["-af", f"lowpass=f={low_pass}:p=2"] if low_pass else [])
    raw = subprocess.run(cmd + ["-ar", str(RATE), "-ac", "2", "-f", "f32le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).reshape(-1, 2).astype(np.float64)


def db(x):
    return 10 * np.log10(np.mean(x ** 2) + 1e-20)


def onset(x):
    m = np.abs(x).max(1)
    return int(np.argmax(m > m.max() * 10 ** (-30 / 20)))


def cents(x, midi):
    """Distance from equal temperament: the partial around 250 Hz and up that is strongest, so the bass is measured where it sounds."""
    y = x[onset(x) + 2400:][:RATE * 2].sum(1)
    n = 1 << 20
    spectrum = np.abs(np.fft.rfft(y * np.hanning(len(y)), n))
    f, best = 440 * 2 ** ((midi - 69) / 12), None
    first = max(1, round(200 / f))
    for partial in range(first, first + (3 if first > 1 else 1)):
        sharp = np.sqrt(1 + 1e-4 * 2 ** (abs(midi - 45) / 9) * partial ** 2) / np.sqrt(1 + 1e-4 * 2 ** (abs(midi - 45) / 9))
        lo, hi = int(f * partial * sharp * 0.965 * n / RATE), int(f * partial * sharp * 1.035 * n / RATE)
        k = lo + int(spectrum[lo:hi].argmax())
        if best is None or spectrum[k] > best[0]:
            best = spectrum[k], 1200 * np.log2(k * RATE / n / (f * partial * sharp))
    return best[1]


def ring_out(x, start, end):
    """The loop written out, dying away as the note did; to 70 dB under the strike or 30 seconds."""
    if not end:
        return x
    begin = onset(x)
    times = np.arange(begin + RATE, start - 9600, 4800)
    fall = -np.polyfit(times / RATE, [db(x[t:t + 9600]) for t in times], 1)[0] if len(times) > 5 else 5.0 # dB a second
    fall = float(np.clip(fall, 2.5, 9.0))
    seconds = min(30.0, (70 + db(x[start:start + 9600]) - db(x[begin:begin + 9600])) / fall)
    loop = x[start:end]
    tail = np.tile(loop, (int(seconds * RATE / len(loop)) + 1, 1))[:int(seconds * RATE)]
    tail *= 10 ** (-fall * np.arange(len(tail)) / RATE / 20)[:, None]
    return np.concatenate([x[:start], tail])


def resample(x, ratio):
    """Plays x `ratio` times as fast: a cubic through four frames, of material with little near the top of the band."""
    at = np.arange(1, len(x) - 3, ratio)
    i, t = at.astype(int), (at % 1)[:, None]
    a, b, c, d = x[i - 1], x[i], x[i + 1], x[i + 2]
    return b + 0.5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)))


def lag(a, b):
    n = 1 << 17
    c = np.fft.irfft(np.conj(np.fft.rfft(a[:24000].sum(1), n)) * np.fft.rfft(b[:24000].sum(1), n))
    c = np.concatenate([c[-480:], c[:481]])
    return int(c.argmax()) - 480


def cut(x, start):
    x = x[start:].copy()
    x[:96] *= np.linspace(0, 1, 96)[:, None]
    x[-4800:] *= np.linspace(1, 0, 4800)[:, None] ** 2
    return x


def main(source, target):
    key = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
    regions = {"L": {}, "H": {}}
    for text in next(source.glob("*.sfz")).read_text(encoding="utf-8").split("<region>")[1:]:
        o = dict(re.findall(r"(\w+)=(\S+)", text))
        letter, sharp, octave, layer = re.match(r"samples/([A-G])(#?)(\d)v([LH])\.flac", o["sample"]).groups()
        regions[layer][key[letter] + bool(sharp) + 12 * (int(octave) + 1)] = o

    def load(layer, root):
        o = regions[layer][root]
        rate = 48000 / 44100
        x = ring_out(read(source / o["sample"], o.get("cutoff")), round(int(o.get("loop_start", 0)) * rate), round(int(o.get("loop_end", 0)) * rate))
        return np.concatenate([np.zeros((1200, 2)), x])

    done = []
    roots = sorted(regions["L"])
    for root in roots:
        soft, near = load("L", root), min(regions["H"], key=lambda r: (abs(r - root), r))
        loud = load("H", near)
        tune = cents(soft, root)
        loud = resample(loud, 2 ** ((100 * (root - near) + tune - cents(loud, near)) / 1200))
        a, b = onset(soft) - LEAD, onset(loud) - LEAD
        b += lag(soft[a:], loud[b:]) if root < 84 else 0
        pair = [cut(soft, max(0, a)), cut(loud, max(0, b))]
        half = min(24000, *(len(x) - LEAD for x in pair))
        u, v = (x[LEAD:LEAD + half].sum(1) for x in pair)
        done.append((root, tune, pair, [db(x[LEAD:LEAD + half]) for x in pair]))
        print(root, "loud from", near, f"cents {tune:+.1f}  in phase {u @ v / np.sqrt((u @ u) * (v @ v)):.2f}  seconds", *(f"{len(x) / RATE:.1f}" for x in pair), flush=True)

    # the loudness over the keys, smoothed; the recordings' mean is laid at LEVELS
    levels = np.array([d[3] for d in done])
    mean = levels.mean(1)
    edge = np.pad(mean, 2, mode="edge")
    smooth = np.clip(sum(w * edge[k:k + len(mean)] for k, w in enumerate((0.1, 0.2, 0.4, 0.2, 0.1))), mean - 3, mean + 3)
    tunes = np.array([d[1] for d in done])
    middle = float(np.median(tunes[(np.array(roots) >= 48) & (np.array(roots) <= 72)]))
    noise, entries, out = np.random.default_rng(1), [], open(target.with_suffix(".tmp"), "wb")
    out.write(bytes(64 + 64 * 1024))
    for i, (root, tune, pair, level) in enumerate(done):
        # A=440 in the middle and a smooth stretch, as for the grand
        wanted = float(np.interp(root, [21, 36, 48, 60, 72, 84, 96, 108], [-13, -9, -4, 0, 2.5, 7, 15, 26]))
        correction = wanted - tune if abs(tune - middle) < 45 else -middle
        for layer, x in enumerate(pair):
            peak = float(np.abs(x).max())
            data = np.zeros((len(x) + 2 * PAD, 2), "<i2")
            data[PAD:-PAD] = np.clip(np.rint(x * 32700 / peak + noise.random(x.shape) - noise.random(x.shape)), -32768, 32767)
            out.write(bytes(-out.tell() % 64))
            aim = smooth[i] - smooth.mean() + LEVELS[layer]
            entries.append((0, root, layer, max(21, root - 1), min(108, root + 1), correction, CENTRES[layer], level[layer], aim, peak / 32700, out.tell() + PAD * 4, len(x)))
            out.write(data.tobytes())
    size = out.tell()
    out.seek(0)
    out.write(struct.pack("<8sIIQ", b"TMYPIANO", 1, len(entries), size))
    for k, e in enumerate(entries):
        out.seek(64 + 64 * k)
        out.write(struct.pack("<5B3x5fQI", *e))
    out.close()
    target.unlink(missing_ok=True)
    target.with_suffix(".tmp").rename(target)
    print(f"{target}: {len(entries)} recordings, {size / 1e6:.0f} MB; the piano stood {middle:+.0f} cents from A=440")


main(Path(sys.argv[1]), Path(sys.argv[2]))
