#!/bin/sh
# Chạy MỘT lần (và khi chứng chỉ hết hạn, 1 năm): tạo chứng chỉ "Apple Distribution" RIÊNG cho CI
# cùng hai profile App Store, rồi nạp secret cho .github/workflows/ios-release.yml vào
# environment `release` của repo. Không in bí mật nào; khoá riêng chỉ nằm trong một thư mục
# tạm (0700) và bị xoá khi script thoát. Chứng chỉ trên máy người bảo trì không bị đụng tới.
#
#   <công cụ giữ bí mật> … -- iOS/tools/ci-secrets-setup.sh [--p12 <file.p12>]
#
# Có --p12: dùng chứng chỉ Apple Distribution có sẵn (xuất từ Keychain Access, hỏi mật khẩu
# file) thay vì tạo chứng chỉ mới — cần khi team đã đủ số chứng chỉ phân phối. Mật khẩu file
# đưa qua biến P12_PASSWORD (hỏi bằng `read -s` ở shell trước khi gọi), không thì script tự hỏi.
#
# Cần trong môi trường của lệnh (không nằm trong file nào của repo):
#   ASC_KEY_ID, ASC_ISSUER_ID   id và issuer của khoá App Store Connect API
#   ASC_KEY_PATH                đường dẫn file .p8 của khoá đó
#
# Đặt 7 secret: ASC_KEY_ID, ASC_ISSUER_ID, ASC_API_KEY_P8, IOS_DIST_P12_B64,
# IOS_DIST_P12_PASSWORD, IOS_PROFILE_APP_B64, IOS_PROFILE_KEYBOARD_B64.
# Environment `release` (người duyệt, chỉ nhánh main) phải có sẵn
# (android/tools/ci-secrets-setup.sh tạo).
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(gh repo view --json nameWithOwner -q .nameWithOwner)
ENV=release
P12=""
if [ "${1:-}" = "--p12" ]; then P12=${2:?--p12 cần đường dẫn file}; fi
: "${ASC_KEY_ID:?thiếu ASC_KEY_ID}"
: "${ASC_ISSUER_ID:?thiếu ASC_ISSUER_ID}"
: "${ASC_KEY_PATH:?thiếu ASC_KEY_PATH (đường dẫn file .p8)}"
[ -r "$ASC_KEY_PATH" ] || { echo "không đọc được file khoá App Store Connect" >&2; exit 1; }
gh api "repos/$REPO/environments/$ENV" >/dev/null 2>&1 \
  || { echo "chưa có environment $ENV (chạy android/tools/ci-secrets-setup.sh trước)" >&2; exit 1; }

# LibreSSL của macOS: file .p12 nó tạo ra `security import` đọc được (OpenSSL 3 cần -legacy).
SSL=/usr/bin/openssl
umask 077
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT INT TERM

if [ -n "$P12" ]; then
  # Chứng chỉ có sẵn do người bảo trì xuất từ Keychain Access. Mật khẩu file được hỏi ở đây,
  # không hiện lên màn hình, không nằm trong lịch sử lệnh.
  [ -r "$P12" ] || { echo "không đọc được $P12" >&2; exit 1; }
  # Công cụ giữ bí mật chạy lệnh ở nhóm tiến trình riêng nên script không đọc được bàn phím
  # (bị dừng ở stty/read): mật khẩu đi qua biến P12_PASSWORD, hỏi bằng `read -s` ở shell ngoài.
  if [ -n "${P12_PASSWORD:-}" ]; then
    PASS=$P12_PASSWORD
  else
    printf 'Mật khẩu của file .p12: ' >&2
    stty -echo; IFS= read -r PASS; stty echo; echo >&2
  fi
  cp "$P12" "$TMP/dist.p12"
  "$SSL" pkcs12 -in "$TMP/dist.p12" -passin "pass:$PASS" -clcerts -nokeys -out "$TMP/dist.pem" 2>/dev/null \
    || { echo "không mở được file .p12 (sai mật khẩu?)" >&2; exit 1; }
  [ "$(grep -c 'BEGIN CERTIFICATE' "$TMP/dist.pem")" = 1 ] \
    || { echo "file .p12 phải chứa đúng MỘT chứng chỉ (chỉ chọn Apple Distribution khi xuất)" >&2; exit 1; }
  "$SSL" pkcs12 -in "$TMP/dist.p12" -passin "pass:$PASS" -nocerts -nodes 2>/dev/null | grep -q 'PRIVATE KEY' \
    || { echo "file .p12 không có khoá riêng (xuất từ mục My Certificates)" >&2; exit 1; }
  python3 "$HERE/asc_release.py" ci-signing "$TMP/dist.pem" "$TMP"
else
  "$SSL" genrsa -out "$TMP/dist.key" 2048 2>/dev/null
  "$SSL" req -new -key "$TMP/dist.key" -subj "/CN=VietTelex CI/C=US" -out "$TMP/dist.csr" 2>/dev/null
  python3 "$HERE/asc_release.py" ci-signing "$TMP/dist.csr" "$TMP"
  "$SSL" x509 -inform DER -in "$TMP/dist.cer" -out "$TMP/dist.pem"
  PASS=$("$SSL" rand -hex 24)
  "$SSL" pkcs12 -export -inkey "$TMP/dist.key" -in "$TMP/dist.pem" -name "VietTelex CI" \
    -passout "pass:$PASS" -out "$TMP/dist.p12"
fi

put() { gh secret set "$1" --env "$ENV" -R "$REPO" >/dev/null; echo "set $1"; }
printf '%s' "$ASC_KEY_ID"    | put ASC_KEY_ID
printf '%s' "$ASC_ISSUER_ID" | put ASC_ISSUER_ID
put ASC_API_KEY_P8 < "$ASC_KEY_PATH"
base64 < "$TMP/dist.p12" | tr -d '\n' | put IOS_DIST_P12_B64
printf '%s' "$PASS" | put IOS_DIST_P12_PASSWORD
base64 < "$TMP/com.viettelex.ios.mobileprovision" | tr -d '\n' | put IOS_PROFILE_APP_B64
base64 < "$TMP/com.viettelex.ios.keyboard.mobileprovision" | tr -d '\n' | put IOS_PROFILE_KEYBOARD_B64

echo "secret trong environment $ENV:"
gh secret list --env "$ENV" -R "$REPO"
