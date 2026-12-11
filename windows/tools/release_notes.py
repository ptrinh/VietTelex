#!/usr/bin/env python3
"""Release notes of a Windows version: windows/release-notes/<version>.md

    ## store-vi     <- Microsoft Store "What's new", Vietnamese (<= 1500 characters); also the
                       one-line note in docs/stable.json (the in-app updater shows it)
    ## store-en     <- Microsoft Store "What's new", English (<= 1500 characters)
    ## github       <- body of the GitHub release (Vietnamese first, then English)

  release_notes.py <version> --store-vi | --store-en | --github | --check
"""
import argparse, re, sys
from pathlib import Path

SECTIONS = ("store-vi", "store-en", "github")
STORE_MAX = 1500


def parse(text):
    out, cur = {}, None
    for line in text.splitlines():
        m = re.fullmatch(r"##\s+(\S+)\s*", line)
        if m and m.group(1) in SECTIONS:
            cur = m.group(1); out[cur] = []
        elif cur:
            out[cur].append(line)
    return {k: "\n".join(v).strip() for k, v in out.items()}


def load(version, root=None):
    p = (root or Path(__file__).resolve().parent.parent / "release-notes") / f"{version}.md"
    if not p.is_file():
        sys.exit(f"missing {p} (write the release notes first)")
    notes = parse(p.read_text(encoding="utf-8"))
    for s in SECTIONS:
        if not notes.get(s):
            sys.exit(f"{p}: section '## {s}' is missing or empty")
    for s in ("store-vi", "store-en"):
        if len(notes[s]) > STORE_MAX:
            sys.exit(f"{p}: '{s}' is {len(notes[s])} characters; the Store caps it at {STORE_MAX}")
    return notes


def self_test():
    n = parse("intro\n## store-vi\nA\nB\n\n## store-en\nC\n## other\nD\n## github\n- x\n")
    assert n == {"store-vi": "A\nB", "store-en": "C\n## other\nD", "github": "- x"}, n
    print("ok")


def main():
    if sys.argv[1:] == ["--self-test"]:
        return self_test()
    ap = argparse.ArgumentParser()
    ap.add_argument("version")
    g = ap.add_mutually_exclusive_group(required=True)
    for s in SECTIONS:
        g.add_argument(f"--{s}", action="store_true")
    g.add_argument("--check", action="store_true")
    a = ap.parse_args()
    notes = load(a.version)
    if a.check:
        print(f"{a.version}: store-vi {len(notes['store-vi'])}, store-en {len(notes['store-en'])} characters")
        return
    for s in SECTIONS:
        if getattr(a, s.replace("-", "_")):
            print(notes[s])


if __name__ == "__main__":
    main()
