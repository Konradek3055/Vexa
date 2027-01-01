#!/usr/bin/env python3
"""Compiles src/render/shaders/*.hlsl for every graphics API and writes src/render/shaders_embedded.cpp.

Only needed after a change of a shader: the result is in the repository, so building the engine needs no shader compiler.
    DXC=/path/to/dxc  WINE=wine  FXC=/path/to/fxc.exe  python3 tools/build_shaders.py [--check | --all]
dxc makes SPIR-V (Vulkan) and DXIL (Direct3D 12). Direct3D 11 needs the old compiler d3dcompiler_47.dll: Windows has it and this script
calls it itself; elsewhere tools/fxc.cpp, a small program around it, runs in Wine. (The fxc.exe of the Windows SDK is another program with
other arguments, so it is never taken.) On Windows dxc is looked for in DXC, the Vulkan SDK and PATH; the one of the Windows SDK cannot
make SPIR-V and is passed over."""
import ctypes, shutil
import hashlib, os, pathlib, pickle, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "src/render/shaders"
OUT = ROOT / "src/render/shaders_embedded.cpp"
DXC, FXC, WINE = os.environ.get("DXC", "dxc"), os.environ.get("FXC", "fxc.exe"), os.environ.get("WINE", "wine")
# name: file, entry, stage, defines
LIST = {n: ("mesh.hlsl", n, s, []) for n, s in [("shadowVs", "vs"), ("shadowCutPs", "ps"), ("meshVs", "vs"), ("prePs", "ps"), ("motionPs", "ps"), ("motionCutPs", "ps"), ("litPs", "ps"), ("maskPs", "ps"), ("aroundPs", "ps")]}
LIST |= {n: ("mesh.hlsl", n, n[-2:].lower(), []) for n in ("waterVs", "waterPs", "waterMotionPs", "decalPs", "glassPs", "glassMotionPs", "tintVs", "tintPs")} | {n: ("mesh.hlsl", n, n[-2:].lower(), ["GRASS"]) for n in ("grassVs", "grassPrePs", "grassMotionPs", "grassPs")}
LIST |= {"shadowSkinVs": ("mesh.hlsl", "shadowVs", "vs", ["SKIN"]), "meshSkinVs": ("mesh.hlsl", "meshVs", "vs", ["SKIN"]), "tintSkinVs": ("mesh.hlsl", "tintVs", "vs", ["SKIN"])}
LIST |= {n: ("flat.hlsl", n, n[-2:].lower(), []) for n in ("flatVs", "flatPs", "lineVs", "linePs", "particleVs", "particlePs", "swarmVs", "swarmPs", "swarmMotionPs")}
LIST |= {n: ("screen.hlsl", n, n[-2:].lower(), []) for n in ("fullVs", "partVs", "partDepthPs", "skyPs", "cloudsOverPs", "envSkyPs", "envSpecularPs", "aroundPackPs", "envDiffusePs", "cubeDownPs", "aoPs", "edgeBlurPs", "reflectPs", "hazePs", "hazeOverPs", "taaPs", "edgeFastPs", "edgeFindPs", "edgeWeightPs", "edgeMixPs", "bloomDownPs", "bloomUpPs", "finalPs", "copyPs", "copyDepthPs", "maskOfPs", "gatherFramePs", "doubtPs", "developPs", "contactPs", "motionBlurPs", "lensPs", "mirrorCalmPs", "adaptPs", "rainPs", "shrinkPs", "localPs", "localBlurPs", "lensBrightPs", "streakPs", "lensGlassPs", "smallerPs", "fewerPs", "pointsPs", "tintBlurPs", "sunTintPs")}
LIST |= {n: ("bounce.hlsl", n, "ps", []) for n in ("bounceScreenPs", "rememberPs", "gatherPs", "calmPs", "widenPs", "sunGatherPs", "sunCalmPs", "lampCalmPs", "lampMixPs")}
LIST |= {n: ("puffs.hlsl", n, n[-2:].lower(), []) for n in ("puffVs", "puffPs", "puffShadeVs", "puffShadePs", "puffOverPs")}
LIST |= {n: ("liquid.hlsl", n, n[-2:].lower(), []) for n in ("dropVs", "dropPs", "thickPs", "calmDropsPs", "liquidPs", "dropsDepthPs", "dropSunVs", "dropSunPs", "dropSunDepthPs")}
LIST |= {n: ("gsr.hlsl", n, "ps", []) for n in ("gsrMovePs", "gsrPs")}

# ray tracing: shader model 6.5, not for Direct3D 11
RAYS = {"puffRayVs": ("puffs.hlsl", "puffVs", "vs", ["RAYS"]), "puffRayPs": ("puffs.hlsl", "puffPs", "ps", ["RAYS"])} | {n: ("rays.hlsl", n, "ps", []) for n in ("bouncePs", "rememberRayPs", "reflectRayPs", "sunRayPs", "lampRayPs", "aoRayPs", "hazeRayPs", "probeRaysPs", "probeLightPs", "probeFarPs", "probeAtPs", "probeSeenPs")} | {"litRayPs": ("mesh.hlsl", "litPs", "ps", ["RAYS"]), "waterRayPs": ("mesh.hlsl", "waterPs", "ps", ["RAYS"]), "decalRayPs": ("mesh.hlsl", "decalPs", "ps", ["RAYS"]), "glassRayPs": ("mesh.hlsl", "glassPs", "ps", ["RAYS"]), "grassRayPs": ("mesh.hlsl", "grassPs", "ps", ["RAYS", "GRASS"])}
LIST |= RAYS

def digest():
    h = hashlib.sha256()
    for p in sorted(SRC.glob("*.hlsl")): h.update(p.read_bytes().replace(b"\r\n", b"\n"))
    h.update(repr(sorted(LIST.items())).encode())
    return h.hexdigest()[:16]

CACHE = pathlib.Path(os.environ.get("XDG_CACHE_HOME") or pathlib.Path.home() / ".cache") / "vexa-shaders"

def whole(file, seen=None):
    """A source with all that it includes, for the name in the cache: only what changed is compiled again."""
    seen = set() if seen is None else seen
    if file in seen: return ""
    seen.add(file)
    text = (SRC / file).read_text(encoding="utf-8")
    return text + "".join(whole(f, seen) for f in re.findall(r'^\s*#include\s+"([^"]+)"', text, re.M))

def build(name, tmp):
    file, entry, stage, defs = LIST[name]
    key = hashlib.sha256(repr((whole(file), entry, stage, defs, name in RAYS, DXC, pathlib.Path(__file__).read_text(encoding="utf-8").split("def main")[0])).encode()).hexdigest()
    kept = CACHE / key
    if kept.exists() and "--all" not in sys.argv: return name, pickle.loads(kept.read_bytes()), []
    name, res, errors = compiled(name, tmp)
    if not errors:
        CACHE.mkdir(parents=True, exist_ok=True)
        part = CACHE / f"{key}.{os.getpid()}.{name}"
        part.write_bytes(pickle.dumps(res)); part.replace(kept)
    return name, res, errors

def findDxc():
    """The first dxc that can make SPIR-V, or nothing."""
    exe = "dxc.exe" if os.name == "nt" else "dxc"
    places = [os.environ.get("DXC"), *(str(pathlib.Path(os.environ[k]) / "Bin" / exe) for k in ("VULKAN_SDK", "VK_SDK_PATH") if os.environ.get(k))]
    if os.name == "nt": places += sorted((str(x) for x in pathlib.Path("C:/VulkanSDK").glob("*/Bin/dxc.exe")), reverse=True)
    places += [str(pathlib.Path(d) / exe) for d in os.environ.get("PATH", "").split(os.pathsep) if d]
    with tempfile.TemporaryDirectory() as t:
        probe = pathlib.Path(t) / "probe.hlsl"
        probe.write_text("float4 main() : SV_Target { return 1; }")
        for place in dict.fromkeys(filter(None, places)):
            place = shutil.which(place)
            if not place: continue
            try: r = subprocess.run([place, "-T", "ps_6_0", "-E", "main", "-spirv", str(probe), "-Fo", str(probe) + ".spv"], capture_output=True)
            except OSError: continue
            if not r.returncode: return os.path.abspath(place)
    return None

def d3d11(file, entry, profile, defs):
    """Compiles with the d3dcompiler_47.dll of Windows: (code, None) or (None, what is wrong)."""
    class Macro(ctypes.Structure): _fields_ = [("name", ctypes.c_char_p), ("value", ctypes.c_char_p)]
    def take(blob):                          # ID3DBlob: 2 Release, 3 GetBufferPointer, 4 GetBufferSize
        if not blob: return b""
        table = ctypes.cast(blob, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]
        at = ctypes.WINFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p)(table[3])(blob)
        size = ctypes.WINFUNCTYPE(ctypes.c_size_t, ctypes.c_void_p)(table[4])(blob)
        data = ctypes.string_at(at, size)
        ctypes.WINFUNCTYPE(ctypes.c_ulong, ctypes.c_void_p)(table[2])(blob)
        return data
    f = ctypes.WinDLL("d3dcompiler_47.dll").D3DCompileFromFile
    f.restype = ctypes.c_long
    f.argtypes = [ctypes.c_wchar_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_uint, ctypes.c_uint, ctypes.c_void_p, ctypes.c_void_p]
    macros = (Macro * (len(defs) + 1))(*[Macro(d.encode(), b"1") for d in defs])
    code, text = ctypes.c_void_p(), ctypes.c_void_p()
    # 1: files beside the source may be included; strictness and optimisation level 3 as in fxc.cpp
    r = f(str(SRC / file), macros, 1, entry.encode(), profile.encode(), (1 << 11) | (1 << 15), 0, ctypes.byref(code), ctypes.byref(text))
    said, made = take(text.value), take(code.value)
    return (made, None) if r >= 0 else (None, said.decode(errors="replace").strip("\0\n") or f"failed 0x{r & 0xffffffff:08x}")

def run(args, env=None):
    r = subprocess.run(args, cwd=SRC, capture_output=True, text=True, env=env, errors="replace")
    return r.returncode, r.stdout + r.stderr

def compiled(name, tmp):
    file, entry, stage, defs = LIST[name]
    res, errors = {}, []
    d = [x for k in defs for x in ("-D", k)]
    model = "6_5" if name in RAYS else "6_0"
    for kind, extra in (("spirv", ["-spirv", "-fspv-target-env=vulkan1.1" + ("spirv1.4" if name in RAYS else ""), "-fvk-b-shift", "0", "0", "-fvk-s-shift", "16", "0", "-fvk-use-dx-layout"]), ("dxil", ["-Qstrip_debug", "-Qstrip_reflect"])):
        out = tmp / f"{name}.{kind}"
        code, text = run([DXC, "-T", f"{stage}_{model}", "-E", entry, "-O3", *d, *extra, file, "-Fo", str(out), *(["-fspv-entrypoint-name=main"] if kind == "spirv" else [])])
        if code: errors.append(f"{name} ({kind}): {text[:3000]}")
        else:
            res[kind] = out.read_bytes()
            at = res[kind].find(b"SFI0") if kind == "dxil" else -1
            if at > 0 and res[kind][at + 8] & 1: errors.append(f"{name}: counts with doubles (a literal without f in a ? b : c), many cards cannot")
    if name in RAYS: return name, res, errors
    if os.name == "nt":
        made, wrong = d3d11(file, entry, f"{stage}_5_0", ["D3D11", *defs])
        if wrong: errors.append(f"{name} (d3d11): {wrong[:3000]}")
        else: res["dxbc"] = made
        return name, res, errors
    out = tmp / f"{name}.dxbc"
    env = {k: os.environ[k] for k in ("HOME", "PATH", "SystemRoot", "TEMP", "WINEPREFIX") if k in os.environ} | {"WINEDEBUG": "-all"}
    for _ in range(4):                      # Wine sometimes loses its server while starting
        code, text = run([*([WINE] if WINE else []), FXC, file, entry, f"{stage}_5_0", str(out), "D3D11", *defs], env)
        if not code or "error X" in text: break
    if code or not out.exists(): errors.append(f"{name} (d3d11): {text[:3000]}")
    else: res["dxbc"] = out.read_bytes()
    return name, res, errors

def main():
    # --out file: for this computer only, the file of the repository stays as it is
    goal = pathlib.Path(sys.argv[sys.argv.index("--out") + 1]).resolve() if "--out" in sys.argv[:-1] else OUT
    head = f"// Generated by tools/build_shaders.py from src/render/shaders – do not edit by hand. {digest()}"
    if "--check" in sys.argv:
        ok = OUT.exists() and OUT.open(encoding="utf-8").readline().strip() == head
        print("shaders: up to date" if ok else "shaders: run tools/build_shaders.py")
        return 0 if ok else 1
    if OUT.exists() and OUT.open(encoding="utf-8").readline().strip() == head and "--all" not in sys.argv:
        print("shaders: up to date, nothing to do (--all compiles them anyway). They fit every graphics card: its driver finishes them when the engine starts.")
        return 0
    global DXC
    sys.stdout.reconfigure(errors="replace")            # the console of Windows does not know every letter
    DXC = findDxc()
    if not DXC:
        print("No dxc that makes SPIR-V was found. Install the Vulkan SDK (https://vulkan.lunarg.com), or take dxc from\n"
              "https://github.com/microsoft/DirectXShaderCompiler/releases and set DXC to the path of its dxc" + (".exe" if os.name == "nt" else "") + ".\n"
              "Building the engine does not need this: the compiled shaders are in the repository.")
        return 1
    with tempfile.TemporaryDirectory() as t, ThreadPoolExecutor(2) as pool:
        done = list(pool.map(lambda n: build(n, pathlib.Path(t)), LIST))
    errors = [e for _, _, es in done for e in es]
    for e in errors: print(e)
    if errors: return 1
    lines = [head, '#include "../gpu/gpu.h"', "", "#include <cstring>", "", "namespace vxe::gpu {", "namespace {"]
    for name, res, _ in done:
        for kind, data in res.items():
            lines.append(f"const unsigned char {name}_{kind}[] = {{")
            lines += [",".join(map(str, data[i:i + 48])) + "," for i in range(0, len(data), 48)]
            lines.append("};")
    lines += ["const ShaderCode all[] = {"]
    lines += [f'    {{"{n}", {n}_spirv, {n}_dxil, {f"{n}_dxbc" if "dxbc" in r else "nullptr"}, sizeof {n}_spirv, sizeof {n}_dxil, {f"sizeof {n}_dxbc" if "dxbc" in r else "0"}}},' for n, r, _ in done]
    lines += ["};", "}  // namespace", "", "const ShaderCode* findShader(const char* name) {", "    for (const ShaderCode& s : all) if (!strcmp(s.name, name)) return &s;", "    return nullptr;", "}", "", "}  // namespace vxe::gpu", ""]
    goal.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    print(f"{len(done)} shaders, {sum(len(d) for _, r, _ in done for d in r.values()) // 1024} KB")
    return 0
sys.exit(main())
