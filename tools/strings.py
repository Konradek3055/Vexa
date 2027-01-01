#!/usr/bin/env python3
"""The texts of the interface and their translations.

python3 tools/strings.py            what every language in assets/vx/lang lacks, or has too much
python3 tools/strings.py --check    the same for CI: ends with 1 when a translation has other % than the original, is unknown or when one of the
                                    complete languages (COMPLETE below) lacks a text
python3 tools/strings.py --todo pl  the missing texts of a language as JSON, ready to be filled in
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LANG = ROOT / "assets/vx/lang"
COMPLETE = ["pl", "de", "es", "fr", "uk"]
SOURCES = sorted((ROOT / "platform/desktop").glob("*.cpp"))
# not of the interface: files of other parts
SKIP_FILES = {"lang.cpp", "mcp.cpp", "screen.cpp", "vx_lang.cpp"}
LITERAL = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
# what stands in these calls is not for eyes: files, keys of data, code
NOT_SHOWN = re.compile(r'(has|getenv|_wgetenv|fopen|openFileDialog|find|rfind|strcmp|strncmp|strstr|fprintf|printf|RegisterLanguage|LookupLanguage|AddFontFromFileTTF|exists|'
                       r'makeWindow|texture|text|sorry|MessageBoxW|L|DragDropPayload|SetDragDropPayload|AcceptDragDropPayload|set|str|groupColor|project::create|'
                       r'BeginChild|BeginPopup|OpenPopup|PushID|InvisibleButton|BeginTable|std::string)$')


# the same in every language
SAME = {"Engine", "DLSS, FSR, XeSS", "FSR, XeSS", "Arm ASR", "Snapdragon GSR", "Upscalers", "CONOUT$", "CONIN$", "True", "False", "Documents", "VX Projects", "VX Engine", "VX Engine %s", "VX Engine – ", "Vexa", "XeSS", "NVIDIA DLSS", "Direct3D 11", "Direct3D 12", "Vulkan", "id %d", "Del",
        "Usage: vxengine --export windows|linux|android project.vxp [file]", "note comment", "Graph_", "%s · CC0 · %s", "Konradek3055/Vexa", "VXEngine", "VexaSetup-x64.exe", "VXEngine-android-arm64.apk", "/beta/install.sh | sh", "/SILENT /SUPPRESSMSGBOXES /NORESTART /relaunch=1", "clear sky", "stable", "Usage: vxengine --plugin list [--online] | check folder | pack folder file.vxplugin | add project.vxp id|folder|file [--online] | remove project.vxp id", "what it looks at", "film", "systemctl poweroff > /dev/null 2>&1", "shutdown -h now > /dev/null 2>&1", "%.0f MB", "failed (-1)", "failed (-2)", "failed (-4)",
        "NVIDIA, the NVIDIA logo, GeForce RTX and DLSS are trademarks and/or registered trademarks of NVIDIA Corporation in the U.S. and other countries."}


def unescape(t):
    return t.replace('\\n', '\n').replace('\\"', '"').replace('\\\\', '\\')


def conversions(t):
    return re.findall(r'%[-+#0-9.*]*[hlLzjt]*[a-zA-Z]', t.replace('%%', ''))


def strip_comments(s):
    return re.sub(r'("(?:[^"\\\n]|\\.)*")|//[^\n]*|/\*.*?\*/', lambda m: m.group(1) or '', s, flags=re.S)


def texts():
    out = {}
    for f in SOURCES:
        if f.name in SKIP_FILES:
            continue
        s = strip_comments(f.read_text(encoding='utf-8'))
        s = re.sub(r'R"\((.*?)\)"', '""', s, flags=re.S)
        s = re.sub(r'#include[^\n]*', '', s)
        s = re.sub(r'\bWAIT = "(?:[^"\\]|\\.)*"', '', s)       # a script, not a text
        s = re.sub(r'"\s*\n\s*"', '', s)                       # a text over several lines is one text
        for m in LITERAL.finditer(s):
            raw = m.group(1)
            forced = re.search(r'(?<![A-Za-z_])([TL]\(|item\("[a-z]+", |list\((?=")|\{"[A-Z][^"]*", )$', s[max(0, m.start() - 60):m.start()])
            t = unescape(raw).split('##')[0]
            if not re.search(r'[A-Za-z]{2}', re.sub(r'%[-+#0-9.*]*[hlLzjt]*[a-zA-Z]', '', t)):
                continue
            if "/usr/" in t or ":\\" in t:
                continue
            if not forced:
                if not (re.match(r'[A-Z]', t) or ' ' in t.strip()) or '|*.' in t or re.fullmatch(r'[A-Z_0-9]+', t) or '\\' in t:
                    continue
                before = s[max(0, m.start() - 300):m.start()]
                call = re.search(r'([A-Za-z_][A-Za-z_0-9:]*)\((?:[^()"]|\([^()]*\)|"(?:[^"\\]|\\.)*")*$', before)
                if call and NOT_SHOWN.search(call.group(1)):
                    continue
                if re.search(r'(==|!=)\s*$|\[$|"[a-z_]+",\s*$', before) and not re.search(r'(\?|\{"[a-z0-9_]+",)[^;]*$', before[-60:]):
                    continue
            if t not in SAME and not re.fullmatch(r'((Ctrl|Alt|Shift|Esc|F\d+|[A-Z,])([+, /]+|$))+', t) and 'json.loads' not in t:
                out.setdefault(t, f.name)
    for m in re.finditer(r'\{"\w+", "\.\w+", "([^"]+)"', (ROOT / "src/app/video.cpp").read_text(encoding='utf-8')):       # kinds of video
        out.setdefault(m.group(1), "video.cpp")
    for f in ("filmmaker.cpp", "video.cpp", "mp4join.cpp"):                                                                 # what can go wrong with a film
        for m in re.finditer(r'(?:\berr(?:or)? = |return )"([A-Z][^"]*)";', (ROOT / "src/app" / f).read_text(encoding='utf-8')):
            if m.group(1) != "PNG":
                out.setdefault(m.group(1), f)
    for m in re.finditer(r'(?:error = |return |push_back\()"([A-Z][^"]*)"', (ROOT / "src/app/plugins.cpp").read_text(encoding='utf-8')):
        if ": " in m.group(1) or " " not in m.group(1)[-9:]: out.setdefault(m.group(1), "plugins.cpp")
    for p in sorted(ROOT.glob("assets/vx/plugins/*/plugin.json")) + sorted(ROOT.glob("plugins/*/plugin.json")):
        j = json.loads(p.read_text(encoding='utf-8'))
        for x in [j] + j.get("components", []):
            for k in ("name", "about"):
                if x.get(k):
                    out.setdefault(x[k], p.parent.name + "/plugin.json")
    for t in json.loads((ROOT / "assets/vx/templates.json").read_text(encoding='utf-8')):
        for k in ("name", "about", "kind"):
            if t.get(k):
                out.setdefault(t[k], "templates.json")
    return out


def unwrapped():
    """Texts that the program shows but never translates: those of a condition in a call of ImGui, without T() or L()."""
    out = []
    for f in SOURCES:
        if f.name in SKIP_FILES:
            continue
        for i, line in enumerate(strip_comments(f.read_text(encoding='utf-8')).split('\n')):
            for m in re.finditer(r'ImGui::(?:Button|SmallButton|Selectable|MenuItem|Text\w*|SetTooltip|BeginCombo|Checkbox)\([^;]*?[?:] ("(?:[^"\\]|\\.)*[A-Za-z]{2}(?:[^"\\]|\\.)*")', line):
                if not m.group(1).startswith('"[') and m.group(1)[1:-1] not in SAME:
                    out.append(f"{f.name}:{i + 1}: {m.group(1)}")
    return out


def main():
    have = texts()
    if "--list" in sys.argv:
        print("\n".join(json.dumps(t, ensure_ascii=False) + "\t" + f for t, f in have.items()))
        return 0
    if "--todo" in sys.argv:
        code = sys.argv[sys.argv.index("--todo") + 1]
        p = LANG / f"{code}.json"
        done = json.loads(p.read_text(encoding='utf-8'))["texts"] if p.exists() else {}
        print(json.dumps({t: "" for t in have if t not in done}, ensure_ascii=False, indent=0))
        return 0
    bad = 0
    for t in unwrapped():
        print(f"without T() or L(): {t}")
        bad += 1
    for p in sorted(LANG.glob("*.json")):
        j = json.loads(p.read_text(encoding='utf-8'))
        lacks = [t for t in have if not j["texts"].get(t)]
        extra = [t for t in j["texts"] if t not in have]
        wrong = [t for t, v in j["texts"].items() if v and conversions(t) != conversions(v) or "##" in v]
        if j.get("base"): lacks = []                             # a variant: the rest is in the language it belongs to
        print(f"{p.stem} ({j['name']}): {len(have) - len(lacks)} of {len(have)} texts")
        for title, group, counts in (("lacks", lacks, p.stem in COMPLETE), ("not in the program any more", extra, True), ("other % than the original", wrong, True)):
            for t in group:
                print(f"   {title}: {json.dumps(t, ensure_ascii=False)}")
            bad += len(group) if counts else 0
    return 1 if bad and "--check" in sys.argv else 0


sys.exit(main())
