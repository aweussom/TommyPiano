"""Exercise file publication in an isolated, disposable directory."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile


def check(target, magic, command):
    with tempfile.TemporaryDirectory(dir=".") as directory:
        root = Path(directory)
        path = root / target
        original = b"previous recording"
        path.write_bytes(original)
        if os.name == "nt":
            # Allow in-place writes but deny replacing the file. A failed
            # publication must leave the recording and no scratch files.
            import ctypes
            from ctypes import wintypes as w
            kernel = ctypes.WinDLL("kernel32", use_last_error=True)
            kernel.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, w.LPVOID,
                                           w.DWORD, w.DWORD, w.HANDLE]
            kernel.CreateFileW.restype = w.HANDLE
            kernel.CloseHandle.argtypes = [w.HANDLE]
            handle = kernel.CreateFileW(str(path), 0, 3, None, 3, 0, None)
            if handle == w.HANDLE(-1).value:
                raise ctypes.WinError(ctypes.get_last_error())
            try:
                result = subprocess.run(command, cwd=root)
            finally:
                kernel.CloseHandle(handle)
            if result.returncode == 0 or path.read_bytes() != original:
                raise RuntimeError("Locked recording was overwritten")
            if set(root.iterdir()) != {path}:
                raise RuntimeError("Failed save left temporary files")
        # A second link must still refer to the old, intact file on success.
        backup = root / "backup"
        os.link(path, backup)
        subprocess.run(command, cwd=root, check=True)
        if backup.read_bytes() != original or not path.read_bytes().startswith(magic):
            raise RuntimeError("Save truncated the previous recording in place")
        if set(root.iterdir()) != {path, backup}:
            raise RuntimeError("Temporary files left after publication")


if __name__ == "__main__":
    check("take.mid", b"MThd", [sys.argv[1]])
