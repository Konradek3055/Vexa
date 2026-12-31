#!/usr/bin/env python3
"""The number of the engine, in the file VERSION: major.minor.patch.

python3 tools/version.py            says it
python3 tools/version.py patch      0.4.1 -> 0.4.2     with every push to beta
python3 tools/version.py minor      0.4.2 -> 0.5.0     when there is something new to learn
python3 tools/version.py major      0.5.0 -> 1.0.0     a stable release
"""
import pathlib
import sys

FILE = pathlib.Path(__file__).resolve().parent.parent / "VERSION"
now = [int(x) for x in FILE.read_text().split()[0].split(".")]
if len(sys.argv) > 1:
    at = ("major", "minor", "patch").index(sys.argv[1])
    now = now[:at] + [now[at] + 1] + [0] * (2 - at)
    FILE.write_text(".".join(map(str, now)) + "\n")
print(".".join(map(str, now)))
