# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes a small copy of a .pack (tools/make_*.py): version 2, every recording an Ogg Vorbis stream that the engine decodes on load.

    python tools/pack_vorbis.py <in.pack> <out.pack> [--q 2] [--jobs n]

The entries are as in version 1; offset points at the stream and its length in bytes is in the first four bytes of `rest`. Needs ffmpeg.
"""
import argparse, concurrent.futures, os, struct, subprocess, sys
from pathlib import Path

for s in (sys.stdout, sys.stderr):
    s.reconfigure(encoding="utf-8", errors="replace")

LOW = 0x00004000 if os.name == "nt" else 0  # BELOW_NORMAL_PRIORITY_CLASS


def ffmpeg(args, data):
    r = subprocess.run(["ffmpeg", "-v", "error", "-y", *args], input=data, capture_output=True, creationflags=LOW)
    if r.returncode:
        raise RuntimeError(r.stderr.decode("utf-8", "replace").strip())
    return r.stdout


def encode(pcm, q):
    ogg = ffmpeg(["-f", "s16le", "-ar", "48000", "-ac", "2", "-i", "-", "-c:a", "libvorbis", "-q:a", str(q), "-f", "ogg", "-"], pcm)
    # the length the stream says (the last page's granule position): the decoder in the plug-in keeps to it
    said = struct.unpack_from("<q", ogg, ogg.rfind(b"OggS") + 6)[0]
    if said != len(pcm) // 4:
        raise RuntimeError(f"length {said} after coding, {len(pcm) // 4} before")
    return ogg


def main():
    a = argparse.ArgumentParser()
    a.add_argument("source", type=Path)
    a.add_argument("target", type=Path)
    a.add_argument("--q", type=float, default=2)
    a.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    o = a.parse_args()
    with open(o.source, "rb") as f:
        magic, version, count, size = struct.unpack("<8sIIQ", f.read(24))
        if magic != b"TMYPIANO" or version != 1:
            sys.exit(f"{o.source} is not a version 1 pack")
        f.seek(64)
        entries = [bytearray(f.read(64)) for _ in range(count)]

        def pcm(e):
            low, high, frames = struct.unpack_from("<III", e, 28)
            f.seek((high << 32) | low)
            return f.read(frames * 4)

        o.target.parent.mkdir(parents=True, exist_ok=True)
        tmp = o.target.with_suffix(".tmp")
        with open(tmp, "wb") as out, concurrent.futures.ThreadPoolExecutor(o.jobs) as pool:
            out.write(bytes(64 + 64 * count))
            for at in range(0, count, o.jobs):  # a batch at a time: the whole grand is over a gigabyte
                batch = entries[at:at + o.jobs]
                for e, ogg in zip(batch, pool.map(encode, [pcm(e) for e in batch], [o.q] * len(batch))):
                    offset = out.tell()
                    struct.pack_into("<II", e, 28, offset & 0xFFFFFFFF, offset >> 32)
                    struct.pack_into("<I", e, 40, len(ogg))
                    out.write(ogg)
            total = out.tell()
            out.seek(0)
            out.write(struct.pack("<8sIIQ", b"TMYPIANO", 2, count, total))
            out.seek(64)
            out.write(b"".join(entries))
    tmp.replace(o.target)
    print(f"{o.target.name}: {count} recordings, {size / 2**20:.0f} MB -> {total / 2**20:.0f} MB")


if __name__ == "__main__":
    main()
