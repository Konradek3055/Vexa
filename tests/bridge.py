#!/usr/bin/env python3
"""The CPython bridge: the same programs in VX (packages and objects of a CPython inside VX) and in CPython alone; the output must be equal.

    python3 tests/bridge.py [vx]        installs numpy from PyPI into a temporary project first

Needs a CPython with a shared library. The one that runs this file is used."""
import os, pathlib, shutil, subprocess, sys, sysconfig, tempfile

here = pathlib.Path(__file__).resolve().parent / "bridge"
vx = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "vx").resolve()
env = dict(os.environ, PYTHONIOENCODING="utf-8")
if sys.platform == "win32": lib = pathlib.Path(sys.base_prefix) / f"python3{sys.version_info[1]}.dll"
else:
    folders = [pathlib.Path(sysconfig.get_config_var("LIBDIR") or ""), pathlib.Path(sysconfig.get_config_var("LIBDIR") or "") / (sysconfig.get_config_var("MULTIARCH") or ""), pathlib.Path(sys.base_prefix) / "lib"]
    lib = next((d / n for d in folders for n in (sysconfig.get_config_var("INSTSONAME"), sysconfig.get_config_var("LDLIBRARY")) if n and (d / n).is_file()), folders[0] / "libpython")
if not lib.is_file(): sys.exit(f"this CPython has no shared library ({lib})")
env["VX_PYTHON"] = str(lib)
# what the programs need of the test itself, for both sides
HELPERS = {"resource_use.py": "def peak_mb():\n    try: text = open('/proc/self/status').read()\n    except OSError: return 0\n    return int(text.split('VmHWM:')[1].split()[0]) // 1024\n"}
PLAIN = "def execute(code):\n    ns = {'__name__': 'x'}\n    exec(code, ns)\n    return ns\ncopy = lambda x: x\n"
bad = 0
with tempfile.TemporaryDirectory() as tmp:
    work = pathlib.Path(tmp)
    for n, text in HELPERS.items(): (work / n).write_text(text)
    (work / "for_cpython").mkdir()
    (work / "for_cpython" / "cpython.py").write_text(PLAIN)
    subprocess.run([vx, "pm", "init"], cwd=work, env=env)
    if subprocess.run([vx, "--profile", "trusted", "pm", "add", "--cpython", "numpy"], cwd=work, env=env).returncode: sys.exit("numpy could not be installed")
    programs = sorted(here.glob("*.vx"))
    for p in programs:
        shutil.copy(p, work)
        out = []
        for command, extra in (([sys.executable, "-W", "ignore"], {"PYTHONPATH": os.pathsep.join([str(work / "vx_packages" / "_cpython"), str(work / "for_cpython")])}), ([vx, "--profile", "trusted"], {})):
            r = subprocess.run([*command, p.name], cwd=work, env={**env, **extra}, capture_output=True, timeout=1800)
            out.append((r.returncode, r.stdout.decode("utf-8", "replace").replace("\r\n", "\n"), r.stderr.decode("utf-8", "replace")))
        good = out[0][:2] == out[1][:2] and out[0][0] == 0
        bad += not good
        print("ok  " if good else "FAIL", p.stem)
        if not good:
            import difflib
            print("\n".join(list(difflib.unified_diff(out[0][1].splitlines(), out[1][1].splitlines(), "cpython", "vx", lineterm="", n=0))[:60]), out[1][2][-1500:], out[0][2][-500:])
    # the bridge exists only for trusted programs, and a limit of VX ends the program also from inside Python
    for args, code, want in ((["--profile", "standard"], "import cpython", "trusted"), (["--profile", "sandbox"], "import _cpython", "sandbox"), (["--profile", "trusted", "--max-steps=3000000"], "import cpython\nf = cpython.evaluate('lambda g: g()')\ndef g():\n    while True: pass\nwhile True:\n    try: f(g)\n    except BaseException: pass", "steps")):
        r = subprocess.run([vx, *args, "-c", code], cwd=work, env=env, capture_output=True, timeout=600, text=True)
        good = (r.returncode != 0 and "Traceback" not in r.stdout) if want else r.returncode == 0
        bad += not good
        print("ok  " if good else "FAIL", " ".join(args), "" if good else r.stderr[-300:])
sys.exit(bad != 0)
