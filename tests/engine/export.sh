#!/bin/bash
# Exports games and starts them: tests/engine/export.sh path/to/vxengine [player.apk] [out-folder]
# With an APK: also the app (checked by apksigner and aapt2 when BUILD_TOOLS is set), and Windows when the APK carries its player.
set -euo pipefail
ENGINE=$(realpath "$1"); APK=${2:-}; OUT=$(realpath -m "${3:-export-test}")
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
export XDG_CONFIG_HOME=$OUT/config; mkdir -p "$OUT"
P="$OUT/Żółty kot"; rm -rf "$P"; mkdir -p "$P/.vx" "$P/build"; cp "$ROOT/assets/vx/courtyard/"* "$P/"; echo old > "$P/build/old.png"        # the old build must not go into the new one
cp "$P/yard.glb" "$P/yard_twin.glb"; "$ENGINE" --export linux "$P/courtyard.vxp" "$OUT/game"; rm "$P/yard_twin.glb"
python3 - "$OUT/game" <<'P'
import sys, zipfile, json
z = zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None
n = z.namelist(); assert "game.vxp" in n and "yard.glb" in n and not any("build" in x or ".vx/" in x for x in n), n
assert json.loads(z.read("game.vxp"))["export"]["package"] == "my.games.courtyard"
assert "yard_twin.glb" not in n and json.loads(z.read("same.json")) == {"yard_twin.glb": "yard.glb"}, "equal files lie in a game once"
P
if [ -z "${NO_RUN:-}" ] && command -v xvfb-run > /dev/null; then            # NO_RUN: a machine without Vulkan
    mkdir -p "$OUT/alone"; cp "$OUT/game" "$OUT/alone/"           # from an empty folder: everything must be in the file
    cd "$OUT/alone"; rc=0; timeout 30 xvfb-run -a -s "-screen 0 1280x720x24" ./game > "$OUT/log.txt" 2>&1 || rc=$?; cd - > /dev/null
    [ $rc = 124 ] || { echo "the game ended by itself: $rc"; tail -20 "$OUT/log.txt"; exit 1; }
    ! grep -iE "cannot|error in|Graphics:" "$OUT/log.txt"
fi
# a large game: a folder, its files in pieces, what is the same only once
cp "$P/yard.glb" "$P/yard_again.glb"; python3 - "$P" <<'P'
import json, sys
p = json.load(open(sys.argv[1] + "/courtyard.vxp")); p.setdefault("export", {})["parts"] = 2; json.dump(p, open(sys.argv[1] + "/large.vxp", "w"))
P
rm -rf "$OUT/big"; echo "who made it" > "$P/CREDITS.txt"; WHERE=$("$ENGINE" --export linux "$P/large.vxp" "$OUT/big/game"); BIG=$(dirname "$WHERE")
mkdir "$BIG/data"; echo old > "$BIG/data/000.vxd"; echo old > "$BIG/Content/models_007.vxpak"; echo mine > "$BIG/Content/notes.txt"; touch -d "2020-01-01" "$BIG/Content/"textures_000.vxpak
python3 - "$P" <<'P'
import json, sys
p = json.load(open(sys.argv[1] + "/large.vxp")); p["export"]["version"] = "2.0"; json.dump(p, open(sys.argv[1] + "/large.vxp", "w"))
P
"$ENGINE" --export linux "$P/large.vxp" "$OUT/big/game" > /dev/null       # again: only what is new is written, what an older version left is gone, what is not ours stays
python3 - "$WHERE" "$P" <<'P'
import sys, zipfile, json, os
exe = sys.argv[1]; root = os.path.dirname(exe); data = os.path.join(root, "Content"); Z = {}
m = json.load(open(data + "/manifest.json")); packs = m["packs"]; assert m["format"] == "vexa-game" and m["version"] == "2.0", m
assert not {"data"} & set(os.listdir(root)) and {"Content", "CREDITS.txt", os.path.basename(exe)} <= set(os.listdir(root)), os.listdir(root)
assert sorted(os.listdir(data)) == sorted([*packs, "manifest.json", "notes.txt"]), os.listdir(data)
assert {n.split("_")[0].split(".")[0] for n in packs} >= {"game", "models", "textures"}, packs
assert all(os.path.getsize(f"{data}/{n}") == e["size"] for n, e in packs.items())
assert os.path.getmtime(data + "/textures_000.vxpak") < 1.6e9, "an unchanged pack was written again"
assert zipfile.ZipFile(exe).namelist() == ["player.json"]
g = zipfile.ZipFile(data + "/game.vxpak"); files = json.loads(g.read("files.json")); assert json.loads(g.read("game.vxp"))["export"]["version"] == "2.0"
def get(w): p, n = w.split("/"); Z.setdefault(p, zipfile.ZipFile(f"{data}/{p}")); return Z[p].read(n)
for n, w in files.items(): assert b"".join(map(get, w)) == open(os.path.join(sys.argv[2], n), "rb").read(), n
assert files["yard.glb"] == files["yard_again.glb"]
P
if [ -z "${NO_RUN:-}" ] && command -v xvfb-run > /dev/null; then
    cd /; rc=0; timeout 30 xvfb-run -a -s "-screen 0 1280x720x24" "$WHERE" > "$OUT/log2.txt" 2>&1 || rc=$?; cd - > /dev/null
    [ $rc = 124 ] || { echo "the large game ended by itself: $rc"; tail -20 "$OUT/log2.txt"; exit 1; }
    ! grep -iE "cannot|error in|Graphics:|There is no" "$OUT/log2.txt"
    # a pack that was cut short is named, and the game does not begin
    cp -r "$BIG" "$OUT/cut"; truncate -s -100 "$OUT/cut/Content/models_000.vxpak"; rc=0; timeout 30 xvfb-run -a "$OUT/cut/$(basename "$WHERE")" > "$OUT/log3.txt" 2>&1 || rc=$?
    grep -q "Content/models_000.vxpak" "$OUT/log3.txt" && [ $rc != 124 ] && [ $rc != 0 ]; rm -rf "$OUT/cut"
fi
# smaller textures: in the game, not in the project
SUM=$(cat "$P/yard.glb" | sha256sum)
python3 - "$P" <<'P'
import json, sys
p = json.load(open(sys.argv[1] + "/courtyard.vxp")); p.setdefault("export", {})["texture"] = 64; json.dump(p, open(sys.argv[1] + "/small.vxp", "w"))
P
"$ENGINE" --export linux "$P/small.vxp" "$OUT/tiny" > /dev/null
python3 - "$OUT/tiny" "$P" <<'P'
import sys, zipfile, json, struct
z = zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None
def images(b):
    n = struct.unpack("<I", b[12:16])[0]; j = json.loads(b[20:20 + n]); assert struct.unpack("<I", b[8:12])[0] == len(b)
    for i in j.get("images", []):
        v = j["bufferViews"][i["bufferView"]]; d = b[28 + n + v["byteOffset"]:][:v["byteLength"]]
        if d[1:4] == b"PNG": yield struct.unpack(">II", d[16:24])
        else:
            k = 2
            while not (0xC0 <= d[k + 1] <= 0xC2): k += 2 + struct.unpack(">H", d[k + 2:k + 4])[0]
            yield struct.unpack(">HH", d[k + 5:k + 9])
new, old = z.read("yard.glb"), open(sys.argv[2] + "/yard.glb", "rb").read()
a, b = list(images(new)), list(images(old)); assert len(a) == len(b) and all(max(x) <= 64 for x in a), a
P
[ "$SUM" = "$(cat "$P/yard.glb" | sha256sum)" ]
rm "$P/yard_again.glb" "$P/CREDITS.txt" "$P/large.vxp" "$P/small.vxp"
if [ -n "$APK" ]; then
    mkdir -p "$(dirname "$ENGINE")/players"; cp "$APK" "$(dirname "$ENGINE")/players/vxengine.apk"
    "$ENGINE" --export android "$P/courtyard.vxp" "$OUT/game.apk"
    cp "$OUT/game.apk" "$OUT/first.apk"
    "$ENGINE" --export android "$P/courtyard.vxp" "$OUT/game.apk"
    if [ -n "${BUILD_TOOLS:-}" ]; then
        cert() { "$BUILD_TOOLS/apksigner" verify --print-certs "$1" | grep "SHA-256 digest" | head -1; }
        "$BUILD_TOOLS/apksigner" verify "$OUT/game.apk"
        [ "$(cert "$OUT/game.apk")" = "$(cert "$OUT/first.apk")" ]
        "$BUILD_TOOLS/zipalign" -c -P 16 4 "$OUT/game.apk"
        "$BUILD_TOOLS/aapt2" dump badging "$OUT/game.apk" > "$OUT/badging.txt"
        grep -q "package: name='my.games.courtyard' versionCode='1' versionName='1.0'" "$OUT/badging.txt"
        grep -q "application-label:'Courtyard'" "$OUT/badging.txt"
        ! grep -q uses-permission "$OUT/badging.txt"
    fi
    if unzip -l "$APK" | grep -q assets/players/windows-x64.exe; then
        "$ENGINE" --export windows "$P/courtyard.vxp" "$OUT/game.exe"
        python3 -c "import sys, zipfile; assert zipfile.ZipFile(sys.argv[1]).testzip() is None" "$OUT/game.exe"
    fi
fi
echo "export: all right"
