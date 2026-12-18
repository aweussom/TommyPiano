# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes upright.pack and cp80.pack, in the format of make_salamander.py.

  python tools/make_pack.py upright <VSCO-2-CE folder>/Keys/Upright Nr1 <upright.pack>   VSCO 2 CE's Upright Piano Nr. 1 (CC0), the user's
                                                                                      choice by ear, 2026-12-18; the Kawai stays in Upright Light
  python tools/make_pack.py cp80 <GregSullivan.E-Pianos folder>/CP80 <cp80.pack>      Greg Sullivan's Yamaha CP80 (CC BY 3.0)

A few strengths were recorded, every third to eighth key. What it does, and why (measured 2026-12-17):
- The strengths of a note are brought to one pitch and laid in phase, so the player can blend two: the touch goes from one to the next
  without a step. Correlation at the strike: upright 0.75 to 0.95, CP80 0.9 to 0.99.
- The notes do not end in the files. The upright's end in a level loop, which would hold a note for ever: it is written out and dies
  away at the rate the note had before it. The CP80's are cut 10 to 30 dB under the strike: the last second goes on, dying away.
- The strengths are nearly equally loud in the files, so how loud a touch plays is set here.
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


def go_on(x, root):
    """A note cut in the file goes on: what came `hop` frames ago, weaker, where it fits the waveform best."""
    begin, n = onset(x), len(x)
    strike = db(x[begin:begin + 9600])
    if db(x[-4800:]) < strike - 55 or n - begin < RATE:
        return x
    y, size = x.sum(1), 1 << 18
    look, reach = min(RATE, (n - begin) // 3), (RATE // 4, min(RATE, (n - begin) // 3))
    end = y[n - look // 2:]
    c = np.fft.irfft(np.fft.rfft(y[n - look // 2 - reach[1]:], size) * np.conj(np.fft.rfft(end, size)), size)
    starts = np.arange(0, reach[1] - reach[0])  # where an earlier stretch begins, counted from the first one looked at
    power = np.concatenate([[0.0], np.cumsum(y[n - look // 2 - reach[1]:] ** 2)])
    best = int((c[starts] / np.sqrt(power[starts + len(end)] - power[starts] + 1e-12)).argmax())
    hop = reach[1] - best
    fade = 2400
    slowest = 2.5 * 2 ** (max(0, root - 40) / 28)  # dB a second: high in the treble the end of a file is mostly noise
    gain = min(np.sqrt(np.sum(x[n - hop:] ** 2) / np.sum(x[n - 2 * hop:n - hop] ** 2)), 10 ** (-slowest * hop / RATE / 20))
    per_second = -20 * np.log10(gain) * RATE / hop
    total = n + int(min(25.0, (70 + db(x[-4800:]) - strike) / per_second) * RATE)
    out = np.concatenate([x, np.zeros((total - n, 2))])
    ramp = np.linspace(0, 1, fade)[:, None]
    out[n - fade:n] = (1 - ramp) * out[n - fade:n] + ramp * gain * out[n - fade - hop:n - hop]
    for at in range(n, total, hop):
        m = min(hop, total - at)
        out[at:at + m] = gain * out[at - hop:at - hop + m]
    return out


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


def upright_kw(source):  # FreePats' Kawai, the upright until 2026-12-18; Upright Light still plays it
    key, layers = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}, {"L": {}, "H": {}}
    for text in next(source.glob("*.sfz")).read_text(encoding="utf-8").split("<region>")[1:]:
        o = dict(re.findall(r"(\w+)=(\S+)", text))
        letter, sharp, octave, layer = re.match(r"samples/([A-G])(#?)(\d)v([LH])\.flac", o["sample"]).groups()
        start, end = (round(int(o.get(k, 0)) * RATE / 44100) for k in ("loop_start", "loop_end"))
        layers[layer][key[letter] + bool(sharp) + 12 * (int(octave) + 1)] = (
            lambda o=o, start=start, end=end: ring_out(read(source / o["sample"], o.get("cutoff")), start, end))
    return [layers["L"], layers["H"]], sorted(layers["L"])


def upright(source):
    """VSCO's Upright Nr. 1: C and G of every octave, pp, mf and f, two takes of each, played in turn. A take missing is the other."""
    takes = [{"pp": {}, "mf": {}, "f": {}}, {"pp": {}, "mf": {}, "f": {}}]
    names = {"C": 0, "G": 7}
    for path in source.glob("UR1_*_RR*.wav"):
        note, layer, take = re.match(r"UR1_([CG]\d)_(pp|mf|f)_RR(\d)\.wav", path.name).groups()
        root = names[note[0]] + 12 * (int(note[1]) + 1)
        takes[int(take) - 1][layer][root] = lambda path=path, root=root: go_on(read(path, None), root)
    for here, other in ((takes[0], takes[1]), (takes[1], takes[0])):
        for layer in here:
            for root, load in other[layer].items():
                here[layer].setdefault(root, load)
    return [list(t.values()) for t in takes], sorted(set().union(*takes[0].values()))


def upright2(source):
    """VSCO's Upright Piano (the "Player" set): every third or fourth key, three strengths, one take. Darker than Nr. 1."""
    layers = {1: {}, 2: {}, 3: {}}
    text = next(source.parent.parent.glob("UprightPiano.sfz")).read_text(encoding="utf-8")
    for region in text.split("<region>")[1:]:
        o = dict(re.findall(r"(\w+)=(\S+)", region))
        dyn = int(re.match(r"Player_dyn(\d)_rr1_\d+\.wav", o["sample"]).group(1))
        root = int(o["pitch_keycenter"])
        layers[dyn][root] = lambda path=source / o["sample"], root=root: go_on(read(path, None), root)
    return list(layers.values()), sorted(layers[1])


def cp80(source):
    layers = {"PP": {}, "MP": {}, "F": {}, "FF": {}}
    for path in (source / "Samples").glob("*.flac"):
        root, _, layer = re.match(r"(\d{3})-(.+)-(PP|MP|FF|F)\.flac", path.name).groups()
        layers[layer][int(root)] = lambda path=path, root=int(root): go_on(read(path, None), root)
    return list(layers.values()), sorted(layers["MP"])


# how to read it; the strength at the middle of each recording's range; how loud each plays, dB
SETS = {"upright": (upright, (30.0, 85.0, 119.0), (-36.0, -28.5, -22.0)), "upright2": (upright2, (30.0, 85.0, 119.0), (-36.0, -28.5, -22.0)), "upright_kw": (upright_kw, (48.0, 116.0), (-35.0, -22.0)), "cp80": (cp80, (25.0, 66.0, 93.0, 116.0), (-42.0, -30.5, -25.5, -21.5))}


def main(name, source, target):
    reader, CENTRES, LEVELS = SETS[name]
    takes, roots = reader(source)
    if not isinstance(takes[0], list):  # one take
        takes = [takes]
    noise, entries, out = np.random.default_rng(1), [], open(target.with_suffix(".tmp"), "wb")
    out.write(bytes(64 + 64 * 1024))
    for take, layers in enumerate(takes):
        middle = write_take(name, layers, roots, take, CENTRES, LEVELS, noise, entries, out)
    finish(target, entries, out, middle)


def write_take(name, layers, roots, take, CENTRES, LEVELS, noise, entries, out):
    done = []
    for root in roots:
        strikes, tune = [], None
        for layer in layers:
            near = min(layer, key=lambda r: (abs(r - root), r))
            x = np.concatenate([np.zeros((1200, 2)), layer[near]()])
            found = cents(x, near)
            if tune is None:
                tune = found
            strikes.append(resample(x, 2 ** ((100 * (root - near) + tune - found) / 1200)) if near != root or found != tune else x)
        # in phase with the strength above it, from the loudest down
        place, phases = [onset(strikes[-1]) - LEAD], []
        for above, here in zip(strikes[::-1], strikes[-2::-1]):
            at = onset(here) - LEAD
            place.insert(0, max(0, at + (lag(above[max(0, place[0]):], here[max(0, at):]) if root < 84 or name == "cp80" else 0)))
        pair = [cut(x, max(0, p)) for x, p in zip(strikes, place)]
        half = min(24000, *(len(x) - LEAD for x in pair))
        for a, b in zip(pair, pair[1:]):
            u, v = a[LEAD:LEAD + half].sum(1), b[LEAD:LEAD + half].sum(1)
            phases.append(u @ v / np.sqrt((u @ u) * (v @ v)))
        done.append((root, tune, pair, [db(x[LEAD:LEAD + half]) for x in pair]))
        print(root, f"cents {tune:+.1f}  in phase", *(f"{p:.2f}" for p in phases), " seconds", *(f"{len(x) / RATE:.1f}" for x in pair), flush=True)

    # the loudness over the keys, smoothed; the recordings' mean is laid at LEVELS
    levels = np.array([d[3] for d in done])
    mean = levels.mean(1)
    edge = np.pad(mean, 2, mode="edge")
    smooth = np.clip(sum(w * edge[k:k + len(mean)] for k, w in enumerate((0.1, 0.2, 0.4, 0.2, 0.1))), mean - 3, mean + 3)
    tunes = np.array([d[1] for d in done])
    middle = float(np.median(tunes[(np.array(roots) >= 48) & (np.array(roots) <= 72)]))
    for i, (root, tune, pair, level) in enumerate(done):
        # A=440 in the middle and a smooth stretch, as for the grand
        wanted = float(np.interp(root, [21, 36, 48, 60, 72, 84, 96, 108], [-13, -9, -4, 0, 2.5, 7, 15, 26]))
        correction = wanted - tune if abs(tune - middle) < 45 else -middle
        low = 21 if i == 0 else (roots[i - 1] + root) // 2 + 1
        high = 108 if i + 1 == len(roots) else (root + roots[i + 1]) // 2
        for layer, x in enumerate(pair):
            peak = float(np.abs(x).max())
            data = np.zeros((len(x) + 2 * PAD, 2), "<i2")
            data[PAD:-PAD] = np.clip(np.rint(x * 32700 / peak + noise.random(x.shape) - noise.random(x.shape)), -32768, 32767)
            out.write(bytes(-out.tell() % 64))
            aim = smooth[i] - smooth.mean() + LEVELS[layer]
            entries.append((0, root, layer, low, high, take, correction, CENTRES[layer], level[layer], aim, peak / 32700, out.tell() + PAD * 4, len(x)))
            out.write(data.tobytes())
    return middle


def finish(target, entries, out, middle):
    size = out.tell()
    out.seek(0)
    out.write(struct.pack("<8sIIQ", b"TMYPIANO", 1, len(entries), size))
    for k, e in enumerate(entries):
        out.seek(64 + 64 * k)
        out.write(struct.pack("<6B2x5fQI", *e))  # the sixth byte is the take, played in turn
    out.close()
    target.unlink(missing_ok=True)
    target.with_suffix(".tmp").rename(target)
    print(f"{target}: {len(entries)} recordings, {size / 1e6:.0f} MB; the piano stood {middle:+.0f} cents from A=440")


main(sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]))
