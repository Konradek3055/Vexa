#!/bin/bash
# Checks that an APK is signed with the release key: android.sh app.apk [older.apk]
# The certificate must be the one in android.sha256 (a phone installs an update only when it is the same as before).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
apksigner=${BUILD_TOOLS:-$(ls -d "$ANDROID_HOME"/build-tools/* | sort -V | tail -1)}/apksigner
cert() { "$apksigner" verify --print-certs "$1" | sed -n 's/^.*certificate SHA-256 digest: //p' | head -1; }

"$apksigner" verify --verbose --print-certs "$1" | grep -v "certificate DN"      # the name of the owner is not for the log
now=$(cert "$1")
want=$(grep -v '^#' "$here/android.sha256" 2> /dev/null | tr -d ' :\n' | tr 'A-F' 'a-f' || true)
[ -n "$want" ] || { echo "::error::packaging/signing/android.sha256 is empty; the certificate of this APK is $now"; exit 1; }
[ "$now" = "$want" ] || { echo "::error::wrong certificate: $now, expected $want"; exit 1; }
echo "The certificate is the release certificate: $now"
if [ -n "${2:-}" ] && [ -f "$2" ]; then
    before=$(cert "$2" || true)
    if [ "$before" = "$now" ]; then echo "The published APK has the same certificate: this one installs over it."
    else echo "::warning::The published APK has another certificate (${before:-none}): it has to be removed from the phone once."; fi
fi
