"""Detect aligned AVX moves to Win64 stack slots in shipped executables."""
from pathlib import Path
import re
import subprocess
import sys


# A single successful run cannot rule this out. RSP may be either 0 or 16
# modulo 32 at a call site. Only the latter faults for a [rsp+32*n] YMM move.
ALIGNED = re.compile(r"\bvmov(?:dqa(?:32|64)?|ap[sd])\b.*\b[yz]mmword ptr \[rsp\b", re.I)


def check(path):
    code = subprocess.check_output(
        ["objdump", "-d", "-Mintel", "--no-show-raw-insn", str(path)],
        text=True, errors="replace",
    )
    if not re.search(r"\b(?:ret|call)\b", code):
        raise ValueError(f"No instructions found in {path}")
    unsafe = [line.strip() for line in code.splitlines() if ALIGNED.search(line)]
    if unsafe:
        raise ValueError(f"{path}: {len(unsafe)} aligned AVX stack moves. First: {unsafe[0]}")
    print(f"PASS  Win64 stack copies: {path.name}")


if __name__ == "__main__":
    folder = Path("release/v12/Windows")
    targets = [
        Path("build-plugins/studio/Resonant Grand.exe"),
        folder / "Resonant Grand.clap",
        folder / "Resonant Grand.vst3/Contents/x86_64-win/Resonant Grand.vst3",
    ]
    for binary in (list(map(Path, sys.argv[1:])) or targets):
        check(binary)
