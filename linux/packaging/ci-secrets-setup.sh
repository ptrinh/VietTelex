#!/bin/sh
# Chạy MỘT lần (và khi đổi khoá): chuẩn bị environment `release` của repo chính cho job `publish`
# trong .github/workflows/linux-release.yml. Không in bí mật nào, không để lại file nào.
#
#   linux/packaging/ci-secrets-setup.sh [--reviewer <github-login>]
#
# 1. Environment `release`: chỉ nhánh main dùng được, phải có người duyệt (mặc định: tài khoản gh
#    đang đăng nhập) trước khi job đọc được secret.
# 2. VIETTELEX_APT_GPG_KEY: khoá bí mật ký kho APT / DNF / pacman, xuất thẳng từ GnuPG của máy này
#    vào `gh secret set` (không qua file).
# 3. VIETTELEX_APT_DEPLOY_KEY: cặp khoá SSH MỚI chỉ ghi được vào repo kho gói; nửa công khai thêm
#    làm deploy key của repo đó (thay khoá cũ cùng tên), nửa bí mật vào secret rồi xoá.
#
# Cần `gh` đã đăng nhập với quyền admin hai repo và khoá ký có trong ~/.gnupg (APT.md).
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
FPR=$(sed -n 's/^APT_KEY_FPR="\(.*\)"/\1/p' "$HERE/../../docs/install.sh")
[ -n "$FPR" ] || { echo "không đọc được APT_KEY_FPR trong docs/install.sh" >&2; exit 1; }
REPO=$(gh repo view --json nameWithOwner -q .nameWithOwner)
APT_REPO="${REPO%%/*}/viettelex-apt"
ENV=release
TITLE="linux-release publish (GitHub Actions)"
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

gpg --batch --list-secret-keys "$FPR" >/dev/null 2>&1 \
  || { echo "khoá ký $FPR không có trong GnuPG của máy này" >&2; exit 1; }

# 1. Environment: người duyệt + chỉ nhánh main.
gh api -X PUT "repos/$REPO/environments/$ENV" --input - >/dev/null <<JSON
{"reviewers":[{"type":"User","id":$RID}],
 "deployment_branch_policy":{"protected_branches":false,"custom_branch_policies":true}}
JSON
gh api "repos/$REPO/environments/$ENV/deployment-branch-policies" -q '.branch_policies[].name' | grep -qx main \
  || gh api -X POST "repos/$REPO/environments/$ENV/deployment-branch-policies" -f name=main -f type=branch >/dev/null
echo "environment $ENV: người duyệt $REVIEWER, chỉ nhánh main"

# 2. Khoá ký kho.
gpg --batch --armor --export-secret-keys "$FPR" | gh secret set VIETTELEX_APT_GPG_KEY --env "$ENV" -R "$REPO" >/dev/null
echo "set VIETTELEX_APT_GPG_KEY"

# 3. Deploy key (ghi) cho repo kho gói.
T=$(mktemp -d "${TMPDIR:-/tmp}/vt-deploy.XXXXXX")
trap 'rm -rf "$T"' EXIT
ssh-keygen -q -t ed25519 -N "" -C "$TITLE" -f "$T/key"
gh api "repos/$APT_REPO/keys" -q ".[] | select(.title == \"$TITLE\") | .id" | while read -r id; do
  gh api -X DELETE "repos/$APT_REPO/keys/$id" >/dev/null
done
gh repo deploy-key add "$T/key.pub" -R "$APT_REPO" --allow-write --title "$TITLE" >/dev/null
gh secret set VIETTELEX_APT_DEPLOY_KEY --env "$ENV" -R "$REPO" < "$T/key" >/dev/null
echo "set VIETTELEX_APT_DEPLOY_KEY (deploy key ghi của $APT_REPO)"

echo "secret trong environment $ENV:"
gh secret list --env "$ENV" -R "$REPO"
