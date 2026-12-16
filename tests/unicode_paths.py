from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory(dir=".") as directory:
    root = Path(directory) / "演奏 Ø 🎹"
    root.mkdir()
    source = root / "этюд.mid"
    dest = root / "音楽.wav"
    # One note lasting 96 ticks at 480 PPQ.
    source.write_bytes(bytes.fromhex(
        "4d546864 00000006 0000 0001 01e0 4d54726b 0000000c "
        "00 903c64 60 803c00 00 ff2f00"))
    subprocess.run([sys.argv[1], "render", source, dest, "--threads", "1", "--tail", "0"],
                   check=True)
    if not dest.read_bytes().startswith(b"RIFF"):
        raise RuntimeError("Missing WAV under original Unicode path")
