#!/bin/sh
# The library of the engine (photographed materials, models, skies) is not in this repository: this gets it, about 1.1 GB, each file once and checked by its SHA-256.
#   ./get_assets.sh all | materials | models | skies [--to folder]   without --to: the folder "library" beside this file
set -e
list=$(cd "$(dirname "$0")" && pwd)/assets/vx/library/files.txt
base=$(cd "$(dirname "$0")" && pwd)/library
to=; want=
while [ $# -gt 0 ]; do
  case $1 in
    --to) [ -n "$2" ] || { echo "--to needs a folder"; exit 1; }; mkdir -p "$2" "$base"; to=$(cd "$2" && pwd); printf %s "$to" > "$base/where.txt"; shift ;;
    all) want="$want material model sky" ;;
    materials) want="$want material" ;;
    models) want="$want model" ;;
    skies) want="$want sky" ;;
    *) echo "Usage: $0 all | materials | models | skies [--to folder]"; exit 1 ;;
  esac
  shift
done
[ -n "$want" ] || { echo "Usage: $0 all | materials | models | skies [--to folder]"; awk '!/^#/ { s[$3] += $2 } END { for (k in s) printf "  %-10s %5.0f MB\n", k, s[k] / 1048576 }' "$list"; exit 1; }
[ -n "$to" ] || { [ -f "$base/where.txt" ] && to=$(cat "$base/where.txt") || to=$base; }
mkdir -p "$to"
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
grep -v '^#' "$list" | while read -r sum size kind path url; do
  case " $want " in *" $kind "*) [ "$(wc -c 2>/dev/null < "$to/$path" || echo 0)" -eq "$size" ] || echo "$sum $size $kind $path $url" ;; esac
done > "$work/need"
[ -s "$work/need" ] || { echo "Everything is there: $to"; exit 0; }
awk -v to="$to" '{ n++; s += $2 } END { printf "%d files, %.0f MB -> %s\n", n, s / 1048576, to }' "$work/need"
split -l 60 "$work/need" "$work/part."
bad=0
for p in "$work"/part.*; do
  while read -r sum size kind path url; do printf 'url = "%s"\noutput = "%s/%s.part"\n' "$url" "$to" "$path"; done < "$p" > "$work/config"
  curl --silent --show-error --fail --location --proto =https --create-dirs --retry 4 --connect-timeout 15 --parallel --parallel-max 10 --config "$work/config" || true
  while read -r sum size kind path url; do
    f=$to/$path
    if [ -f "$f.part" ] && [ "$( (sha256sum "$f.part" 2>/dev/null || shasum -a 256 "$f.part") | cut -d' ' -f1)" = "$sum" ]; then mv -f "$f.part" "$f"; else rm -f "$f.part"; bad=$((bad + 1)); echo "missing: $path"; fi
  done < "$p"
  echo "  $(basename "$p" | sed 's/part.//') done"
done
[ $bad -eq 0 ] || { echo "$bad files are missing. Start it again: only these are loaded."; exit 1; }
echo "Done. The editor shows them in the panel Library."
