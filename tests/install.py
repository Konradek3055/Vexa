#!/usr/bin/env python3
"""`vxpm install NAME` puts packages where every program of the user finds them; a project keeps its own. Needs the net.

    python3 tests/install.py ./vx         (vxpm must lie beside it)
"""
import os, pathlib, subprocess, sys, tempfile
vx = str(pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "vx").resolve())
pm = str(pathlib.Path(vx).with_name("vxpm.exe" if os.name == "nt" else "vxpm"))
PM = {"install", "uninstall", "list", "init", "add", "help"}
work = pathlib.Path(tempfile.mkdtemp(prefix="vxinst"))
(home := work / "home").mkdir()
env = {**os.environ, "HOME": str(home), "USERPROFILE": str(home), "PYTHONUTF8": "1"}
env.pop("VX_HOME", None)
bad = 0
def run(*args, cwd, code=0):
    global bad
    r = subprocess.run([pm if args and args[0] in PM else vx, *args], cwd=cwd, env=env, capture_output=True, encoding="utf-8", errors="replace", timeout=300)
    if (r.returncode == 0) != (code == 0): bad += 1; print("FAIL", args, r.returncode, r.stdout, r.stderr)
    return r.stdout + r.stderr
def check(name, ok, more=""):
    global bad
    bad += not ok
    print("ok  " if ok else "FAIL", name, "" if ok else more)
a, b = work / "here", work / "somewhere else"
a.mkdir(); b.mkdir()
(b / "prog.vx").write_text("import idna, sys\nprint(idna.encode('zażółć.pl').decode())\n", encoding="utf-8")
out = run("install", "idna==3.7", cwd=a)
check("install", "+ idna 3.7" in out, out)
check("nothing beside the program", not list(a.iterdir()), str(list(a.iterdir())))
check("a program in another folder finds it", "xn--" in run(str(b / "prog.vx"), cwd=work))
check("also from its own folder", "xn--" in run("prog.vx", cwd=b))
check("list", "idna 3.7" in run("list", cwd=b))
check("again: nothing to do", "installed already" in run("install", "idna", cwd=b))
out = run("install", "-U", "idna", cwd=b)
check("newer", "installed already" not in out and "+ idna" not in run("install", "idna", cwd=a), out)
(b / "requirements.txt").write_text("# what it needs\nsix>=1.16   # small\n\nidna\n")
check("requirements.txt", "+ six" in run("install", "-r", "requirements.txt", cwd=b))
check("pm without a project", "six" in run("list", cwd=a) and not list(a.iterdir()))
run("init", cwd=a)
run("add", "idna==3.6", cwd=a)
(a / "v.vx").write_text("from importlib.metadata import version\nimport idna\nprint(idna.__version__)\n")
check("a project keeps its own version", "3.6" in run("v.vx", cwd=a) and "idna 3.6" in run("list", cwd=a))
check("-g inside a project", "six" in run("list", "-g", cwd=a))
check("unknown package", "not found" in run("install", "no-such-package-vexa-1", cwd=b, code=1))
check("uninstall", "- six" in run("uninstall", "six", cwd=b))
check("is gone", "six" not in run("list", cwd=b))
check("help", "vxpm install" in run("help", cwd=b))
run("install", "requests", "flask", "rich", "beautifulsoup4", cwd=b)
(b / "web.vx").write_text("""import requests, flask, rich, bs4
print(requests.get("https://pypi.org/pypi/idna/json", timeout=30).json()["info"]["name"])
print(bs4.BeautifulSoup("<p>hi <b>you</b></p>", "html.parser").b.text)
rich.print("[bold]rich[/bold]")
app = flask.Flask("x")
@app.route("/")
def index(): return "flask"
print(app.test_client().get("/").data.decode())
""", encoding="utf-8")
out = run("web.vx", cwd=b)
check("requests over https, flask, rich, beautifulsoup4", out.split() == ["idna", "you", "rich", "flask"], out[-1500:])
# two programs with a job each, like python and pip
check("vxpm install, in a project folder", "+ six" in run("install", "six", cwd=a) and "six" not in (a / "vx.toml").read_text() and "six" in run("list", "-g", cwd=a) and "six" not in run("list", cwd=a))
check("vxpm uninstall", "- six" in run("uninstall", "six", cwd=a))
check("vx -m vxpm", "idna" in subprocess.run([vx, "-m", "vxpm", "list", "-g"], cwd=a, env=env, capture_output=True, encoding="utf-8").stdout)
r = subprocess.run([pm, str(b / "prog.vx")], cwd=b, env=env, capture_output=True, encoding="utf-8")
check("vxpm runs no programs", r.returncode == 2 and "unknown command" in r.stderr, r.stderr)
r = subprocess.run([vx, "install", "six"], cwd=b, env=env, capture_output=True, encoding="utf-8")
check("vx installs no packages", r.returncode == 2 and "vxpm install" in r.stderr, r.stderr)
check("vxpm is a program of its own", pathlib.Path(pm).stat().st_size * 4 < pathlib.Path(vx).stat().st_size)
print("all good" if not bad else f"{bad} failed")
sys.exit(bad != 0)
