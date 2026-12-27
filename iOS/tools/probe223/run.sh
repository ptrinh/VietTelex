#!/bin/bash
# Chẩn đoán #223: khung bàn phím mà app chủ nhận được ở lần hiện đầu. run.sh <UDID> <VietTelexKeyboard.appex|-> <variant>...
U=$1; APP=$2; shift 2; D=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d); B=$W/HostProbe.app; X=$B/PlugIns/KB.appex; V=/private/tmp/hostprobe-variant
mkdir -p $X; cp $D/host-Info.plist $B/Info.plist; cp $D/kb-Info.plist $X/Info.plist
C="xcrun -sdk iphonesimulator swiftc -target arm64-apple-ios17.0-simulator"
cp $D/host.swift $W/main.swift; $C $W/main.swift -o $B/HostProbe 2>&1 | grep error:
$C -parse-as-library -application-extension -module-name KB $D/kb.swift -Xlinker -e -Xlinker _NSExtensionMain -o $X/KB 2>&1 | grep error:
[ -d "$APP" ] && { cp -R "$APP" $B/PlugIns/VT.appex; plutil -replace CFBundleIdentifier -string test.hostprobe.vt $B/PlugIns/VT.appex/Info.plist; codesign -s - -f --deep $B/PlugIns/VT.appex; }
codesign -s - -f $X; codesign -s - -f $B
s() { xcrun simctl spawn $U "$@"; }
s defaults write com.apple.keyboard.preferences AutomaticMinimizationEnabled -bool false; s defaults write com.apple.Preferences AutomaticMinimizationEnabled -bool false
xcrun simctl install $U $B || exit 1
setkb() { local P=com.apple.keyboard.preferences E="en_US@sw=QWERTY;hw=Automatic"
  s defaults write -g AppleKeyboards -array "$1" "$E"; s defaults write $P KeyboardLastUsed "$1"
  s defaults write $P KeyboardLastUsedForLanguage -dict NonASCII "$1" vi_VN "$1"; s defaults write $P KeyboardsCurrentAndNext -array "$1" "$1" "$E"; }
s defaults write -g AppleKeyboardsExpanded -int 1
setkb test.hostprobe.kb; sleep 2; xcrun simctl shutdown $U; xcrun simctl boot $U; xcrun simctl bootstatus $U >/dev/null; sleep 30
for v in "$@"; do
  case $v in viettelex*) setkb test.hostprobe.vt;; apple*) setkb "vi_VN-Telex@sw=QWERTY;hw=Automatic";; *) setkb test.hostprobe.kb;; esac
  echo $v > $V; xcrun simctl terminate $U test.hostprobe 2>/dev/null
  pkill -f "$U.*KB.appex/KB"; case $v in *cold*) pkill -f "$U.*VT.appex/";; esac; sleep 2
  L=$(xcrun simctl get_app_container $U test.hostprobe data)/Documents/log.txt; rm -f $L
  xcrun simctl launch $U test.hostprobe >/dev/null; sleep 7; [ -n "$SHOTS" ] && xcrun simctl io $U screenshot $SHOTS/$v.png >/dev/null 2>&1
  for i in $(seq 40); do grep -q DONE $L 2>/dev/null && break; sleep 1; done
  echo "######## $v"; case $v in apple*) ;; *) grep -q "modes.*test.hostprobe" $L || { echo "error: bàn phím thử chưa bật"; cat $L | head -3; s defaults read -g AppleKeyboards; s pluginkit -m -p com.apple.keyboard-service; exit 1; };; esac; grep -v "Hide" $L; s log show --last 25s --style compact --predicate 'eventMessage CONTAINS "KBPROBE"' 2>/dev/null | grep -o "KBPROBE.*" | head -14
done
rm -f $V; rm -rf $W
