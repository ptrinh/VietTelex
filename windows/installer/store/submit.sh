#!/usr/bin/env bash
# Submit a published VietTelex for Windows release to the Microsoft Store ("MSI or EXE app"):
# points the x64 and arm64 packages at the website mirror of the signed MSIs, sets "What's new"
# (Vietnamese + English) and sends the submission for certification.
#
#   windows/installer/store/submit.sh X.Y.Z --vi "…" --en "…" [--no-submit]
#   windows/installer/store/submit.sh --check
#
# Run it AFTER the mirror is live (docs/download/windows/X.Y.Z/ pushed and
# installer/download-worker/upload.sh X.Y.Z done): the Store downloads the MSIs from
#   https://viettelex.com/download/windows/X.Y.Z/VietTelex-X.Y.Z-<arch>.msi
# and each URL is first compared byte for byte with the signed MSI in windows/dist/release/.
# --no-submit updates the draft in Partner Center and stops (look at it, then submit there or
# re-run without the flag).
#
# The Store API client is the maintainer's stdlib script (MSSTORE_PUBLISH, default
# ~/ClaudeCode/tools/msstore-publish.py). Credentials come from the environment only:
# MSSTORE_TENANT_ID, MSSTORE_CLIENT_ID, MSSTORE_SELLER_ID and the secret MSSTORE_CLIENT_SECRET.
set -euo pipefail

WIN="$(cd "$(dirname "$0")/../.." && pwd)"
TOOL="${MSSTORE_PUBLISH:-$HOME/ClaudeCode/tools/msstore-publish.py}"
PRODUCT="${MSSTORE_PRODUCT:-XP9CBQK2F77356}"
[ -f "$TOOL" ] || { echo "Store API client not found: $TOOL (set MSSTORE_PUBLISH)" >&2; exit 1; }

if [ "${1:-}" = "--check" ]; then exec python3 "$TOOL" check --product "$PRODUCT"; fi

VERSION="${1:-}"; shift || true
[[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "usage: $0 X.Y.Z --vi \"…\" --en \"…\" [--no-submit] | --check" >&2; exit 2; }
VI="" EN="" EXTRA=()
while [ $# -gt 0 ]; do
  case "$1" in
    --vi) VI="$2"; shift 2 ;;
    --en) EN="$2"; shift 2 ;;
    --no-submit) EXTRA+=(--no-submit); shift ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
done
[ -n "$VI" ] && [ -n "$EN" ] || { echo "both --vi and --en notes are required" >&2; exit 2; }

REL="$WIN/dist/release"
BASE="https://viettelex.com/download/windows/$VERSION"
PKGS=()
for arch in x64 arm64; do
  f="$REL/VietTelex-$VERSION-$arch.msi"
  [ -f "$f" ] || { echo "missing signed MSI: $f" >&2; exit 1; }
  # The Store downloads in byte ranges: the mirror must report the real file size.
  size=$(wc -c < "$f" | tr -d ' ')
  total=$(curl -fsS -r 0-0 -D - -o /dev/null "$BASE/$(basename "$f")" | tr -d '\r' \
            | awk -F/ 'tolower($0) ~ /^content-range:/ {print $2}')
  [ "$total" = "$size" ] || { echo "mirror reports $total bytes for $(basename "$f"), file is $size (run download-worker/upload.sh)" >&2; exit 1; }
  [ "$arch" = x64 ] && store_arch=X64 || store_arch=Arm64
  PKGS+=(--pkg "$store_arch=$BASE/$(basename "$f")@$f")
done

exec python3 "$TOOL" release --product "$PRODUCT" "${PKGS[@]}" \
  --whats-new "vi-vn=$VI" --whats-new "en-us=$EN" ${EXTRA[@]+"${EXTRA[@]}"}
