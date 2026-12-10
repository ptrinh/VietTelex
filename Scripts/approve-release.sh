#!/bin/sh
# Người bảo trì duyệt một lượt phát hành đang chờ ở environment `release` — thay cho việc mở
# Actions → Review deployments → Approve. Chỉ người bảo trì tự chạy (không để công cụ tự động
# hay trợ lý chạy thay: lần duyệt này là lớp bảo vệ các khoá ký).
#
#   Scripts/approve-release.sh            # lượt đang chờ mới nhất
#   Scripts/approve-release.sh <run-id>
set -eu
REPO=$(gh repo view --json nameWithOwner -q .nameWithOwner)
RUN=${1:-$(gh run list -R "$REPO" --status waiting --limit 1 --json databaseId -q '.[0].databaseId')}
[ -n "$RUN" ] || { echo "không có lượt nào đang chờ duyệt"; exit 0; }
gh run view "$RUN" -R "$REPO" --json workflowName,headSha,displayTitle,event,url \
  -q '"\(.workflowName) — \(.displayTitle)\ncommit \(.headSha[0:8]) (\(.event))\n\(.url)"'
ENVS=$(gh api "repos/$REPO/actions/runs/$RUN/pending_deployments" -q '[.[].environment.id] | join(",")')
[ -n "$ENVS" ] || { echo "lượt $RUN không chờ duyệt"; exit 0; }
gh api -X POST "repos/$REPO/actions/runs/$RUN/pending_deployments" --input - >/dev/null <<JSON
{"environment_ids":[$ENVS],"state":"approved","comment":"approved from terminal"}
JSON
echo "đã duyệt lượt $RUN"
