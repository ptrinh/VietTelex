#!/usr/bin/env bash
# Upload a Windows release's MSIs to R2 — viettelex.com/download/windows/<ver>/… is served
# from there by the viettelex-download Worker (see wrangler.jsonc for why).
#   CLOUDFLARE_ACCOUNT_ID=<id> windows/installer/download-worker/upload.sh 1.3.5
# With CLOUDFLARE_R2_TOKEN set (CI) the upload goes through R2's S3 API instead of wrangler.
set -euo pipefail
VERSION="${1:?usage: upload.sh <version>}"
HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$(dirname "$0")/../../../docs/download"
for arch in x64 arm64; do
  f="windows/$VERSION/VietTelex-$VERSION-$arch.msi"
  if [ -n "${CLOUDFLARE_R2_TOKEN:-}" ]; then
    # CI: token chỉ ghi được bucket này — chỉ dùng được qua S3 API của R2 (r2_put.py).
    python3 "$HERE/r2_put.py" viettelex-downloads "$f" "$f" application/x-msi
  else
    npx -y wrangler r2 object put "viettelex-downloads/$f" --file "$f" \
      --content-type application/x-msi --remote
  fi
  # Không dùng stat: `stat -f` trên Linux là "thông tin hệ tệp", in ra rác thay vì lỗi.
  want=$(wc -c < "$f" | tr -d '[:space:]')
  got=$(curl -sSI "https://viettelex.com/download/$f" | tr -d '\r' | awk 'tolower($1)=="content-length:"{print $2}')
  [ "$got" = "$want" ] || { echo "MISMATCH $f: served $got, file $want" >&2; exit 1; }
  echo "ok $f ($got bytes)"
done
