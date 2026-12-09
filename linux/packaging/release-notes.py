#!/usr/bin/env python3
"""Ghi chú phát hành Linux lấy từ mục đầu của debian/changelog.

Mục changelog viết tiếng Việt trước, một dòng "* ---", rồi tiếng Anh (xem APT.md).

  release-notes.py --md       ghi chú GitHub Release (Việt, dòng trống, Anh)
  release-notes.py --stable   một dòng tiếng Việt cho stable.json ("notes")
  release-notes.py --version  phiên bản của mục đầu

Dùng trong .github/workflows/linux-release.yml (job publish) — không cần soạn ghi chú hai lần.
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def top_entry(text):
    """(version, [bullet vi], [bullet en]) của mục đầu tiên."""
    lines = text.splitlines()
    m = re.match(r"^viettelex \(([^)]+)\)", lines[0]) if lines else None
    if not m:
        raise ValueError("changelog không bắt đầu bằng 'viettelex (<version>)'")
    bullets, cur = [], None
    for ln in lines[1:]:
        if ln.startswith(" -- "):
            break
        if ln.startswith("  * "):
            cur = [ln[4:].strip()]
            bullets.append(cur)
        elif ln.startswith("    ") and cur is not None:
            cur.append(ln.strip())
    joined = [" ".join(b) for b in bullets]
    if "---" in joined:
        i = joined.index("---")
        vi, en = joined[:i], joined[i + 1:]
    else:
        vi, en = joined, []
    if not vi:
        raise ValueError("mục changelog đầu không có dòng '* …' nào")
    return m.group(1), vi, en


def markdown(vi, en):
    out = ["- " + b for b in vi]
    if en:
        out += [""] + ["- " + b for b in en]
    return "\n".join(out) + "\n"


def stable_line(vi):
    return " ".join(b if b.endswith((".", "!", "?")) else b + "." for b in vi)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--changelog", default=os.path.join(HERE, "debian", "changelog"))
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--md", action="store_true")
    g.add_argument("--stable", action="store_true")
    g.add_argument("--version", action="store_true")
    g.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    with open(a.changelog, encoding="utf-8") as f:
        ver, vi, en = top_entry(f.read())
    sys.stdout.write(ver + "\n" if a.version else markdown(vi, en) if a.md else stable_line(vi) + "\n")
    return 0


def self_test():
    sample = (
        "viettelex (1.2.3) UNRELEASED; urgency=medium\n\n"
        "  * Dòng một dài\n    xuống dòng.\n  * Dòng hai\n  * ---\n"
        "  * Line one\n    wrapped.\n\n"
        " -- A <a@b.invalid>  Wed, 09 Dec 2026 16:00:00 +0700\n\n"
        "viettelex (1.2.2) UNRELEASED; urgency=medium\n\n  * Cũ.\n"
    )
    ver, vi, en = top_entry(sample)
    assert ver == "1.2.3", ver
    assert vi == ["Dòng một dài xuống dòng.", "Dòng hai"], vi
    assert en == ["Line one wrapped."], en
    assert markdown(vi, en) == "- Dòng một dài xuống dòng.\n- Dòng hai\n\n- Line one wrapped.\n"
    assert stable_line(vi) == "Dòng một dài xuống dòng. Dòng hai."
    assert top_entry("viettelex (1.0) x; urgency=low\n\n  * Chỉ Việt.\n\n -- A  d\n")[2] == []
    for bad in ("", "other (1.0) x\n", "viettelex (1.0) x\n\n -- A  d\n"):
        try:
            top_entry(bad)
        except ValueError:
            continue
        raise AssertionError("phải báo lỗi: %r" % bad)
    print("release-notes self-test OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
