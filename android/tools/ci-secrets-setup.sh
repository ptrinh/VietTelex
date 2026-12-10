#!/bin/sh
# Chạy MỘT lần (và khi đổi khoá): nạp secret cho .github/workflows/android-release.yml vào
# environment `release` của repo. Không in bí mật nào, không để lại file nào.
#
#   <công cụ giữ bí mật> … -- android/tools/ci-secrets-setup.sh [--reviewer <github-login>]
#
# Cần trong môi trường của lệnh (không nằm trong file nào của repo):
#   VIETTELEX_STORE_PASSWORD, VIETTELEX_KEY_PASSWORD  mật khẩu keystore / khoá ký
#   PLAY_SERVICE_ACCOUNT                              đường dẫn file JSON khoá service account Play
# và android/keystore.properties (storeFile=…) trỏ tới keystore ký bản phát hành.
#
# Đặt: environment `release` (người duyệt bắt buộc, chỉ nhánh main — giữ nguyên nếu đã có) và
# 4 secret: VIETTELEX_ANDROID_KEYSTORE_B64, VIETTELEX_STORE_PASSWORD, VIETTELEX_KEY_PASSWORD,
# PLAY_SERVICE_ACCOUNT_JSON.
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(gh repo view --json nameWithOwner -q .nameWithOwner)
ENV=release
REVIEWER=""
while [ $# -gt 0 ]; do
  case "$1" in
    --reviewer) REVIEWER=$2; shift ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
  shift
done
[ -n "$REVIEWER" ] || REVIEWER=$(gh api user -q .login)
RID=$(gh api "users/$REVIEWER" -q .id)

: "${VIETTELEX_STORE_PASSWORD:?thiếu VIETTELEX_STORE_PASSWORD}"
: "${VIETTELEX_KEY_PASSWORD:?thiếu VIETTELEX_KEY_PASSWORD}"
: "${PLAY_SERVICE_ACCOUNT:?thiếu PLAY_SERVICE_ACCOUNT (đường dẫn file JSON)}"
[ -r "$PLAY_SERVICE_ACCOUNT" ] || { echo "không đọc được file khoá service account" >&2; exit 1; }
STORE=$(sed -n 's/^storeFile=//p' "$HERE/../keystore.properties")
case "$STORE" in /*) ;; *) STORE="$HERE/../app/$STORE" ;; esac
[ -r "$STORE" ] || { echo "không đọc được keystore (android/keystore.properties: storeFile)" >&2; exit 1; }

# Environment: người duyệt + chỉ nhánh main.
gh api -X PUT "repos/$REPO/environments/$ENV" --input - >/dev/null <<JSON
{"reviewers":[{"type":"User","id":$RID}],
 "deployment_branch_policy":{"protected_branches":false,"custom_branch_policies":true}}
JSON
gh api "repos/$REPO/environments/$ENV/deployment-branch-policies" -q '.branch_policies[].name' | grep -qx main \
  || gh api -X POST "repos/$REPO/environments/$ENV/deployment-branch-policies" -f name=main -f type=branch >/dev/null
echo "environment $ENV: người duyệt $REVIEWER, chỉ nhánh main"

base64 < "$STORE" | tr -d '\n' | gh secret set VIETTELEX_ANDROID_KEYSTORE_B64 --env "$ENV" -R "$REPO" >/dev/null
echo "set VIETTELEX_ANDROID_KEYSTORE_B64"
printf '%s' "$VIETTELEX_STORE_PASSWORD" | gh secret set VIETTELEX_STORE_PASSWORD --env "$ENV" -R "$REPO" >/dev/null
echo "set VIETTELEX_STORE_PASSWORD"
printf '%s' "$VIETTELEX_KEY_PASSWORD" | gh secret set VIETTELEX_KEY_PASSWORD --env "$ENV" -R "$REPO" >/dev/null
echo "set VIETTELEX_KEY_PASSWORD"
gh secret set PLAY_SERVICE_ACCOUNT_JSON --env "$ENV" -R "$REPO" < "$PLAY_SERVICE_ACCOUNT" >/dev/null
echo "set PLAY_SERVICE_ACCOUNT_JSON"

echo "secret trong environment $ENV:"
gh secret list --env "$ENV" -R "$REPO"
