#!/usr/bin/env python3
"""The test suite of CPython itself (Lib/test), run by VX in the trusted profile.

    python3 tests/cpython/run.py ./vx FOLDER_OF_CPYTHON [test_name …] [--save] [--limit SECONDS]

FOLDER_OF_CPYTHON is the source code of CPython 3.13 (git clone --depth 1 -b v3.13.5 https://github.com/python/cpython). Nothing of it is
in this repository. The standard library under test is the one of VX, only the folder Lib/test is used.
--save writes expected.json. Without it, tests that passed when it was written and no longer do are an error.
These programs start processes and write files, some are made to crash an interpreter: run them on a machine where that does not matter.
"""
import collections, json, os, pathlib, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
here = pathlib.Path(__file__).resolve().parent
args = sys.argv[1:]
save = "--save" in args
if save: args.remove("--save")
limit = 60
if "--limit" in args: i = args.index("--limit"); limit = int(args[i + 1]); del args[i:i + 2]
vx, source, names = os.path.abspath(args[0]), pathlib.Path(args[1]).resolve(), args[2:]
tests = source / "Lib/test"
# about the C code, bytecode or build of CPython: nothing in them is about the language or its library
NOT_FOR_VX = {"test_capi", "test_dis", "test_peepholer", "test_compiler_assemble", "test_compiler_codegen", "test_monitoring", "test_opcache", "test_opcodes", "test__opcode", "test_generated_cases", "test_embed",
              "test_gdb", "test_clinic", "test_cext", "test_cppext", "test_c_locale_coercion", "test_regrtest", "test_tools", "test_peg_generator", "test_idle", "test_tkinter", "test_ttk", "test_turtle", "test_ttk_textonly", "test_tcl",
              "test_frozen", "test_perf_profiler", "test_perfmaps", "test_free_threading", "test_interpreters", "test__interpreters", "test__interpchannels", "test_type_cache", "test_type_comments", "test_stable_abi_ctypes",
              "test_ensurepip", "test_venv", "test_launcher", "test_msvcrt", "test_winreg", "test_winsound", "test_wmi", "test_winapi", "test_winconsoleio", "test_mimalloc", "test_xxtestfuzz", "test_xxlimited", "test_asdl_parser",
              "test_docxmlrpc", "test_dtrace", "test_finalization", "test_optimizer", "test_pyrepl", "test_repl", "test_android", "test_apple"}
if not names:
    names = sorted({p.stem for p in tests.glob("test_*") if p.suffix == ".py" or (p / "__init__.py").exists()} - NOT_FOR_VX)
work = pathlib.Path(tempfile.mkdtemp(prefix="vx-cpython-"))
(work / "lib").mkdir()
(work / "lib/test").symlink_to(tests, target_is_directory=True)
env = {**os.environ, "VX_PATH": os.pathsep.join([str(work / "lib"), str(here / "shims")])}
results = {}
def one(name):
    folder = work / name
    folder.mkdir()
    out = folder / "result.json"
    with open(folder / "log.txt", "wb") as log:
        try: code = subprocess.run([vx, "--profile", "trusted", "--max-memory=1500", str(here / "run.vx"), name, str(out)], cwd=folder, env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=log, timeout=limit).returncode
        except subprocess.TimeoutExpired: code = "timeout"
    r = json.loads(out.read_text()) if out.exists() and out.stat().st_size else {"import": ["error", f"nothing came back ({code})"], "tests": {}}
    if not r.get("done") and r["import"] is None:
        last = [k for k, v in r["tests"].items() if v[0] == "running"]
        for k in last: r["tests"][k] = ["stopped", str(code)]
        r["stopped"] = str(code)
    results[name] = r
with ThreadPoolExecutor(os.cpu_count() or 2) as pool:
    for _ in pool.map(one, names): pass

total, why = collections.Counter(), collections.Counter()
for name in sorted(results):
    r = results[name]
    c = collections.Counter(v[0] for v in r["tests"].values())
    total += c
    if r["import"]: total["files that do not load" if r["import"][0] == "error" else "files skipped"] += 1
    note = " ".join(r["import"]) if r["import"] else ", ".join(f"{n} {k}" for k, n in c.most_common())
    if "stopped" in r: note += f"  STOPPED ({r['stopped']}) at {[k for k, v in r['tests'].items() if v[0] == 'stopped'][:1]}"; total["files stopped"] += 1
    print(f"{name:32} {note[:200]}")
print("\ntotal:", ", ".join(f"{n} {k}" for k, n in total.most_common()))
print("logs:", work)
json.dump(results, open(work / "all.json", "w"))
expected = here / "expected.json"
passed = {n: sorted(k for k, v in r["tests"].items() if v[0] == "ok") for n, r in results.items()}
if save:
    old = json.loads(expected.read_text()) if expected.exists() and args[2:] else {}
    expected.write_text(json.dumps({**old, **{k: v for k, v in passed.items() if v}}, indent=0, sort_keys=True) + "\n")
elif expected.exists():
    lost = [k for n, ks in json.loads(expected.read_text()).items() if n in results for k in ks if k not in set(passed[n])]
    if lost: print(f"\n{len(lost)} tests passed before and do not now:", *lost[:50], sep="\n  "); sys.exit(1)
