#!/bin/sh
# Installs Vexa (the VX language, and on Linux x64 the engine) for the current user. No root needed.
#
#   curl -fsSL https://raw.githubusercontent.com/Konradek3055/Vexa/beta/install.sh | sh
#
# Linux x64 and ARM64 with glibc 2.35 or newer (Ubuntu 22.04, Debian 12, Fedora 36 …) and Termux on Android ARM64.
# Run from an unpacked archive it installs the files beside it and downloads nothing.
#   sh install.sh --uninstall      removes the program; packages and settings in ~/.vx stay
set -eu
REPO=${VEXA_REPO:-Konradek3055/Vexa}
TAG=${VEXA_TAG:-nightly}
say() { printf '%s\n' "$*"; }
fail() { printf 'install.sh: %s\n' "$*" >&2; exit 1; }
HOME_DIR=${VX_HOME:-$HOME/.vx}
TERMUX=
case "${PREFIX:-}" in */com.termux/*) TERMUX=1 ;; esac
if [ -n "$TERMUX" ]; then BIN=$PREFIX/bin; else BIN=$HOME_DIR/bin; fi       # the folder of Termux is in PATH already
MARK='# Vexa'

if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$BIN/vx" "$BIN/vxpm" "$BIN/vxengine"
    rm -rf "$HOME_DIR/engine"
    for f in "$HOME/.profile" "$HOME/.bash_profile" "$HOME/.bash_login" "$HOME/.bashrc" "$HOME/.zshrc"; do
        if [ -f "$f" ] && grep -q "$MARK\$" "$f"; then grep -v "$MARK\$" "$f" > "$f.vexa" || true; cat "$f.vexa" > "$f"; rm -f "$f.vexa"; fi
    done
    say "Vexa is removed. Packages and settings are still in $HOME_DIR."
    exit 0
fi

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
HERE=$(cd "$(dirname "$0")" 2>/dev/null && pwd || true)
if [ -n "$HERE" ] && [ -f "$HERE/vexa.package" ] && [ -f "$HERE/vx" ]; then
    FROM=$HERE
else
    case "$(uname -s) $(uname -m)" in
        "Linux x86_64"|"Linux amd64") KIND=linux-x64 ;;
        "Linux aarch64"|"Linux arm64") KIND=linux-arm64 ;;
        *) fail "there is no package for $(uname -s) $(uname -m)" ;;
    esac
    if [ -n "$TERMUX" ]; then
        [ "$KIND" = linux-arm64 ] || fail "Termux needs a 64-bit ARM phone"
        KIND=android-arm64
    fi
    FILE=vexa-$KIND.tar.gz
    URL=https://github.com/$REPO/releases/download/$TAG
    if command -v curl >/dev/null 2>&1; then get() { curl -fsSL "$1" -o "$2"; }
    elif command -v wget >/dev/null 2>&1; then get() { wget -qO "$2" "$1"; }
    else fail "curl or wget is needed"; fi
    say "Downloading $FILE ..."
    get "$URL/$FILE" "$WORK/$FILE" || fail "cannot download $URL/$FILE"
    get "$URL/SHA256SUMS" "$WORK/SHA256SUMS" || fail "cannot download the checksums"
    WANT=$(sed -n "s/^\([0-9a-f]\{64\}\)[ *]*$FILE\$/\1/p" "$WORK/SHA256SUMS")
    [ -n "$WANT" ] || fail "no checksum for $FILE"
    HAVE=$(sha256sum "$WORK/$FILE" | cut -d' ' -f1)
    [ "$WANT" = "$HAVE" ] || fail "$FILE is damaged (wrong SHA-256)"
    mkdir "$WORK/files"
    tar -xzf "$WORK/$FILE" -C "$WORK/files"
    FROM=$WORK/files
fi

mkdir -p "$BIN"
put() { cp "$1" "$2.new"; chmod 755 "$2.new"; mv -f "$2.new" "$2"; }        # works while an older one runs
put "$FROM/vx" "$BIN/vx"
rm -f "$BIN/vxpm"          # older installations had a link to vx here
put "$FROM/vxpm" "$BIN/vxpm"
"$BIN/vx" --version >/dev/null 2>&1 || {
    "$BIN/vx" --version || true
    fail "vx does not start on this system (see the message above)"
}
if [ -f "$FROM/engine/vxengine" ]; then
    rm -rf "$HOME_DIR/engine"
    mkdir -p "$HOME_DIR/engine"
    cp -R "$FROM/engine/." "$HOME_DIR/engine/"
    ln -sf "$HOME_DIR/engine/vxengine" "$BIN/vxengine"
fi

NEW=
case ":$PATH:" in
    *":$BIN:"*) ;;
    *)
        NEW=1
        for f in "$HOME/.profile" "$HOME/.bash_profile" "$HOME/.bash_login" "$HOME/.bashrc" "$HOME/.zshrc"; do
            [ -f "$f" ] || [ "$f" = "$HOME/.profile" ] || continue
            grep -q "$MARK\$" "$f" 2>/dev/null || printf '\nexport PATH="%s:$PATH"  %s\n' "$BIN" "$MARK" >> "$f"
        done ;;
esac
say "$("$BIN/vx" --version) is installed: $BIN/vx"
if [ -n "$NEW" ]; then say "Open a new terminal, or type:  export PATH=\"$BIN:\$PATH\""; fi
say "Try:  vx            (console)"
say "      vxpm install requests"
