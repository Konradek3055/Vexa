#!/usr/bin/env python3
"""Packs the library modules written in VX (src/vx/lib/*.vx) into src/vx/lib_embedded.cpp.

    python3 tools/embed_lib.py            write the file
    python3 tools/embed_lib.py --check    fail when it is out of date (used by CI)

The file name is the module name (os.path.vx = os.path). A first line `# profile: standard` or `# profile: trusted` keeps
the module out of weaker profiles. The text is cut into pieces below 16 KB, the limit of MSVC for one string literal.
"""
import pathlib, sys

root = pathlib.Path(__file__).resolve().parent.parent
LIMIT = 12000
out = ["// Made by tools/embed_lib.py from src/vx/lib/*.vx – do not edit; run the script after changing a module.",
       '#include "lib_embedded.h"', "", "namespace vx {", "namespace {"]
table = []
sources = [(p.stem, p) for p in sorted((root / "src/vx/lib").glob("*.vx"))]
sources += [("_include/" + p.name, p) for p in sorted((root / "include").glob("vx*"))]       # no modules: `vx build` writes them for the compiler
ALIASES = {"os.path": ("posixpath", "ntpath")}       # the same source under other names; it looks at __name__
for i, (name, p) in enumerate(sources):
    text = p.read_text(encoding="utf-8")
    level = {"# profile: standard": 1, "# profile: trusted": 2}.get(text.split("\n", 1)[0].strip(), 0)
    parts, cur, size = [], [], 0
    for line in text.splitlines(keepends=True):
        n = len(line.encode())
        if size + n > LIMIT:
            parts.append("".join(cur))
            cur, size = [], 0
        cur.append(line)
        size += n
    parts.append("".join(cur))
    if ')VX"' in text:
        sys.exit(f"{p.name}: the text must not contain )VX\"")
    out.append(f"const char* const M{i}[] = {{" + ", ".join(f'R"VX({t})VX"' for t in parts) + ", nullptr};")
    table += [f'    {{"{n}", {level}, M{i}}},' for n in (name, *ALIASES.get(name, ()))]
out += ["}  // namespace", "", "const LibModule LIB_MODULES[] = {", *table, "    {nullptr, 0, nullptr}};", "", "}  // namespace vx", ""]
target = root / "src/vx/lib_embedded.cpp"
data = "\n".join(out)
if "--check" in sys.argv:
    if not target.exists() or target.read_text(encoding="utf-8") != data:
        sys.exit("src/vx/lib_embedded.cpp is out of date: run python3 tools/embed_lib.py")
else:
    if not target.exists() or target.read_text(encoding="utf-8") != data:
        target.write_text(data, encoding="utf-8")
    print(f"{len(table)} modules")
