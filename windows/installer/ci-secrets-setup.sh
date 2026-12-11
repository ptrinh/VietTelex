#!/bin/sh
# Chạy MỘT lần (và khi đổi khoá): nạp secret cho .github/workflows/windows-release.yml vào
# environment `release` của repo. Không in giá trị nào, không để lại file nào.
#
#   <công cụ giữ bí mật> … -- windows/installer/ci-secrets-setup.sh
#
# Đọc từ môi trường của lệnh (không nằm trong file nào của repo); cái nào thiếu thì bỏ qua và
# báo tên, chạy lại sau để bổ sung:
#   VTX_SIGN_ENDPOINT, VTX_SIGN_ACCOUNT, VTX_SIGN_PROFILE, VTX_EXPECTED_PUBLISHER
#                           đích ký (mặc định đọc windows/installer/signing.local.env)
#   AZURE_CLIENT_ID, AZURE_TENANT_ID
#                           app Entra có liên kết OIDC với repo này (windows/RELEASING.md) và
#                           quyền ký trên certificate profile — không có mật khẩu nào
#   CLOUDFLARE_ACCOUNT_ID, CLOUDFLARE_R2_TOKEN
#                           API token chỉ ghi được bucket R2 của bản Store mirror (quyền
#                           "Workers R2 Storage Bucket Item Write" trên đúng bucket đó)
#   CHOCO_API_KEY           khoá đẩy gói Chocolatey
#   MSSTORE_TENANT_ID, MSSTORE_CLIENT_ID, MSSTORE_SELLER_ID, MSSTORE_CLIENT_SECRET
#                           app Entra của Store submission API
#   WINGET_TOKEN            token GitHub đẩy được lên fork winget-pkgs và mở PR
# Environment `release` (người duyệt, chỉ nhánh main) phải có sẵn
# (android/tools/ci-secrets-setup.sh tạo).
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(gh repo view --json nameWithOwner -q .nameWithOwner)
ENV=release
gh api "repos/$REPO/environments/$ENV" >/dev/null 2>&1 \
  || { echo "chưa có environment $ENV (chạy android/tools/ci-secrets-setup.sh trước)" >&2; exit 1; }

if [ -f "$HERE/signing.local.env" ]; then
  # Chỉ lấy biến chưa có trong môi trường.
  while IFS='=' read -r k v; do
    case "$k" in VTX_SIGN_ENDPOINT|VTX_SIGN_ACCOUNT|VTX_SIGN_PROFILE|VTX_EXPECTED_PUBLISHER)
      v=${v#\"}; v=${v%\"}; v=${v#\'}; v=${v%\'}      # giá trị có thể nằm trong dấu nháy
      eval "cur=\${$k:-}"; [ -n "$cur" ] || export "$k=$v" ;;
    esac
  done < "$HERE/signing.local.env"
fi

missing=""
for name in VTX_SIGN_ENDPOINT VTX_SIGN_ACCOUNT VTX_SIGN_PROFILE VTX_EXPECTED_PUBLISHER \
            AZURE_CLIENT_ID AZURE_TENANT_ID CLOUDFLARE_ACCOUNT_ID CLOUDFLARE_R2_TOKEN CHOCO_API_KEY \
            MSSTORE_TENANT_ID MSSTORE_CLIENT_ID MSSTORE_SELLER_ID MSSTORE_CLIENT_SECRET WINGET_TOKEN; do
  eval "val=\${$name:-}"
  if [ -z "$val" ]; then missing="$missing $name"; continue; fi
  printf '%s' "$val" | gh secret set "$name" --env "$ENV" -R "$REPO" >/dev/null
  echo "set $name"
done
[ -z "$missing" ] || echo "chưa có trong môi trường, bỏ qua:$missing"

echo "secret trong environment $ENV:"
gh secret list --env "$ENV" -R "$REPO"
