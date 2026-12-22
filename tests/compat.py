#!/usr/bin/env python3
"""Runs every program in tests/compat with VX and with CPython and compares the output line by line.

    python3 tests/compat.py path/to/vx [name…]

The programs use only what both languages share, so any difference is a bug in VX (or a difference worth documenting).
"""
import difflib, os, pathlib, subprocess, sys, tempfile

vx = os.path.abspath(sys.argv[1])
here = pathlib.Path(__file__).parent / "compat"
names = sys.argv[2:] or sorted(p.stem for p in here.glob("*.vx"))
failed = 0
for name in names:
    src = (here / f"{name}.vx").resolve()
    out = []
    for cmd in ([sys.executable, "-I", "-X", "utf8", str(src)], [vx, str(src)]):
        with tempfile.TemporaryDirectory() as tmp:          # programs may write files: each run gets its own folder
            r = subprocess.run(cmd, cwd=tmp, capture_output=True, encoding="utf-8", timeout=int(os.environ.get("VX_TEST_TIMEOUT", 120)), env={**os.environ, "TZ": "UTC"})
        out.append(r.stdout + (f"\n[exit {r.returncode}] {r.stderr.strip()[-2000:]}" if r.returncode else ""))
    if out[0] == out[1]:
        print(f"ok   {name}")
    else:
        failed += 1
        print(f"FAIL {name}")
        print("\n".join(list(difflib.unified_diff(out[0].splitlines(), out[1].splitlines(), "cpython", "vx", lineterm="", n=0))[:40]))
print(f"{len(names) - failed}/{len(names)} programs give the same output as CPython {sys.version.split()[0]}")
sys.exit(1 if failed else 0)
