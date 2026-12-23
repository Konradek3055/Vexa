#!/bin/bash
# The app in an emulator: starts, draws, opens the menu, plays, survives the home button. Pictures in shots/. Usage: tests/engine/android.sh app.apk
set -u
APK=$1; mkdir -p shots
shot() { adb exec-out screencap -p > "shots/android-$1.png"; }
note() { adb logcat -d > shots/logcat.txt; adb logcat -d -s vxengine:V DEBUG:V AndroidRuntime:V libc:F vulkan:V ActivityManager:W ActivityTaskManager:W | tail -${1:-80}; }
alive() { adb shell pidof dev.vexa.engine > /dev/null && return; echo "The app died: $1"; adb exec-out screencap -p > shots/android-died.png; note; exit 1; }
adb install -r "$APK" || exit 1
adb shell settings put system accelerometer_rotation 0
adb shell settings put system user_rotation 1
adb shell settings put secure immersive_mode_confirmations confirmed
adb logcat -c
adb shell am start -W -n dev.vexa.engine/.Main
for i in $(seq 40); do sleep 3; adb logcat -d -s vxengine | grep -q "First picture" && break; done
sleep 15; alive start; shot 1-start
D=$(adb shell wm density | grep -o '[0-9]*' | tail -1); u() { echo $(( $1 * D / 160 )); }
SIZE=$(adb shell wm size | grep -o '[0-9]*x[0-9]*' | tail -1); A=${SIZE%x*}; B=${SIZE#*x}; W=$(( A > B ? A : B )); H=$(( A > B ? B : A ))
adb shell input tap $(u 37) $(u 37); sleep 12; alive menu; shot 2-menu
adb shell input keyevent 4; sleep 5
adb shell input tap $(( W - $(u 47) )) $(( H - $(u 37) )); sleep 25; alive play; shot 3-play
adb shell input keyevent 4; sleep 5
adb shell input keyevent 3; sleep 4; adb shell am start -n dev.vexa.engine/.Main; sleep 15; alive "coming back"; shot 4-back
note 30
adb logcat -d | grep -E "FATAL|SIGSEGV|SIGABRT" && exit 1
echo "the app: all right"
