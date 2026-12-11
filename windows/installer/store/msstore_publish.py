#!/usr/bin/env python3
"""Publish an MSI/EXE app update to the Microsoft Store via the Store submission API (stdlib only).

Same idea as play-publish.py, for Partner Center. Docs:
https://learn.microsoft.com/en-us/windows/apps/publish/store-submission-api

  tools/msstore-publish.py check   --product <ProductId>
  tools/msstore-publish.py release --product <ProductId> \
        --pkg X64=https://.../App-1.0.1-x64.msi@dist/App-1.0.1-x64.msi --pkg Arm64=https://.../App-1.0.1-arm64.msi \
        [--whats-new en-us="..." --whats-new vi-vn="..."] \
        [--no-submit]
  tools/msstore-publish.py status  --product <ProductId> --submission <SubmissionId>

Credentials come from the environment, never from a file:
  MSSTORE_TENANT_ID, MSSTORE_CLIENT_ID, MSSTORE_SELLER_ID  (not secret)
  MSSTORE_CLIENT_SECRET                                    (secret: keep it in touchenv)
so a release runs as
  touchenv run --intent "App 1.0.1 to Store" MSSTORE_CLIENT_SECRET -- tools/msstore-publish.py release ...

Prerequisites (the API can't do these): the Entra app is added in Partner Center > User management >
Microsoft Entra applications with the Manager role; the product is reserved and its FIRST submission
(age rating, pricing, markets, listing) was made by hand in Partner Center.

`release` points each architecture's package at its new --pkg URL, keeping every other setting the Store
already has for that architecture (languages, installer parameters…), commits, waits for the draft to be
ready, sets "What's new" for each --whats-new language, then submits (= certification + publishing, which
can take more than a day; check it later with `status`). It refuses if the Store has an architecture no
--pkg replaces (so an Arm64 build is never silently dropped) unless --drop-arch says so. The Store
downloads each installer from its URL, so URLs must be public HTTPS and never change content: a new
version gets new URLs. @FILE makes the script download the URL first and refuse unless it is
byte-identical to the local (signed) file. --no-submit leaves the draft updated but unsubmitted.
"""
import argparse, hashlib, json, os, sys, time, urllib.error, urllib.parse, urllib.request

API = "https://api.store.microsoft.com/submission/v1/product"


def env(name):
    v = os.environ.get(name, "").strip()
    if not v:
        sys.exit(f"missing environment variable {name} (see the header of this script)")
    return v


def token():
    body = urllib.parse.urlencode({
        "grant_type": "client_credentials",
        "client_id": env("MSSTORE_CLIENT_ID"),
        "client_secret": env("MSSTORE_CLIENT_SECRET"),
        "scope": "https://api.store.microsoft.com/.default",
    }).encode()
    url = f"https://login.microsoftonline.com/{env('MSSTORE_TENANT_ID')}/oauth2/v2.0/token"
    try:
        return json.load(urllib.request.urlopen(url, body, timeout=30))["access_token"]
    except urllib.error.HTTPError as e:
        sys.exit(f"token request failed: HTTP {e.code}: {e.read().decode(errors='replace')[:500]}")


class Store:
    def __init__(self, product):
        self.base = f"{API}/{urllib.parse.quote(product)}"
        self.seller = env("MSSTORE_SELLER_ID")
        self.tok, self.tok_at = token(), time.time()

    def call(self, method, path, body=None, ok_errors=()):
        if time.time() - self.tok_at > 45 * 60:  # tokens last ~60 min; submissions can poll longer
            self.tok, self.tok_at = token(), time.time()
        req = urllib.request.Request(self.base + path, method=method,
                                     data=None if body is None else json.dumps(body).encode())
        req.add_header("Authorization", f"Bearer {self.tok}")
        req.add_header("X-Seller-Account-Id", self.seller)
        req.add_header("Content-Type", "application/json")
        for attempt in range(5):
            try:
                with urllib.request.urlopen(req, timeout=60) as r:
                    res = json.load(r)
                break
            except urllib.error.HTTPError as e:
                if e.code == 429 and attempt < 4:
                    time.sleep(int(e.headers.get("Retry-After") or 10))
                    continue
                text = e.read().decode(errors="replace")
                cid = e.headers.get("X-Correlation-ID", "?")
                sys.exit(f"{method} {path}: HTTP {e.code} (correlation {cid}): {text[:1500]}")
        if not res.get("isSuccess", False):
            codes = {(x.get("code") or "").lower() for x in res.get("errors") or []}
            if not (codes & set(ok_errors)):
                sys.exit(f"{method} {path} failed: {json.dumps(res.get('errors'), indent=2)}")
        return res

    def wait_ready(self, timeout=30 * 60):
        t0 = time.time()
        while True:
            res = self.call("GET", "/status", ok_errors=("packageuploaderror",))
            codes = {(x.get("code") or "").lower() for x in res.get("errors") or []}
            if "packageuploaderror" in codes:
                sys.exit(f"package upload error (the Store couldn't fetch/accept the installer): "
                         f"{json.dumps(res.get('errors'), indent=2)}")
            if (res.get("responseData") or {}).get("isReady"):
                return res["responseData"]
            if time.time() - t0 > timeout:
                sys.exit("timed out waiting for the draft to become ready")
            time.sleep(5)


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def check_url(url, local=None):
    if not url.startswith("https://"):
        sys.exit("--url must be https://")
    req = urllib.request.Request(url, headers={"User-Agent": "msstore-publish"})
    h = hashlib.sha256()
    n = 0
    try:
        with urllib.request.urlopen(req, timeout=120) as r:
            if local is None:
                print(f"url reachable: HTTP {r.status}, {r.headers.get('Content-Length', '?')} bytes")
                return
            for chunk in iter(lambda: r.read(1 << 20), b""):
                h.update(chunk)
                n += len(chunk)
    except urllib.error.URLError as e:
        sys.exit(f"can't fetch --url: {e}")
    want = sha256_file(local)
    if h.hexdigest() != want:
        sys.exit(f"--url serves a different file than --file:\n  url  {h.hexdigest()} ({n} bytes)\n  file {want}")
    print(f"url serves exactly --file ({n} bytes, sha256 {want[:16]}…)")


def show(res):
    print(json.dumps(res.get("responseData"), indent=2, ensure_ascii=False))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    c = sub.add_parser("check", help="draft status + current packages")
    c.add_argument("--product", required=True)

    r = sub.add_parser("release", help="point the packages at new installer URLs and submit")
    r.add_argument("--product", required=True)
    r.add_argument("--pkg", action="append", default=[], metavar="ARCH=URL[@FILE]",
                   help="one per architecture, e.g. X64=https://…/App-x64.msi@dist/App-x64.msi "
                        "(@FILE: refuse unless URL serves those exact bytes). Repeat for Arm64 etc.")
    r.add_argument("--url", help="shortcut for a single package: same as --pkg ARCH=URL with --arch")
    r.add_argument("--file", help="with --url: local copy to compare against")
    r.add_argument("--arch", default="X64", help="with --url (default X64)")
    r.add_argument("--drop-arch", action="append", default=[], metavar="ARCH",
                   help="allow removing a Store package of this architecture that no --pkg replaces")
    r.add_argument("--languages", default="en-us",
                   help="installer languages for an architecture the Store doesn't have yet (default en-us)")
    r.add_argument("--installer-params", help="EXE: silent switches, for an architecture the Store doesn't have yet")
    r.add_argument("--generic-doc-url", help="EXE: error-code doc URL, for an architecture the Store doesn't have yet")
    r.add_argument("--whats-new", action="append", default=[], metavar="LANG=TEXT",
                   help="release notes per listing language (max 1500 chars), repeatable: "
                        "--whats-new en-us='…' --whats-new vi-vn='…'")
    r.add_argument("--no-submit", action="store_true", help="update + commit the draft, don't submit")

    s = sub.add_parser("status", help="publishing status of a submission")
    s.add_argument("--product", required=True)
    s.add_argument("--submission", required=True)

    a = ap.parse_args()

    if a.cmd == "check":
        st = Store(a.product)
        print("== draft status"); show(st.call("GET", "/status", ok_errors=("packageuploaderror",)))
        print("== packages"); show(st.call("GET", "/packages"))
        return

    if a.cmd == "status":
        show(Store(a.product).call("GET", f"/submission/{urllib.parse.quote(a.submission)}/status"))
        return

    # ---------------------------------------------------------------- release
    ARCHS = {x.lower(): x for x in ("Neutral", "X86", "X64", "Arm", "Arm64")}

    def norm_arch(x):
        if x.lower() not in ARCHS:
            sys.exit(f"unknown architecture {x!r}; one of {', '.join(ARCHS.values())}")
        return ARCHS[x.lower()]

    specs = list(a.pkg) + ([f"{a.arch}={a.url}" + (f"@{a.file}" if a.file else "")] if a.url else [])
    if not specs:
        sys.exit("nothing to release: pass --pkg ARCH=URL[@FILE] (or --url)")
    wanted = {}  # arch -> (url, file)
    for spec in specs:
        arch, _, rest = spec.partition("=")
        url, _, local = rest.partition("@") if not rest.startswith("@") else ("", "", "")
        if not url:
            sys.exit(f"bad --pkg {spec!r}; expected ARCH=URL[@FILE]")
        arch = norm_arch(arch.strip())
        if arch in wanted:
            sys.exit(f"two packages for {arch}")
        if os.path.splitext(urllib.parse.urlparse(url).path)[1].lower() not in (".msi", ".exe"):
            sys.exit(f"{url}: not an .msi or .exe URL")
        wanted[arch] = (url, local or None)
    drop = {norm_arch(x) for x in a.drop_arch}

    notes = {}
    for spec in a.whats_new:
        lang, sep, text = spec.partition("=")
        if not sep or not lang.strip() or not text.strip():
            sys.exit(f"bad --whats-new {spec[:40]!r}…; expected LANG=TEXT")
        if len(text) > 1500:
            sys.exit(f"--whats-new {lang}: {len(text)} chars; the Store allows 1500")
        notes[lang.strip().lower()] = text

    for arch, (url, local) in wanted.items():
        print(f"[{arch}] ", end="")
        check_url(url, local)

    st = Store(a.product)
    pending = (st.call("GET", "/status", ok_errors=("packageuploaderror",)).get("responseData") or {})
    if pending.get("ongoingSubmissionId"):
        sys.exit(f"a submission is already in progress ({pending['ongoingSubmissionId']}); "
                 f"wait for it or cancel it in Partner Center")

    before = (st.call("GET", "/packages").get("responseData") or {}).get("packages") or []
    by_arch = {}
    for p in before:
        for x in p.get("architectures") or ["?"]:
            by_arch[ARCHS.get(x.lower(), x)] = p
    orphans = set(by_arch) - set(wanted) - drop
    if orphans:
        sys.exit(f"the Store has package(s) for {', '.join(sorted(orphans))} that no --pkg replaces; "
                 f"pass a --pkg for each, or --drop-arch to remove it")

    new = []
    for arch, (url, _) in wanted.items():
        ptype = os.path.splitext(urllib.parse.urlparse(url).path)[1].lstrip(".").lower()
        old = by_arch.get(arch)
        if old:  # keep everything the Store has for this architecture; swap only the URL
            pkg = {k: v for k, v in old.items() if k != "packageId"}
            if pkg.get("packageType") != ptype:
                sys.exit(f"{arch}: the Store package is {pkg.get('packageType')}, the new URL is {ptype}")
            pkg["packageUrl"] = url
        else:
            pkg = {"packageUrl": url, "architectures": [arch], "packageType": ptype,
                   "languages": [x.strip() for x in a.languages.split(",") if x.strip()]}
            if ptype == "msi":
                pkg.update(isSilentInstall=False, installerParameters="/qn")
            else:
                if not (a.installer_params and a.generic_doc_url):
                    sys.exit(f"{arch}: a new EXE package needs --installer-params and --generic-doc-url")
                pkg.update(isSilentInstall=False, installerParameters=a.installer_params,
                           genericDocUrl=a.generic_doc_url)
        new.append(pkg)
        print(f"[{arch}] {(old or {}).get('packageUrl', '(new)')}\n      -> {url}")
    for arch in sorted(drop & set(by_arch)):
        print(f"[{arch}] removed: {by_arch[arch].get('packageUrl')}")

    st.call("PUT", "/packages", {"packages": new})
    print("package set replaced; committing…")
    st.call("POST", "/packages/commit")
    st.wait_ready()
    print("packages committed and ready")

    for lang, text in notes.items():
        st.call("PATCH", "/metadata", {"listings": {"language": lang, "whatsNew": text}})
        print(f"what's new set for {lang}")

    ready = st.wait_ready(timeout=10 * 60)
    if a.no_submit:
        print("--no-submit: draft updated, not submitted. Review it in Partner Center.")
        return
    if ready.get("ongoingSubmissionId"):
        sys.exit(f"a submission appeared meanwhile ({ready['ongoingSubmissionId']}); not submitting")
    res = st.call("POST", "/submit")
    sid = (res.get("responseData") or {}).get("submissionId")
    print(f"submitted: submission {sid}. Certification + publishing can take more than a day.")
    print(f"  tools/msstore-publish.py status --product {a.product} --submission {sid}")


if __name__ == "__main__":
    main()
