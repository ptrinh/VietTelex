#!/usr/bin/env python3
"""Publish the Android app to Google Play via the Android Publisher API (stdlib + openssl).

  PLAY_SERVICE_ACCOUNT=<path to the service-account JSON key> \
    android/tools/play_publish.py check --package com.viettelex.android
  ... play_publish.py release AAB --package com.viettelex.android \
        --notes-en "..." [--notes-vi "..."] [--track production] [--dry-run]

`release` uploads the bundle, makes it the track's only completed release, validates,
and commits (= sends for review). --dry-run validates and discards the edit instead.
The service account must have release permission on the app in Play Console.

Release notes are capped at 500 characters per language by Play; over that, the commit
fails with a validation error rather than truncating. (Used by
.github/workflows/android-release.yml; the key only ever exists as a 0600 temp file.)
"""
import argparse, base64, json, os, subprocess, sys, tempfile, time, urllib.error, urllib.parse, urllib.request
from pathlib import Path

# Path of the service-account JSON key (a private temporary file).
DEFAULT_SA = Path(os.environ.get("PLAY_SERVICE_ACCOUNT") or "play-service-account.json")
ROOT = "https://androidpublisher.googleapis.com/androidpublisher/v3/applications"
UPLOAD_ROOT = "https://androidpublisher.googleapis.com/upload/androidpublisher/v3/applications"


def b64(b: bytes) -> str:
    return base64.urlsafe_b64encode(b).rstrip(b"=").decode()


def token(sa_path: Path) -> str:
    sa = json.loads(sa_path.read_text())
    now = int(time.time())
    head = b64(json.dumps({"alg": "RS256", "typ": "JWT"}).encode())
    claim = b64(json.dumps({"iss": sa["client_email"], "scope": "https://www.googleapis.com/auth/androidpublisher",
                            "aud": sa["token_uri"], "iat": now, "exp": now + 3600}).encode())
    # openssl signs from a file, so the key lands on disk for an instant. 0600 before
    # anything is written to it, and unlinked even if signing fails.
    with tempfile.NamedTemporaryFile("w", delete=False) as k:
        kp = k.name
        os.chmod(kp, 0o600)
        k.write(sa["private_key"])
    try:
        sig = subprocess.run(["openssl", "dgst", "-sha256", "-sign", kp], input=f"{head}.{claim}".encode(),
                             capture_output=True, check=True).stdout
    finally:
        os.unlink(kp)
    body = urllib.parse.urlencode({"grant_type": "urn:ietf:params:oauth:grant-type:jwt-bearer",
                                   "assertion": f"{head}.{claim}.{b64(sig)}"}).encode()
    return json.load(urllib.request.urlopen(sa["token_uri"], body))["access_token"]


class Play:
    def __init__(self, package: str, sa_path: Path):
        self.api = f"{ROOT}/{package}"
        self.upload = f"{UPLOAD_ROOT}/{package}"
        self.tok = token(sa_path)

    def call(self, method, url, body=None, data=None, ctype=None):
        hdr = {"Authorization": f"Bearer {self.tok}"}
        if body is not None:
            data = json.dumps(body).encode(); ctype = "application/json"
        if ctype: hdr["Content-Type"] = ctype
        req = urllib.request.Request(url, data=data, method=method, headers=hdr)
        try:
            with urllib.request.urlopen(req, timeout=600) as r:
                raw = r.read()
                return json.loads(raw) if raw else {}
        except urllib.error.HTTPError as e:
            sys.exit(f"{method} {url.split('?')[0]} -> {e.code}: {e.read().decode()[:800]}")

    def edit(self):
        return self.call("POST", f"{self.api}/edits", {})["id"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--package", required=True)
    ap.add_argument("--sa", type=Path, default=DEFAULT_SA)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("check")
    r = sub.add_parser("release")
    r.add_argument("aab")
    r.add_argument("--track", default="production")
    r.add_argument("--notes-en", required=True)
    r.add_argument("--notes-vi")
    r.add_argument("--dry-run", action="store_true")
    r.add_argument("--draft", action="store_true",
                   help="create the release as a draft (the only status Play accepts while the app itself is a draft)")
    r.add_argument("--no-review", action="store_true",
                   help="commit without sending for review (Play demands this when the app has changes "
                        "it will only send from the console); then Publishing overview > Send for review")
    a = ap.parse_args()

    p = Play(a.package, a.sa)
    eid = p.edit()
    E = f"{p.api}/edits/{eid}"

    if a.cmd == "check":
        for t in p.call("GET", f"{E}/tracks").get("tracks", []):
            print(t["track"], [(x.get("name"), x.get("status"), x.get("versionCodes"))
                               for x in t.get("releases", [])])
        p.call("DELETE", E)
        print("auth ok, edit discarded")
        return

    for lang, text in (("en-US", a.notes_en), ("vi", a.notes_vi)):
        if text and len(text) > 500:
            sys.exit(f"release note for {lang} is {len(text)} chars; Play caps it at 500")

    data = Path(a.aab).read_bytes()
    print(f"uploading {a.aab} ({len(data)/1e6:.1f} MB)...")
    vc = p.call("POST", f"{p.upload}/edits/{eid}/bundles?uploadType=media",
                data=data, ctype="application/octet-stream")["versionCode"]
    print("versionCode", vc)
    notes = [{"language": "en-US", "text": a.notes_en}]
    if a.notes_vi:
        notes.append({"language": "vi", "text": a.notes_vi})
    p.call("PUT", f"{E}/tracks/{a.track}", {"track": a.track, "releases": [
        {"name": str(vc), "versionCodes": [str(vc)], "status": "draft" if a.draft else "completed", "releaseNotes": notes}]})
    q = "?changesNotSentForReview=true" if a.no_review else ""
    if not q:  # :validate refuses the parameter, and without it says the same as :commit would
        p.call("POST", f"{E}:validate")
        print("validated")
    if a.dry_run:
        p.call("DELETE", E)
        print("dry run: edit discarded")
        return
    p.call("POST", f"{E}:commit{q}")
    print(f"committed edit {eid}: versionCode {vc} on {a.track} "
          + ("(not sent for review: send it from Publishing overview)" if q else "(sent for review)"))


if __name__ == "__main__":
    main()
