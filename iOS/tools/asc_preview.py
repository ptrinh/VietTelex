#!/usr/bin/env python3
"""Đính App Preview (video) vào phiên bản iOS đang mở trên App Store Connect.

  asc_preview.py upload --type IPHONE_67 --poster 00:00:06:15 vi=<file.mp4> en-US=<file.mp4>
  asc_preview.py list
  asc_preview.py remove [--type IPHONE_67]     # gỡ preview khỏi phiên bản đang mở (mọi ngôn ngữ)

Phiên bản đang chờ duyệt sẽ được rút về trước (preview chỉ sửa được khi phiên bản đang mở);
lượt phát hành kế tiếp (asc_release.py submit) đổi tên phiên bản đó và nộp lại. Preview cũ
cùng cỡ ở ngôn ngữ đó bị thay. Dùng cùng biến môi trường với asc_release.py.
"""
import hashlib
import os
import sys
import time
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import asc_release as A  # noqa: E402


def open_version(app, withdraw):
    if A.versions(app, A.PENDING_STATES):
        if not withdraw:
            sys.exit("a version is in the review queue; rerun with upload to withdraw it")
        for state in A.PENDING_STATES:
            d = A.must(*A.call("GET", "/v1/reviewSubmissions?filter[app]=%s&filter[platform]=IOS&filter[state]=%s"
                               % (app, state)), "list submissions")
            for sub in d["data"]:
                s, _ = A.call("PATCH", "/v1/reviewSubmissions/" + sub["id"], {"data": {
                    "type": "reviewSubmissions", "id": sub["id"], "attributes": {"canceled": True}}})
                print("withdraw pending submission:", s)
        for _ in range(40):
            if not A.versions(app, A.PENDING_STATES):
                break
            time.sleep(15)
        else:
            sys.exit("the pending version did not leave the review queue")
    v = A.versions(app, A.OPEN_STATES)
    if not v:
        sys.exit("no open version (create one first)")
    print("open version:", v[0]["attributes"]["versionString"], v[0]["attributes"]["appStoreState"])
    return v[0]["id"]


def localizations(vid):
    d = A.must(*A.call("GET", "/v1/appStoreVersions/%s/appStoreVersionLocalizations" % vid), "localizations")
    return {l["attributes"]["locale"]: l["id"] for l in d["data"]}


def preview_sets(loc_id):
    d = A.must(*A.call("GET", "/v1/appStoreVersionLocalizations/%s/appPreviewSets?include=appPreviews" % loc_id),
               "preview sets")
    names = {i["id"]: i["attributes"] for i in d.get("included", []) if i["type"] == "appPreviews"}
    out = {}
    for s in d["data"]:
        ids = [p["id"] for p in (s["relationships"].get("appPreviews", {}).get("data") or [])]
        out[s["attributes"]["previewType"]] = (s["id"], [(i, names.get(i, {})) for i in ids])
    return out


def upload(loc_id, ptype, path, poster):
    sets = preview_sets(loc_id)
    if ptype in sets:
        sid, old = sets[ptype]
        for pid, _ in old:
            s, _r = A.call("DELETE", "/v1/appPreviews/" + pid)
            print("  removed old preview:", s)
    else:
        sid = A.must(*A.call("POST", "/v1/appPreviewSets", {"data": {
            "type": "appPreviewSets", "attributes": {"previewType": ptype},
            "relationships": {"appStoreVersionLocalization": {
                "data": {"type": "appStoreVersionLocalizations", "id": loc_id}}}}}), "create preview set")["data"]["id"]
    blob = open(path, "rb").read()
    d = A.must(*A.call("POST", "/v1/appPreviews", {"data": {
        "type": "appPreviews",
        "attributes": {"fileName": os.path.basename(path), "fileSize": len(blob), "mimeType": "video/mp4",
                       "previewFrameTimeCode": poster},
        "relationships": {"appPreviewSet": {"data": {"type": "appPreviewSets", "id": sid}}}}}), "reserve preview")
    pid = d["data"]["id"]
    for op in d["data"]["attributes"]["uploadOperations"]:
        part = blob[op["offset"]:op["offset"] + op["length"]]
        req = urllib.request.Request(op["url"], data=part, method=op["method"],
                                     headers={h["name"]: h["value"] for h in op["requestHeaders"]})
        with urllib.request.urlopen(req, timeout=600) as r:
            if r.status >= 300:
                sys.exit("part upload failed: HTTP %s" % r.status)
    A.must(*A.call("PATCH", "/v1/appPreviews/" + pid, {"data": {
        "type": "appPreviews", "id": pid,
        "attributes": {"uploaded": True, "sourceFileChecksum": hashlib.md5(blob).hexdigest()}}}), "commit preview")
    state = "?"
    for _ in range(60):
        a = A.must(*A.call("GET", "/v1/appPreviews/" + pid), "preview state")["data"]["attributes"]
        st = a.get("assetDeliveryState") or {}
        state = st.get("state")
        if state in ("COMPLETE", "FAILED"):
            if state == "FAILED":
                sys.exit("processing failed: %s" % st.get("errors"))
            break
        time.sleep(20)
    print("  %s: %s (%d bytes)" % (os.path.basename(path), state, len(blob)))


def main(a):
    if not a or a[0] not in ("upload", "list", "remove"):
        sys.exit(__doc__)
    app = A.app_id()
    if a[0] == "list":
        v = A.versions(app, A.OPEN_STATES + tuple(A.PENDING_STATES))
        for ver in v:
            print(ver["attributes"]["versionString"], ver["attributes"]["appStoreState"])
            for loc, lid in sorted(localizations(ver["id"]).items()):
                for t, (_sid, ps) in sorted(preview_sets(lid).items()):
                    print("  %s %s: %s" % (loc, t, [(p.get("fileName"), (p.get("assetDeliveryState") or {}).get("state"))
                                                    for _i, p in ps]))
        return
    if a[0] == "remove":
        # App Review từ chối preview (2.3.4): gỡ cả bộ preview, ảnh chụp màn hình giữ nguyên.
        only = a[2] if len(a) == 3 and a[1] == "--type" else None
        if len(a) > 1 and not only:
            sys.exit(__doc__)
        vid = open_version(app, withdraw=False)
        for loc, lid in sorted(localizations(vid).items()):
            for t, (sid, ps) in sorted(preview_sets(lid).items()):
                if only and t != only:
                    continue
                s, _r = A.call("DELETE", "/v1/appPreviewSets/" + sid)
                print("  %s %s: removed %d preview(s): %s" % (loc, t, len(ps), s))
        return
    ptype, poster, files = "IPHONE_67", "00:00:05:00", {}
    it = iter(a[1:])
    for x in it:
        if x == "--type":
            ptype = next(it)
        elif x == "--poster":
            poster = next(it)
        else:
            loc, _, p = x.partition("=")
            if not os.path.isfile(p):
                sys.exit("no such file: " + p)
            files[loc] = p
    if not files:
        sys.exit(__doc__)
    vid = open_version(app, withdraw=True)
    locs = localizations(vid)
    missing = [l for l in files if l not in locs]
    if missing:
        sys.exit("version has no localization %s (has %s)" % (missing, sorted(locs)))
    for loc, p in files.items():
        print(loc, ptype)
        upload(locs[loc], ptype, p, poster)


if __name__ == "__main__":
    main(sys.argv[1:])
