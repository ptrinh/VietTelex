#!/usr/bin/env python3
"""App Store Connect steps of the iOS release (.github/workflows/ios-release.yml).

Standard library + the `openssl` command only. Credentials come from the environment and
are never printed or written anywhere:
  ASC_KEY_ID, ASC_ISSUER_ID   the API key's id and issuer
  ASC_KEY_PATH                path of the .p8 private key

  asc_release.py notes X.Y.Z --check          validate iOS/release-notes/X.Y.Z.json
  asc_release.py submit X.Y.Z BUILD           wait for the uploaded build, attach, send for review
  asc_release.py withdraw-rejected            cancel a submission App Review sent back (submit does it too)
  asc_release.py ci-signing FILE OUTDIR       (one-off, ci-secrets-setup.sh) FILE.csr: create a
                                              CI distribution certificate; FILE.pem: use that
                                              existing one. Creates the App Store profiles.
  asc_release.py --self-test

`submit`: when the previous version is still open (waiting for review, rejected, or withdrawn), it is
withdrawn and RENAMED to the new version, and the new notes are put in front of the notes it
already carries — users who never got that version still read what it changed.
"""
import base64, datetime, json, os, re, subprocess, sys, time, urllib.error, urllib.request

APP_BUNDLE = "com.viettelex.ios"
BUNDLES = [APP_BUNDLE, "com.viettelex.ios.keyboard"]
LOCALES = ["vi", "en-US"]          # Vietnamese first; both are required
NOTES_MAX = 4000                   # App Store "What's New" limit per locale
OPEN_STATES = ("DEVELOPER_REJECTED", "REJECTED", "PREPARE_FOR_SUBMISSION", "METADATA_REJECTED")
PENDING_STATES = ("WAITING_FOR_REVIEW", "IN_REVIEW")
HERE = os.path.dirname(os.path.abspath(__file__))


def b64u(b):
    return base64.urlsafe_b64encode(b).rstrip(b"=").decode()


def der_to_raw(der):
    """ECDSA signature: ASN.1 DER SEQUENCE(INTEGER r, INTEGER s) -> 64 bytes r||s (JWS ES256)."""
    assert der[0] == 0x30
    i = 2 + (der[1] & 0x7F if der[1] & 0x80 else 0)
    out = b""
    for _ in range(2):
        assert der[i] == 0x02
        n = der[i + 1]
        v = der[i + 2:i + 2 + n].lstrip(b"\x00")
        assert len(v) <= 32
        out += v.rjust(32, b"\x00")
        i += 2 + n
    return out


def token():
    now = int(time.time())
    head = b64u(json.dumps({"alg": "ES256", "kid": os.environ["ASC_KEY_ID"], "typ": "JWT"}).encode())
    body = b64u(json.dumps({"iss": os.environ["ASC_ISSUER_ID"], "iat": now, "exp": now + 900,
                            "aud": "appstoreconnect-v1"}).encode())
    msg = (head + "." + body).encode()
    der = subprocess.run(["openssl", "dgst", "-sha256", "-sign", os.environ["ASC_KEY_PATH"]],
                         input=msg, capture_output=True, check=True).stdout
    return head + "." + body + "." + b64u(der_to_raw(der))


def call(method, path, body=None):
    req = urllib.request.Request("https://api.appstoreconnect.apple.com" + path, method=method,
                                 data=json.dumps(body).encode() if body else None,
                                 headers={"Authorization": "Bearer " + token(),
                                          "Content-Type": "application/json"})
    for attempt in range(4):
        try:
            with urllib.request.urlopen(req, timeout=60) as r:
                return r.status, json.loads(r.read() or b"{}")
        except urllib.error.HTTPError as e:
            data = e.read()
            if e.code >= 500 and attempt < 3:
                time.sleep(20)
                continue
            try:
                return e.code, json.loads(data or b"{}")
            except ValueError:
                return e.code, {"errors": [{"detail": data[:200].decode("utf-8", "replace")}]}
        except urllib.error.URLError:
            if attempt == 3:
                raise
            time.sleep(20)


def must(status, data, what):
    if status >= 300:
        details = "; ".join(str(e.get("detail") or e.get("title")) for e in data.get("errors", []))
        sys.exit("%s failed: HTTP %s %s" % (what, status, details))
    return data


# ---------------------------------------------------------------- notes
def notes_path(version):
    return os.path.join(HERE, "..", "release-notes", version + ".json")


def check_notes(notes):
    """-> list of problems (empty = fine)."""
    bad = []
    for loc in LOCALES:
        t = notes.get(loc)
        if not isinstance(t, str) or not t.strip():
            bad.append("missing %s" % loc)
        elif len(t) > NOTES_MAX:
            bad.append("%s is %d characters (max %d)" % (loc, len(t), NOTES_MAX))
    return bad


def merge_notes(new, old):
    """New notes in front of the notes of a version that never shipped; no duplicate lines."""
    if not old or not old.strip():
        return new
    seen = set(l.strip() for l in new.splitlines())
    rest = [l for l in old.splitlines() if l.strip() and l.strip() not in seen]
    merged = "\n".join([new.rstrip()] + rest)
    return merged if len(merged) <= NOTES_MAX else new


def load_notes(version):
    p = notes_path(version)
    if not os.path.exists(p):
        sys.exit("no notes: iOS/release-notes/%s.json ({\"vi\": …, \"en-US\": …})" % version)
    notes = json.load(open(p, encoding="utf-8"))
    bad = check_notes(notes)
    if bad:
        sys.exit("iOS/release-notes/%s.json: %s" % (version, "; ".join(bad)))
    return notes


# ---------------------------------------------------------------- submit
def withdraw_rejected(app):
    """A submission App Review sent back (UNRESOLVED_ISSUES) still counts as in progress: no
    new one can be opened next to it. Cancel it; its version stays open for the next submit."""
    d = must(*call("GET", "/v1/reviewSubmissions?filter[app]=%s&filter[platform]=IOS&filter[state]=UNRESOLVED_ISSUES"
                   % app), "list rejected submissions")
    for sub in d["data"]:
        s, r = call("PATCH", "/v1/reviewSubmissions/" + sub["id"],
                    {"data": {"type": "reviewSubmissions", "id": sub["id"], "attributes": {"canceled": True}}})
        print("withdraw rejected submission:", s, [e.get("detail") for e in r.get("errors", [])])
        if s >= 300:
            sys.exit("the rejected submission could not be withdrawn")
        for _ in range(40):
            g = must(*call("GET", "/v1/reviewSubmissions/" + sub["id"]), "submission state")
            state = g["data"]["attributes"]["state"]
            if state == "COMPLETE":
                break
            time.sleep(15)
        else:
            sys.exit("the rejected submission is still %s" % state)


def app_id():
    d = must(*call("GET", "/v1/apps?filter[bundleId]=%s&fields[apps]=bundleId" % APP_BUNDLE), "find app")
    for a in d["data"]:
        if a["attributes"]["bundleId"] == APP_BUNDLE:
            return a["id"]
    sys.exit("app %s not found" % APP_BUNDLE)


def versions(app, states=None, version=None):
    q = "/v1/apps/%s/appStoreVersions?filter[platform]=IOS&fields[appStoreVersions]=versionString,appStoreState" % app
    if states:
        q += "&filter[appStoreState]=" + ",".join(states)
    if version:
        q += "&filter[versionString]=" + version
    return must(*call("GET", q), "list versions")["data"]


def submit(version, build):
    notes = load_notes(version)
    app = app_id()

    # A version still in the review queue: withdraw it, it becomes an open version below.
    if versions(app, PENDING_STATES):
        for state in PENDING_STATES:
            d = must(*call("GET", "/v1/reviewSubmissions?filter[app]=%s&filter[platform]=IOS&filter[state]=%s"
                           % (app, state)), "list submissions")
            for sub in d["data"]:
                s, r = call("PATCH", "/v1/reviewSubmissions/" + sub["id"],
                            {"data": {"type": "reviewSubmissions", "id": sub["id"], "attributes": {"canceled": True}}})
                print("withdraw pending submission:", s)
        for _ in range(40):
            if not versions(app, PENDING_STATES):
                break
            time.sleep(15)
        else:
            sys.exit("the pending version did not leave the review queue")

    withdraw_rejected(app)
    mine = versions(app, version=version)
    merged = False
    if mine:
        vid = mine[0]["id"]
        print("version exists:", mine[0]["attributes"]["appStoreState"])
    else:
        still_open = versions(app, OPEN_STATES)
        if still_open:
            # Apple allows one open version: rename it instead of creating a second one.
            vid = still_open[0]["id"]
            print("rename", still_open[0]["attributes"]["versionString"], "->", version)
            must(*call("PATCH", "/v1/appStoreVersions/" + vid,
                       {"data": {"type": "appStoreVersions", "id": vid, "attributes": {"versionString": version}}}),
                 "rename version")
            merged = True
        else:
            d = must(*call("POST", "/v1/appStoreVersions", {"data": {
                "type": "appStoreVersions",
                "attributes": {"platform": "IOS", "versionString": version, "releaseType": "AFTER_APPROVAL"},
                "relationships": {"app": {"data": {"type": "apps", "id": app}}}}}), "create version")
            vid = d["data"]["id"]

    d = must(*call("GET", "/v1/appStoreVersions/%s/appStoreVersionLocalizations" % vid), "localizations")
    have = {l["attributes"]["locale"]: l for l in d["data"]}
    for loc in LOCALES:
        if loc not in have:
            sys.exit("the store listing has no %s localization" % loc)
        text = notes[loc]
        if merged:
            text = merge_notes(text, have[loc]["attributes"].get("whatsNew") or "")
        must(*call("PATCH", "/v1/appStoreVersionLocalizations/" + have[loc]["id"], {"data": {
            "type": "appStoreVersionLocalizations", "id": have[loc]["id"], "attributes": {"whatsNew": text}}}),
             "notes " + loc)
        print("notes", loc, len(text), "characters")

    builds = []
    for i in range(80):
        d = must(*call("GET", "/v1/builds?filter[app]=%s&filter[version]=%s&filter[preReleaseVersion.version]=%s"
                       "&fields[builds]=version,processingState" % (app, build, version)), "find build")
        builds = d["data"]
        state = builds[0]["attributes"]["processingState"] if builds else "NOT_FOUND"
        print("build", build, state, flush=True)
        if state == "VALID":
            break
        if state in ("FAILED", "INVALID"):
            sys.exit("the build was rejected by App Store Connect")
        time.sleep(30)
    else:
        sys.exit("the build did not finish processing in time")
    bid = builds[0]["id"]
    call("PATCH", "/v1/builds/" + bid, {"data": {"type": "builds", "id": bid,
                                                  "attributes": {"usesNonExemptEncryption": False}}})
    must(*call("PATCH", "/v1/appStoreVersions/%s/relationships/build" % vid,
               {"data": {"type": "builds", "id": bid}}), "attach build")

    # Reuse an empty submission that is still open (Apple caps concurrent ones and will not
    # let an empty one be cancelled).
    d = must(*call("GET", "/v1/reviewSubmissions?filter[app]=%s&filter[platform]=IOS&filter[state]=READY_FOR_REVIEW"
                   % app), "list submissions")
    if d["data"]:
        sid = d["data"][0]["id"]
    else:
        sid = must(*call("POST", "/v1/reviewSubmissions", {"data": {
            "type": "reviewSubmissions", "attributes": {"platform": "IOS"},
            "relationships": {"app": {"data": {"type": "apps", "id": app}}}}}), "create submission")["data"]["id"]
    s, r = call("POST", "/v1/reviewSubmissionItems", {"data": {"type": "reviewSubmissionItems", "relationships": {
        "reviewSubmission": {"data": {"type": "reviewSubmissions", "id": sid}},
        "appStoreVersion": {"data": {"type": "appStoreVersions", "id": vid}}}}})
    print("submission item:", s, [e.get("detail") for e in r.get("errors", [])])
    must(*call("PATCH", "/v1/reviewSubmissions/" + sid, {"data": {
        "type": "reviewSubmissions", "id": sid, "attributes": {"submitted": True}}}), "submit for review")
    d = must(*call("GET", "/v1/appStoreVersions/%s?fields[appStoreVersions]=appStoreState" % vid), "state")
    state = d["data"]["attributes"]["appStoreState"]
    print("state:", state)
    if state not in PENDING_STATES:
        sys.exit("version %s is %s, expected it to be waiting for review" % (version, state))


# ---------------------------------------------------------------- one-off CI signing
def ci_signing(source, outdir):
    """source = a CSR (.csr): create a new distribution certificate for it;
    source = a certificate (.pem): use that existing certificate, found by serial number.
    Either way two fresh App Store profiles are created for it."""
    if source.endswith(".csr"):
        d = must(*call("POST", "/v1/certificates", {"data": {"type": "certificates", "attributes": {
            "certificateType": "DISTRIBUTION", "csrContent": open(source).read()}}}), "create certificate")
        cert_id = d["data"]["id"]
        open(os.path.join(outdir, "dist.cer"), "wb").write(
            base64.b64decode(d["data"]["attributes"]["certificateContent"]))
        print("certificate created, expires", d["data"]["attributes"].get("expirationDate", "?")[:10])
    else:
        out = subprocess.run(["openssl", "x509", "-in", source, "-noout", "-serial"],
                             capture_output=True, text=True, check=True).stdout
        serial = out.strip().split("=")[-1].upper().lstrip("0")
        d = must(*call("GET", "/v1/certificates?limit=200&filter[certificateType]=DISTRIBUTION"
                              "&fields[certificates]=serialNumber,expirationDate"), "list certificates")
        hit = [c for c in d["data"] if c["attributes"]["serialNumber"].upper().lstrip("0") == serial]
        if not hit:
            sys.exit("that certificate is not an Apple Distribution certificate of this team")
        cert_id = hit[0]["id"]
        print("certificate found, expires", hit[0]["attributes"]["expirationDate"][:10])
    stamp = datetime.datetime.now().strftime("%Y-%m-%d %H%M")
    for bundle in BUNDLES:
        b = must(*call("GET", "/v1/bundleIds?filter[identifier]=%s&fields[bundleIds]=identifier" % bundle), "bundle id")
        bid = [x["id"] for x in b["data"] if x["attributes"]["identifier"] == bundle][0]
        p = must(*call("POST", "/v1/profiles", {"data": {"type": "profiles", "attributes": {
            "name": "VietTelex %s AppStore CI %s" % (bundle, stamp), "profileType": "IOS_APP_STORE"},
            "relationships": {"bundleId": {"data": {"type": "bundleIds", "id": bid}},
                              "certificates": {"data": [{"type": "certificates", "id": cert_id}]}}}}),
                 "create profile " + bundle)
        open(os.path.join(outdir, bundle + ".mobileprovision"), "wb").write(
            base64.b64decode(p["data"]["attributes"]["profileContent"]))
        print("profile created:", p["data"]["attributes"]["name"])


# ---------------------------------------------------------------- self-test
def self_test():
    # DER -> raw: short r (leading zero stripped / padded) and high-bit s (leading 00 in DER).
    r = bytes([1] * 31)
    s = bytes([0x80] + [2] * 31)
    der = bytes([0x30, 2 + 31 + 2 + 33, 0x02, 31]) + r + bytes([0x02, 33, 0x00]) + s
    assert der_to_raw(der) == b"\x00" + r + s
    assert check_notes({"vi": "a", "en-US": "b"}) == []
    assert check_notes({"vi": "a"}) == ["missing en-US"]
    assert check_notes({"vi": " ", "en-US": "x" * (NOTES_MAX + 1)}) == [
        "missing vi", "en-US is %d characters (max %d)" % (NOTES_MAX + 1, NOTES_MAX)]
    assert merge_notes("- a", "") == "- a"
    assert merge_notes("- a\n- b", "- b\n- c\n") == "- a\n- b\n- c"
    assert merge_notes("- a", "x" * NOTES_MAX) == "- a"          # too long: new notes only
    assert b64u(b"\xfb\xff") == "-_8"
    print("asc_release self-test ok")


def main(a):
    if a == ["--self-test"]:
        return self_test()
    if len(a) == 3 and a[0] == "notes" and a[2] == "--check" and re.fullmatch(r"\d+\.\d+\.\d+", a[1]):
        n = load_notes(a[1])
        return print("%s: %s" % (a[1], ", ".join("%s %d" % (l, len(n[l])) for l in LOCALES)))
    if a == ["withdraw-rejected"]:
        return withdraw_rejected(app_id())
    if len(a) == 3 and a[0] == "submit":
        return submit(a[1], a[2])
    if len(a) == 3 and a[0] == "ci-signing":
        return ci_signing(a[1], a[2])
    sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
