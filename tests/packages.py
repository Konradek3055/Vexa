#!/usr/bin/env python3
"""Installs packages from PyPI with `vx pm` (exact versions: tests/packages/vx.lock) and runs programs that use them in VX and in
CPython with the same files; the output must be the same.

    python3 tests/packages.py [vx] [name...]
"""
import pathlib, subprocess, sys

here = pathlib.Path(__file__).resolve().parent / "packages"
vx = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "vx").resolve()
if not vx.exists(): sys.exit(f"{vx} does not exist")
if subprocess.run([vx, "pm", "install", "--locked"], cwd=here).returncode: sys.exit("vx pm install failed")
if subprocess.run([vx, "pm", "verify"], cwd=here).returncode: sys.exit("vx pm verify failed")
bad = 0
names = sys.argv[2:] or sorted(p.stem for p in here.glob("*.vx"))
for name in names:
    out = []
    for command in ([sys.executable, "-W", "ignore"], [vx]):
        # both find vx_packages through sys.path, so the packages are the same files
        code = f"import sys; sys.path.insert(1, {str(here / 'vx_packages')!r}); __file__ = {name + '.vx'!r}\n" + (here / f"{name}.vx").read_text(encoding="utf-8")
        r = subprocess.run([*command, "-c", code], capture_output=True, cwd=here, timeout=600)
        out.append((r.returncode, r.stdout.decode("utf-8", "replace").replace("\r\n", "\n"), r.stderr.decode("utf-8", "replace")))
    ok = out[0][:2] == out[1][:2] and out[0][0] == 0
    bad += not ok
    print("ok  " if ok else "FAIL", name)
    if not ok:
        import difflib
        print("\n".join(list(difflib.unified_diff(out[0][1].splitlines(), out[1][1].splitlines(), "cpython", "vx", lineterm=""))[:40]), out[1][2][-1500:], out[0][2][-500:])
print(f"{len(names) - bad}/{len(names)} programs with packages give the same output")
sys.exit(bad != 0)
