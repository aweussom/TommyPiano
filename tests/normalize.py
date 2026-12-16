from pathlib import Path
import subprocess
import sys
import tempfile
import wave

with tempfile.TemporaryDirectory(dir=".") as directory:
    root = Path(directory)
    source, dest = root / "source.mid", root / "master.wav"
    # 96 ticks = 4800 frames at 48 kHz. The tail adds 7547 frames.
    source.write_bytes(bytes.fromhex(
        "4d546864 00000006 0000 0001 01e0 4d54726b 0000000c "
        "00 903c64 60 803c00 00 ff2f00"))
    subprocess.run([sys.argv[1], "render", source, dest, "--threads", "1",
                    "--rate", "48000", "--tail", str(7547 / 48000), "--peak-db", "-3"], check=True)
    with wave.open(str(dest), "rb") as wav:
        if (wav.getnchannels(), wav.getsampwidth(), wav.getnframes()) != (2, 3, 12347):
            raise RuntimeError("Incorrect PCM24 output size")
        data = wav.readframes(12347)
    if len(data) != 12347 * 6:
        raise RuntimeError("Truncated final block")
    peak = max(abs(int.from_bytes(data[i:i+3], "little", signed=True))
               for i in range(0, len(data), 3))
    if abs(peak - 8388607 * 10 ** (-3/20)) > 1:
        raise RuntimeError("Incorrect normalized peak")
    if set(root.iterdir()) != {source, dest}:
        raise RuntimeError("Temporary files left after normalization")
