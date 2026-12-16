"""Run the exporter with a writable output directory and no app-local scratch."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory(dir=".") as directory:
    root = Path(directory).resolve()
    app = root / "app"
    app.mkdir()
    target = root / "output"
    target.mkdir()
    binary = app / Path(sys.argv[1]).name
    shutil.copy2(sys.argv[1], binary)
    # A regular file blocks creation of .tmp/studio even as administrator.
    (app / ".tmp").write_bytes(b"reserved")
    subprocess.run([binary], cwd=target, check=True)
    if (target / "take.wav").stat().st_size != 44 + 4800 * 6:
        raise RuntimeError("Incomplete normalized export")
    if list(target.iterdir()) != [target / "take.wav"] or (app / ".tmp").read_bytes() != b"reserved":
        raise RuntimeError("Scratch files leaked or installation was modified")
