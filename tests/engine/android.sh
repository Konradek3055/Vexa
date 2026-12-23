#!/bin/bash
# The app in an emulator: starts, draws, opens the menu, plays, survives the home button. Pictures in shots/. Usage: tests/engine/android.sh app.apk
set -u
APK=$1; mkdir -p shots
shot() { adb exec-out screencap -p > "shots/android-$1.png"; }
note() { adb logcat -d > shots/logcat.txt; adb logcat -d -s vxengine:V DEBUG:V AndroidRuntime:V libc:F vulkan:V NativeActivity:V | tail -${1:-80}; }
alive() { adb shell pidof dev.vexa.engine > /dev/null && return; echo "The app died: $1"; adb exec-out screencap -p > shots/android-died.png; note; exit 1; }
adb install -r "$APK" || exit 1
adb shell wm size 1170x540; adb shell wm density 200          # a phone held sideways; small, because the emulator draws without a graphics card
adb shell settings put secure immersive_mode_confirmations confirmed
adb logcat -c
adb shell am start -W -n dev.vexa.engine/.Main
for i in $(seq 40); do sleep 3; adb logcat -d -s vxengine | grep -q "First picture" && break; done
sleep 15; alive start; shot 1-start
W=1170 H=540; u() { echo $(( $1 * 200 / 160 )); }
read -r L T R B <<< "$(adb logcat -d -s vxengine | grep -o 'Edges: .*' | tail -1 | cut -c8-)"; L=${L:-0} T=${T:-0} R=${R:-0} B=${B:-0}
echo "edges: $L $T $R $B"
adb shell input tap $(u $((37 + L))) $(u $((37 + T))); sleep 8; alive menu; shot 2-menu
adb shell input tap $(u $((110 + L))) $(u $((282 + T))); sleep 10; alive scripts; shot 3-scripts
adb shell input keyevent 4; sleep 5
adb shell input tap $(( W - $(u $((47 + R))) )) $(( H - $(u $((37 + B))) )); sleep 15; alive play; shot 4-play
adb shell input keyevent 4; sleep 5
PID=$(adb shell pidof dev.vexa.engine)
adb shell input keyevent 3; sleep 4; adb shell am start -n dev.vexa.engine/.Main; sleep 12; alive "coming back"; shot 5-back
[ "$(adb shell pidof dev.vexa.engine)" = "$PID" ] || { echo "The app was started again instead of coming back"; note; exit 1; }
note 30
adb logcat -d | grep -E "FATAL|SIGSEGV|SIGABRT" && exit 1
echo "the app: all right"
