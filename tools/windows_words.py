#!/usr/bin/env python3
"""Names that windows.h takes away: small, near, far, min and max without NOMINMAX … GCC and MinGW do not mind, Visual Studio ends with errors that nobody understands.
Looks at every source that includes windows.h."""
import re, sys
from pathlib import Path
root = Path(__file__).resolve().parent.parent
bad = 0
for f in sorted([*root.glob("platform/desktop/*.cpp"), *root.glob("src/**/*.cpp"), *root.glob("tools/*.cpp")]):
    s = f.read_text(encoding="utf-8", errors="replace")
    if "<windows.h>" not in s: continue
    code = re.sub(r'R"(\w*)\(.*?\)\1"|"(?:[^"\\\n]|\\.)*"|//[^\n]*|/\*.*?\*/', lambda m: "\n" * m.group(0).count("\n"), s, flags=re.S)
    undone = set(re.findall(r"#\s*undef\s+(\w+)", code))
    for n, line in enumerate(code.split("\n"), 1):
        for w in re.findall(r"(?<![\w.])(?:auto|int|float|double|bool|const|size_t|V3|std::\w+(?:<[^;]*>)?)[\s&*]+(small|near|far|interface)\b", line):
            if w not in undone: print(f"{f.relative_to(root)}:{n}: '{w}' is a word of windows.h"); bad += 1
    if "NOMINMAX" not in s and re.search(r"std::(?:min|max)\(", code): print(f"{f.relative_to(root)}: windows.h without NOMINMAX, and std::min or std::max"); bad += 1
sys.exit(bad > 0)
