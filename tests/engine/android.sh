#!/bin/bash
# The app in an emulator: starts with the projects, makes one from a template, opens the menu, plays, survives the home button. Pictures in shots/. Usage: tests/engine/android.sh app.apk [exported-game.apk]
set -u
APK=$1; mkdir -p shots
# waits until the app says it, at most a minute
says() { for i in $(seq 45); do adb logcat -d -s vxengine | grep "Shows:" | tail -1 | grep -q "Shows: $1" && { sleep 3; return; }; alive "$1"; sleep 2; done; echo "The app does not show: $1"; shot 9-wrong; note; exit 1; }
shot() { adb exec-out screencap -p > "shots/android-$1.png"; }
note() { adb logcat -d > shots/logcat.txt; adb logcat -d -s vxengine:V DEBUG:V AndroidRuntime:V libc:F vulkan:V NativeActivity:V | tail -${1:-80}; }
alive() { adb shell pidof dev.vexa.engine > /dev/null && return; echo "The app died: $1"; adb exec-out screencap -p > shots/android-died.png; note; exit 1; }
adb install -r "$APK" || exit 1
adb shell wm size 1170x540; adb shell wm density 200          # a phone held sideways; small, because the emulator draws without a graphics card
adb shell settings put secure immersive_mode_confirmations confirmed
adb shell settings put global hide_error_dialogs 1             # the slow system of the emulator complains about its own programs
sleep 60                                                     # a phone that has just started is busy with itself
adb logcat -c
adb shell am start -W -n dev.vexa.engine/.Main
for i in $(seq 40); do sleep 3; adb logcat -d -s vxengine | grep -q "A frame takes" && break; done
says projects; alive start; shot 0-start
W=1170 H=540; u() { echo $(( $1 * 200 / 160 )); }
read -r WW WH <<< "$(adb logcat -d -s vxengine | grep -o 'Window: .*' | tail -1 | cut -c9-)"
read -r L T R B <<< "$(adb logcat -d -s vxengine | grep -o 'Edges: .*' | tail -1 | cut -c8-)"; T=$(( ${T:-0} + (H - ${WH:-540}) * 160 / 200 )) L=${L:-0} R=${R:-0} B=${B:-0}
echo "window: $WW $WH, begins at: $L $T"
adb shell input tap $(( WW / 2 - 158 )) $(( H - WH / 2 + 164 )); sleep 6; shot 0-projects        # the question about the library at the first start: not now
adb shell input tap $(u $((60 + L))) $(u $((132 + T))); sleep 8; shot 1-new
adb shell input tap $(u $((290 + L))) $(u $((190 + T))); sleep 8; shot 1-name
adb shell input tap $(u $((WW * 80 / 200 + 104))) $(u $((T + WH * 80 / 200 + 70))); says scene; shot 1-scene
adb shell input tap $(u $((37 + L))) $(u $((37 + T))); says menu; shot 2-menu
# the menu says where its entries lie; the numbers are pixels of the window
for i in $(seq 30); do                                       # a slow emulator needs a while for the pictures in which the menu finds its height
    read -r PX PY <<< "$(adb logcat -d -s vxengine | grep -o 'Place: Scripts .*' | tail -1 | cut -c16-)"
    [ -n "${PY:-}" ] && break; sleep 2
done
[ -n "${PY:-}" ] || { echo "The menu does not say where its entries are"; note; exit 1; }
adb shell input tap "$PX" $((PY + H - ${WH:-$H})); says Scripts; shot 3-scripts
adb shell input keyevent 4; says scene
adb shell input tap $(( W - $(u $((47 + R))) )) $(( H - $(u $((37 + B))) )); says game; sleep 5; shot 4-play
adb shell input keyevent 4; says scene
PID=$(adb shell pidof dev.vexa.engine)
adb shell input keyevent 3; sleep 4; adb shell am start -n dev.vexa.engine/.Main; sleep 12; alive "coming back"; shot 5-back
[ "$(adb shell pidof dev.vexa.engine)" = "$PID" ] || { echo "The app was started again instead of coming back"; note; exit 1; }
note 30
adb logcat -d | grep -E "FATAL|SIGSEGV|SIGABRT" && exit 1
echo "the app: all right"
if [ -n "${2:-}" ]; then
    adb shell am force-stop dev.vexa.engine; adb logcat -c
    adb install -r "$2" || exit 1
    adb shell am start -W -n my.games.courtyard/dev.vexa.engine.Main
    for i in $(seq 60); do adb logcat -d -s vxengine | grep -q "Shows: the game Courtyard" && break; sleep 2; done
    sleep 10; shot 6-exported
    adb logcat -d -s vxengine | grep -q "Shows: the game Courtyard" || { echo "The exported game does not start"; note; exit 1; }
    adb shell pidof my.games.courtyard > /dev/null || { echo "The exported game died"; note; exit 1; }
    adb logcat -d | grep -E "FATAL|SIGSEGV|SIGABRT" && exit 1
    echo "the exported game: all right"
fi
