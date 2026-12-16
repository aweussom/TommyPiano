import sys
from preserve_output import check

check("take.wav", b"RIFF", [sys.argv[1], "note", "60", "80", ".05", "take.wav",
                             "--tail", "0", "--threads", "1"])
