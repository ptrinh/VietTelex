#!/bin/sh
# Chạy MỘT lần (và khi chứng chỉ hết hạn, 1 năm): tạo chứng chỉ "Apple Distribution" RIÊNG cho CI
# cùng hai profile App Store, rồi nạp secret cho .github/workflows/ios-release.yml vào
# environment `release` của repo. Không in bí mật nào; khoá riêng chỉ nằm trong một thư mục
# tạm (0700) và bị xoá khi script thoát. Chứng chỉ trên máy người bảo trì không bị đụng tới.
#
#   <công cụ giữ bí mật> … -- iOS/tools/ci-secrets-setup.sh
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

"$SSL" genrsa -out "$TMP/dist.key" 2048 2>/dev/null
"$SSL" req -new -key "$TMP/dist.key" -subj "/CN=VietTelex CI/C=US" -out "$TMP/dist.csr" 2>/dev/null
python3 "$HERE/asc_release.py" ci-signing "$TMP/dist.csr" "$TMP"
"$SSL" x509 -inform DER -in "$TMP/dist.cer" -out "$TMP/dist.pem"
PASS=$("$SSL" rand -hex 24)
"$SSL" pkcs12 -export -inkey "$TMP/dist.key" -in "$TMP/dist.pem" -name "VietTelex CI" \
  -passout "pass:$PASS" -out "$TMP/dist.p12"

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
