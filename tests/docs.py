#!/usr/bin/env python3
"""Checks the documentation against the program.

    python3 tests/docs.py                         links, and that the reference names every function, method and field of the engine
    python3 tests/docs.py path/to/vx              … and runs the examples of docs/language: a block ```python that is followed by a block ```text has to print exactly that
    python3 tests/docs.py path/to/vx path/to/shot … and the examples of games: a block ```python after the line <!-- game --> runs for 60 frames without a window
"""
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
PAGES = sorted([*ROOT.glob("*.md"), *(ROOT / "docs").rglob("*.md")])
REFERENCE = ROOT / "docs/engine/reference.md"
wrong = []


def without_code(text):
    return re.sub(r"^(\s*)```.*?^\s*```", "", text, flags=re.S | re.M)


def anchors(page):
    """The names that GitHub gives to the headings of a page"""
    seen, names = {}, set()
    for line in without_code(page.read_text(encoding="utf-8")).splitlines():
        if m := re.match(r"#{1,6}\s+(.*)", line):
            title = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", m[1]).replace("`", "").strip().lower()
            name = re.sub(r"[^\w\- ]", "", title).replace(" ", "-")
            n = seen.get(name, -1) + 1
            seen[name] = n
            names.add(f"{name}-{n}" if n else name)
    return names


def links():
    for page in PAGES:
        text = re.sub(r"`[^`\n]*`", "", without_code(page.read_text(encoding="utf-8")))
        for target in re.findall(r"\]\(([^)\s]+)\)", text):
            if re.match(r"[a-z]+:", target):
                continue
            path, _, anchor = target.partition("#")
            to = (page.parent / path).resolve() if path else page
            if not to.exists():
                wrong.append(f"{page.relative_to(ROOT)}: there is no {target}")
            elif anchor and to.suffix == ".md" and anchor not in anchors(to):
                wrong.append(f"{page.relative_to(ROOT)}: {target} leads to no heading")


def names_of_the_engine():
    """What a script can call: read out of the sources, so that nothing is forgotten"""
    functions, methods, fields = set(), set(), set()
    for f in [*(ROOT / "src/engine").glob("*.cpp"), ROOT / "src/physics/flat.cpp"]:
        text = f.read_text(encoding="utf-8")
        functions |= set(re.findall(r'\b(?:def|defineNative)\("([a-z]\w*)"', text))
        methods |= set(re.findall(r'\bmethod\("(\w+)"', text)) | set(re.findall(r'methods\[vm\.str\("(\w+)"\)\]', text))
    engine = (ROOT / "src/engine/engine.cpp").read_text(encoding="utf-8")
    prelude = engine[engine.index("PRELUDE = "):engine.index(')VX";')]
    functions |= {n for n in re.findall(r"^def (\w+)", prelude, flags=re.M) if not n.startswith("_")}
    fields |= {n for n in re.findall(r'"(\w+)"', engine[engine.index("NAMES[] = {\"x\""):].split("}", 1)[0]) if not n.startswith("_")}
    return functions, methods, fields


def reference():
    text = REFERENCE.read_text(encoding="utf-8")
    code = " ".join(re.findall(r"`([^`]+)`", text))
    functions, methods, fields = names_of_the_engine()
    for n in sorted(functions):
        if not re.search(rf"(?<![\w.]){n}\(", code):
            wrong.append(f"reference.md does not describe the function {n}()")
    for n in sorted(methods):
        if not re.search(rf"\.{n}\(", code):
            wrong.append(f"reference.md does not describe the method .{n}()")
    for n in sorted(fields):
        if not re.search(rf"(?<!\w){n}(?!\w)", code):
            wrong.append(f"reference.md does not describe the field {n}")
    # and the other way round: what stands first in a row of a table of functions has to exist
    for n in re.findall(r"^\| `(\w+)\(", text[text.index("## Objects"):], flags=re.M):
        if n not in functions and n not in ("Vec3", "import"):
            wrong.append(f"reference.md describes {n}(), which the engine does not have")
    for n in re.findall(r"^\| `(?:e|b)\.(\w+)\(", text, flags=re.M):
        if n not in methods:
            wrong.append(f"reference.md describes the method .{n}(), which the engine does not have")
    print(f"{len(functions)} functions, {len(methods)} methods, {len(fields)} fields")


def run(vx, shot):
    ran = 0
    for page in PAGES:
        text = page.read_text(encoding="utf-8")
        name = page.relative_to(ROOT)
        for m in re.finditer(r"^```python\n(.*?)^```\n```text\n(.*?)^```", text, flags=re.S | re.M):
            with tempfile.TemporaryDirectory() as tmp:
                f = pathlib.Path(tmp, "example.vx")
                f.write_text(m[1], encoding="utf-8")
                r = subprocess.run([vx, str(f)], cwd=tmp, capture_output=True, encoding="utf-8", timeout=60)
            ran += 1
            if r.stdout != m[2] or r.returncode:
                wrong.append(f"{name}, line {text[:m.start()].count(chr(10)) + 1}: the example prints\n{r.stdout}{r.stderr}instead of\n{m[2]}")
        for m in re.finditer(r"^<!-- game -->\n```python\n(.*?)^```", text, flags=re.S | re.M) if shot else ():
            with tempfile.TemporaryDirectory() as tmp:
                f = pathlib.Path(tmp, "game.vx")
                f.write_text(m[1], encoding="utf-8")
                r = subprocess.run([shot, str(f), "-", "60", "0", "0", "0", "none"], cwd=tmp, capture_output=True, encoding="utf-8", timeout=120)
            ran += 1
            if r.returncode or "There is no" in r.stdout + r.stderr:
                wrong.append(f"{name}, line {text[:m.start()].count(chr(10)) + 1}: the game stops with\n{(r.stdout + r.stderr)[-1500:]}")
    # the modules that the page of the library promises for a profile
    text = (ROOT / "docs/language/library.md").read_text(encoding="utf-8")
    for profile, table in re.findall(r"<!-- modules: (\w+) -->\n(.*?)\n\n", text, flags=re.S):
        names = [n for row in table.splitlines()[2:] for n in re.findall(r"`([a-zA-Z][\w.]*)`", row) if not n.endswith(".svg") and n != "vx"]
        for n in names:
            r = subprocess.run([vx, "--profile", profile, "-c", f"import {n}"], capture_output=True, encoding="utf-8", timeout=60)
            if r.returncode:
                wrong.append(f"library.md: {n} cannot be imported in the profile {profile}")
        print(f"{len(names)} modules in the profile {profile}")
    print(f"{ran} examples")


if __name__ == "__main__":
    links()
    reference()
    if len(sys.argv) > 1:
        run(pathlib.Path(sys.argv[1]).resolve(), pathlib.Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None)
    print("\n".join(wrong) if wrong else "docs: all right")
    sys.exit(1 if wrong else 0)
