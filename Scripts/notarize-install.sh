#!/bin/zsh
# Build → Developer ID sign (hardened runtime) → notarize → staple → install.
# macOS 26 requires input methods to be NOTARIZED to register as input sources.
#
# One-time setup (run yourself, interactive, so the secret never passes through
# the agent). First create an app-specific password at appleid.apple.com
# (Sign-In and Security → App-Specific Passwords), then:
#   xcrun notarytool store-credentials VietTelexNotary \
#         --apple-id <your-apple-id-email> --team-id 84T567KMYD
#   (paste the app-specific password when prompted)
set -e
cd "$(dirname "$0")/.."

SIGN_ID="Developer ID Application: SENPRINTS LLC (84T567KMYD)"
PROFILE="VietTelexNotary"
# Notarize with an App Store Connect API key when one is given (ASC_KEY_PATH, ASC_KEY_ID, ASC_ISSUER_ID; e.g.
# touchenv run --intent "<why>" ASC_KEY_PATH:file -- <this script>, which also works with the screen locked after a
# touchenv grant), else with the notarytool keychain profile (readable only while the screen is unlocked).
NOTARY_AUTH=(--keychain-profile "$PROFILE")
if [ -n "${ASC_KEY_PATH:-}" ] && [ -n "${ASC_KEY_ID:-}" ] && [ -n "${ASC_ISSUER_ID:-}" ]; then
    NOTARY_AUTH=(--key "$ASC_KEY_PATH" --key-id "$ASC_KEY_ID" --issuer "$ASC_ISSUER_ID")
fi
DEST="$HOME/Library/Input Methods/VietTelex.app"
SCRATCH="${TMPDIR:-/tmp}/viettelex-notarize"
LSREG=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister

# Mỗi vòng xcodebuild build/test đăng ký thêm một VietTelex.app CÙNG bundle id với
# LaunchServices (xoá thư mục KHÔNG huỷ đăng ký — đo 13/09/2026: 4 bản ghi trong khi
# mdfind thấy 1). Khi IMK relaunch input method nó có thể chọn bản thừa: 23/09/2026
# một bản Debug cũ trong DerivedData được khởi động và chiếm luôn IMK connection của
# bản Release đã cài (gõ sai chữ, Enter xuống dòng thay vì gửi). Huỷ đăng ký MỌI bản
# ngoài $DEST, kể cả khi script fail giữa chừng (trap EXIT) — chính ca fail sau build
# để lại bản ghi mới. -u chỉ xoá bản ghi LaunchServices, không đụng file.
unregister_stray_copies() {
  "$LSREG" -dump 2>/dev/null | grep -E '^path:.*/VietTelex\.app \(0x' \
    | sed -E 's/^path: *//; s/ \(0x[0-9a-f]+\)$//' \
    | while IFS= read -r reg; do
        [ "$reg" = "$DEST" ] && continue
        "$LSREG" -u "$reg" >/dev/null 2>&1 && echo "  lsregister -u (bản thừa): $reg"
      done
}
trap unregister_stray_copies EXIT

echo "→ building"
xcodegen generate >/dev/null 2>&1 || true
# Explicit derivedDataPath: multiple stale DerivedData dirs made the old
# `ls | head -1` pick an OUTDATED build (shipped old icons/name once). Build
# and install from ONE deterministic location.
DERIVED="${TMPDIR:-/tmp}/viettelex-derived"
APP="$DERIVED/Build/Products/Release/VietTelex.app"
# Remove the previous product FIRST: with the old `| grep … || true` a FAILED build
# still found last run's app here and signed/notarized/installed it as if new.
rm -rf "$DERIVED/Build/Products/Release"
set -o pipefail   # xcodebuild's failure must reach `set -e`, not vanish into `| grep`
xcodebuild -project VietTelex.xcodeproj -scheme VietTelex \
           -configuration Release -destination 'platform=macOS' \
           -derivedDataPath "$DERIVED" \
           build | { grep -E "^\*\* BUILD|^error:|: error:" || true; }
BUILD_RC=${pipestatus[1]}
set +o pipefail   # scoped to the build: later pipes (spctl | head …) keep their old semantics
# pipefail + `set -e` KHÔNG dừng script ở đây (zsh: nhóm lệnh cuối đường ống thành công thì
# cả đường ống được coi là thành công). Bản 2.0.0 dựng ĐỎ ở build phase kiểm tra mà script
# vẫn ký và phát hành sản phẩm dở: bước Strip của Xcode chưa chạy ⇒ file thực thi to gấp
# đôi (10 MB thay vì 4,9 MB). Xét mã thoát của xcodebuild một cách tường minh.
[ "$BUILD_RC" -eq 0 ] || { echo "xcodebuild failed (exit $BUILD_RC) — refusing to sign a partial build"; exit 1; }
[ -d "$APP" ] || { echo "build product not found: $APP"; exit 1; }
SRC_VER=$(plutil -extract CFBundleShortVersionString raw App/Resources/Info.plist)
APP_VER=$(plutil -extract CFBundleShortVersionString raw "$APP/Contents/Info.plist")
[ "$SRC_VER" = "$APP_VER" ] || {
  echo "built app is $APP_VER but App/Resources/Info.plist says $SRC_VER — refusing"; exit 1; }

# Bước Strip của Xcode phải đã chạy (STRIP_STYLE=all): còn bảng ký hiệu đầy đủ nghĩa là
# build dừng giữa chừng. Bản đã strip có ~1.400 ký hiệu mỗi kiến trúc, chưa strip ~20.000.
for arch in $(lipo -archs "$APP/Contents/MacOS/VietTelex"); do
  NSYM=$(nm -arch "$arch" "$APP/Contents/MacOS/VietTelex" 2>/dev/null | wc -l | tr -d ' ')
  [ "$NSYM" -lt 5000 ] || { echo "binary ($arch) is not stripped: $NSYM symbols — refusing"; exit 1; }
done

echo "→ cleaning stray legacy code seal + Developer ID sign + hardened runtime"
# xcodebuild leaves a legacy top-level Contents/CodeResources that no valid app
# (Apple's own IMEs, normal .apps) has. Strip it and the existing seal,
# then sign fresh so the bundle matches a clean modern signature.
rm -f "$APP/Contents/CodeResources"
codesign --remove-signature "$APP" 2>/dev/null || true
source Scripts/icloud-profile.sh      # → $ENTITLEMENTS (+ embedded.provisionprofile nếu có)
codesign --force --options runtime --timestamp \
         --entitlements "$ENTITLEMENTS" \
         --sign "$SIGN_ID" "$APP"
Scripts/verify-launchable.sh "$APP"   # chứng chỉ ký ∈ profile, entitlement ⊆ profile (lỗi 1.8.7)
if [ -f "$APP/Contents/CodeResources" ]; then
  echo "  WARNING: stray Contents/CodeResources reappeared after signing"; fi

echo "→ zipping + submitting to Apple notary (waits for result)"
mkdir -p "$SCRATCH"
ZIP="$SCRATCH/VietTelex.zip"
/usr/bin/ditto -c -k --keepParent "$APP" "$ZIP"
xcrun notarytool submit "$ZIP" "${NOTARY_AUTH[@]}" --wait

echo "→ stapling the ticket"
xcrun stapler staple "$APP"
xcrun stapler validate "$APP"

echo "→ installing to $DEST"
pkill -x VietTelex 2>/dev/null || true
rm -rf "$DEST"
/usr/bin/ditto "$APP" "$DEST"
"$LSREG" -f "$DEST"
unregister_stray_copies
spctl -a -t exec -vv "$DEST" 2>&1 | head -2
# DO NOT blanket-reset the Accessibility grant here (it used to, forcing a
# re-grant on EVERY install). The designated requirement is identity-based
# (identifier + team), so a same-identity re-sign normally keeps the grant
# valid. When macOS does wedge the grant anyway, the app now DETECTS it
# (trusted but tap-create refused) and walks the user through remove+re-add
# via the menu status line — see TerminalTapController.trustLooksStale.
pkill -x VietTelex 2>/dev/null || true

echo "Done. Log out / log in ONCE (first install only), then add it: Keyboard → Input Sources → + → Vietnamese → Tiếng Việt (VietTelex)."
echo "If Terminal/Chromium typing stops after this install, the IME menu will show"
echo "a 'permission stuck' status line (Trợ năng/Accessibility; macOS 27: Điều khiển thiết bị và truy cập dữ liệu) with one-click repair."
