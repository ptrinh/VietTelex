#!/bin/bash
# record.sh [--build-app] [--udid <simulator udid>] [--test testTake]
# Quay một lượt App Preview: bật `simctl io recordVideo` trong lúc XCUITest (Driver/PreviewDriver.swift)
# bấm thật lên app + bàn phím VietTelex. Kết quả ở iOS/build/preview-video/out:
#   raw.mov (hình quay gốc, chưa phụ đề) · marks.txt (mốc thời gian từng bước) · rec-start.txt
# Sau đó chạy compose.sh để ra file 886×1920 có phụ đề.
#
# App phải là bản RELEASE (không cờ DEBUG): bản Debug có công tắc "Giả lập đã mua Plus" và các
# lối tắt chụp màn hình — không được xuất hiện trong video gửi App Store.
# Simulator: dùng lại máy đang có, không tạo máy mới. Bàn phím VietTelex phải đã được thêm trong
# Cài đặt của simulator (một lần).
set -euo pipefail
cd "$(dirname "$0")/../.."                       # iOS/
IOS=$PWD
B=$IOS/build/preview-video
OUT=$B/out
UDID=904A6001-5753-403F-98B3-BBB46852534B        # iPhone 17 (máy thử chung của project)
TEST=testTake
BUILD_APP=0
while [ $# -gt 0 ]; do
  case "$1" in
    --build-app) BUILD_APP=1 ;;
    --udid) UDID=$2; shift ;;
    --test) TEST=$2; shift ;;
    *) echo "unknown argument: $1" >&2; exit 2 ;;
  esac
  shift
done
GATE=${CPU_GATE:-$HOME/ClaudeCode/tools/cpu-gate.sh}
gate() { if [ -x "$GATE" ]; then "$GATE"; fi; }
now() { perl -MTime::HiRes=time -e 'printf "%.3f\n", time'; }
mkdir -p "$B/drv" "$OUT"

APP=$B/app/Build/Products/Release-iphonesimulator/VietTelexApp.app
if [ $BUILD_APP = 1 ] || [ ! -d "$APP" ]; then
  gate
  xcodegen generate >/dev/null
  xcodebuild -project VietTelex-iOS.xcodeproj -scheme VietTelexApp -configuration Release \
    -destination "id=$UDID" -derivedDataPath "$B/app" -jobs 2 ONLY_ACTIVE_ARCH=YES build > "$B/app-build.log" 2>&1 \
    || { grep -E "error:" "$B/app-build.log" | head; exit 1; }
fi
# Chốt chặn: `focusTryIt` chỉ nằm trong khối #if DEBUG của app ⇒ có nó là build sai cấu hình.
if LC_ALL=C grep -a -q focusTryIt "$APP/VietTelexApp"; then
  echo "app was built with DEBUG — refusing to record" >&2; exit 1
fi
echo "app: $(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP/Info.plist")" \
     "($(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$APP/Info.plist")) Release, commit $(git rev-parse --short HEAD)"

gate
rsync -a --delete tools/preview-video/project.yml tools/preview-video/Driver "$B/drv/"
(cd "$B/drv" && xcodegen generate >/dev/null)
xcodebuild -project "$B/drv/PreviewDrv.xcodeproj" -scheme Driver -destination "id=$UDID" \
  -derivedDataPath "$B/dd" -jobs 2 build-for-testing > "$B/drv-build.log" 2>&1 \
  || { grep -E "error:" "$B/drv-build.log" | head; exit 1; }
XCTESTRUN=$(ls "$B"/dd/Build/Products/*.xctestrun | head -1)

BOOTED_HERE=0
if ! xcrun simctl list devices | grep "$UDID" | grep -q Booted; then
  gate
  xcrun simctl boot "$UDID"; xcrun simctl bootstatus "$UDID" -b >/dev/null
  BOOTED_HERE=1
fi
xcrun simctl install "$UDID" "$APP"
xcrun simctl status_bar "$UDID" override --time "9:41" --batteryState charged --batteryLevel 100 \
  --cellularBars 4 --wifiBars 3 --operatorName "" --dataNetwork wifi --wifiMode active --cellularMode active
# Simulator không cửa sổ coi như có bàn phím cứng ⇒ iOS thu bàn phím mềm xuống dưới màn hình.
# Tắt tự thu trong lúc quay, xong trả lại giá trị cũ.
KBD=com.apple.keyboard.preferences
OLD_MIN=$(xcrun simctl spawn "$UDID" defaults read $KBD AutomaticMinimizationEnabled 2>/dev/null || echo unset)
xcrun simctl spawn "$UDID" defaults write $KBD AutomaticMinimizationEnabled -bool NO
REC=
cleanup() {
  if [ -n "$REC" ] && kill -0 "$REC" 2>/dev/null; then kill -INT "$REC"; wait "$REC" 2>/dev/null || true; fi
  case "$OLD_MIN" in
    1) xcrun simctl spawn "$UDID" defaults write $KBD AutomaticMinimizationEnabled -bool YES ;;
    unset) xcrun simctl spawn "$UDID" defaults delete $KBD AutomaticMinimizationEnabled 2>/dev/null || true ;;
  esac
  if [ $BOOTED_HERE = 1 ]; then xcrun simctl shutdown "$UDID"; fi
}
trap cleanup EXIT

rm -f "$OUT/ready" "$OUT/go" "$OUT/marks.txt" "$OUT/raw.mov" "$OUT/final-text.txt"
TEST_RUNNER_PREVIEW_OUT=$OUT TEST_RUNNER_PREVIEW_HANDSHAKE=1 xcodebuild test-without-building \
  -xctestrun "$XCTESTRUN" -destination "id=$UDID" -only-testing:"Driver/PreviewDriver/$TEST" > "$B/drive.log" 2>&1 &
TESTPID=$!
# Test chuẩn bị xong (app mở, bàn phím VietTelex đã chọn) thì ghi `ready` và chờ `go`.
for _ in $(seq 1 1200); do
  [ -f "$OUT/ready" ] && break
  kill -0 $TESTPID 2>/dev/null || break
  sleep 0.1
done
if [ -f "$OUT/ready" ]; then
  xcrun simctl io "$UDID" recordVideo --codec h264 --force "$OUT/raw.mov" > "$B/rec.log" 2>&1 &
  REC=$!
  for _ in $(seq 1 100); do grep -q "Recording started" "$B/rec.log" && break; sleep 0.1; done
  now > "$OUT/rec-start.txt"
  sleep 0.5
  touch "$OUT/go"
fi
STATUS=0
wait $TESTPID || STATUS=$?
if [ -n "$REC" ]; then kill -INT "$REC"; wait "$REC" 2>/dev/null || true; REC=; fi
grep -E "error:|XCTAssert|Test Case.*(passed|failed)" "$B/drive.log" | head -8 || true
[ -f "$OUT/final-text.txt" ] && echo "final text: $(cat "$OUT/final-text.txt")"
[ -f "$OUT/raw.mov" ] && ls -la "$OUT/raw.mov"
exit $STATUS
