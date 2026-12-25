#!/bin/bash
# check-built-app.sh <VietTelex.app> — kiểm một bản Release vừa dựng, trước khi ký.
#
# Chạy tự động ở cuối mỗi lần build Release (postBuildScripts trong project.yml), nên
# cả CI lẫn Scripts/notarize-install.sh đều đi qua. Ba việc, mất chừng một giây:
#
#   1. In kích thước: cả bundle, file thực thi, và __TEXT của từng kiến trúc SAU khi
#      strip (đo trên bản sao — bước Strip của Xcode chạy sau các build phase). Dòng
#      "VIETTELEX-SIZE" trong log CI là mốc để so giữa các bản; kích thước chỉ in, không
#      làm hỏng build.
#   2. Lớp IMK mà Info.plist gọi tên (InputMethodServerControllerClass) còn trong file
#      thực thi. Lớp đó chỉ được tìm theo TÊN lúc chạy, nên một thiết lập linker bỏ mã
#      "không ai gọi" (DEAD_CODE_STRIPPING) mà bỏ nhầm nó thì build vẫn xanh còn bộ gõ
#      không khởi động. Thiếu ⇒ build đỏ.
#   3. Chạy thử file thực thi ở chế độ process con `--add-tones` (thoát ngay ở dòng đầu
#      của main.swift: không IMKServer, không event tap, không đụng quyền Trợ năng) và
#      đòi nó thêm được dấu cho một câu. Bắt được bản dựng không nạp nổi (thiếu ký hiệu,
#      thiếu vnlexicon.bin / vnlm.bin trong bundle). Sai ⇒ build đỏ.
#
# Không thay cho Scripts/verify-launchable.sh (chữ ký / provisioning profile) và lần
# chạy thử thật sau khi ký.
set -euo pipefail

APP="${1:?usage: check-built-app.sh <VietTelex.app>}"
PLIST="$APP/Contents/Info.plist"
EXE_NAME=$(/usr/libexec/PlistBuddy -c "Print :CFBundleExecutable" "$PLIST")
BIN="$APP/Contents/MacOS/$EXE_NAME"
[ -f "$BIN" ] || { echo "error: check-built-app: không thấy file thực thi $BIN" >&2; exit 1; }

# ── 1. Kích thước ────────────────────────────────────────────────────────────────
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
cp "$BIN" "$TMP/stripped"
strip "$TMP/stripped" 2>/dev/null || true
BUNDLE_KB=$(du -sk "$APP" | cut -f1)
RAW=$(stat -f%z "$BIN")
STRIPPED=$(stat -f%z "$TMP/stripped")
echo "VIETTELEX-SIZE bundle_kb=$BUNDLE_KB binary_bytes=$RAW binary_stripped_bytes=$STRIPPED"
for arch in $(lipo -archs "$BIN"); do
    TEXT=$(size -arch "$arch" -m "$TMP/stripped" | awk '/^Segment __TEXT:/ {print $3}')
    LINKEDIT=$(size -arch "$arch" -m "$TMP/stripped" | awk '/^Segment __LINKEDIT:/ {print $3}')
    echo "VIETTELEX-SIZE arch=$arch text_bytes=$TEXT linkedit_bytes=$LINKEDIT"
done

# ── 2. Lớp IMK tìm theo tên ──────────────────────────────────────────────────────
# "VietTelex.TelexInputController" → tên ObjC của lớp Swift: _TtC<len>Module<len>Class.
CLASS=$(/usr/libexec/PlistBuddy -c "Print :InputMethodServerControllerClass" "$PLIST")
MODULE="${CLASS%%.*}"
NAME="${CLASS#*.}"
MANGLED="_TtC${#MODULE}${MODULE}${#NAME}${NAME}"
for arch in $(lipo -archs "$BIN"); do
    # grep -c (đọc hết đầu vào): grep -q thoát sớm làm otool nhận SIGPIPE, pipefail báo lỗi oan.
    FOUND=$(otool -arch "$arch" -ov "$BIN" 2>/dev/null | grep -c "$MANGLED" || true)
    if [ "${FOUND:-0}" -eq 0 ]; then
        echo "error: check-built-app: lớp $CLASS ($MANGLED) không còn trong file thực thi ($arch) — IMK sẽ không tạo được controller" >&2
        exit 1
    fi
done
echo "check-built-app: lớp $CLASS có mặt"

# ── 3. Chạy thử chế độ process con ───────────────────────────────────────────────
# Chỉ kiến trúc của máy đang dựng (lát kia cần Rosetta, không phải máy nào cũng có).
# Khi bật ký mã (build ở máy người bảo trì), Xcode bảo linker KHÔNG ký ad-hoc vì bước
# CodeSign chạy sau các build phase ⇒ lúc này file thực thi chưa có chữ ký, và Apple
# Silicon giết ngay mọi file arm64 chưa ký (thoát 137). Bản 2.0.0 vì thế đỏ ở đúng bước
# này trên máy phát hành (CI dựng không ký nên linker tự ký ad-hoc và qua). Chưa ký thì
# chạy thử trên một bản sao đã ký ad-hoc; bản trong thư mục build không bị đụng tới.
RUN_BIN="$BIN"
if ! codesign -v "$BIN" 2>/dev/null; then
    cp -R "$APP" "$TMP/probe.app"
    codesign --force --sign - "$TMP/probe.app" >/dev/null 2>&1 || true
    RUN_BIN="$TMP/probe.app/Contents/MacOS/$EXE_NAME"
fi
IN="toi di hoc tieng viet"
OUT=$(printf '%s' "$IN" | env -i "$RUN_BIN" --add-tones 2>/dev/null || true)
if [ -z "$OUT" ] || [ "$OUT" = "$IN" ]; then
    echo "error: check-built-app: '$EXE_NAME --add-tones' không thêm được dấu (ra: '${OUT}') — bản dựng không chạy được hoặc thiếu dữ liệu trong bundle" >&2
    exit 1
fi
echo "check-built-app: --add-tones chạy được ($(uname -m))"
