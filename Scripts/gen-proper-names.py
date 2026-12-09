#!/usr/bin/env python3
"""Sinh dữ liệu "Gợi ý tên riêng" cho iOS + Android từ MỘT nguồn: Scripts/proper-names.txt.

Văn bản được nhúng NGUYÊN VĂN (iOS: Keyboard/ProperNamesData.swift, Android:
keyboard/.../ProperNamesData.kt) — hai bên parse bằng cùng luật (ProperNames.parse), test hai bên
kiểm tra chuỗi nhúng trùng file nguồn. Sửa tên: sửa file nguồn rồi chạy lại script này.

  python3 Scripts/gen-proper-names.py          # kiểm luật + ghi lại hai file
  python3 Scripts/gen-proper-names.py --check  # chỉ kiểm tra (exit 1 nếu lệch / sai luật)
"""
import os, sys, unicodedata

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "Scripts", "proper-names.txt")
SWIFT = os.path.join(ROOT, "iOS", "Keyboard", "ProperNamesData.swift")
KOTLIN = os.path.join(ROOT, "android", "keyboard", "src", "main", "kotlin", "com", "viettelex", "keyboard",
                      "ProperNamesData.kt")
KOTLIN_CONST_MAX = 60000
HEADER = "Sinh bởi Scripts/gen-proper-names.py từ Scripts/proper-names.txt — KHÔNG sửa tay."


def validate(text):
    seen, errors, counts, cat = set(), [], {}, None
    if unicodedata.normalize("NFC", text) != text:
        errors.append("file phải ở dạng NFC (chữ dựng sẵn)")
    for n, line in enumerate(text.split("\n"), 1):
        if not line or line.startswith("#"):
            continue
        if line.startswith("@"):
            cat = line[1:]
            counts[cat] = 0
            continue
        parts = line.split(" ")
        if cat is None:
            errors.append(f"{n}: tên trước dòng nhóm @…")
        if len(parts) < 2 or any(not p for p in parts):
            errors.append(f"{n}: cần ≥ 2 âm tiết, một dấu cách: {line!r}")
        if any(not p[0].isupper() or not p.isalpha() for p in parts if p):
            errors.append(f"{n}: âm tiết phải viết hoa chữ đầu, chỉ chữ cái: {line!r}")
        if line.lower() in seen:
            errors.append(f"{n}: trùng {line!r}")
        seen.add(line.lower())
        counts[cat] = counts.get(cat, 0) + 1
    return errors, counts


def main():
    text = open(SRC, encoding="utf-8").read()
    errors, counts = validate(text)
    for bad in ('"""', "$", "\\"):
        if bad in text:
            errors.append(f"không được chứa {bad!r} (nhúng chuỗi thô)")
    body = text.rstrip("\n")
    # Kotlin `const val` nằm trong constant pool của class: tối đa 65 535 byte (UTF-8) — vượt thì javac/kotlinc
    # báo lỗi. Gần tới ngưỡng ⇒ tách chuỗi (val ghép lúc chạy) trước khi thêm tên.
    size = len(body.encode("utf-8"))
    if size > KOTLIN_CONST_MAX:
        errors.append(f"dữ liệu {size} byte > {KOTLIN_CONST_MAX} (giới hạn const val Kotlin) — tách TEXT")
    if errors:
        sys.exit("\n".join(errors))
    swift = (f"// {HEADER}\n"
             "// Tên riêng (một dòng một tên, \"@nhóm\", \"#\" chú thích) — chỉ đọc khi bật Gợi ý tên riêng (ProperNames).\n"
             "enum ProperNamesData {\n"
             f'    static let text = ##"""\n{body}\n"""##\n'
             "}\n")
    kotlin = (f"// {HEADER}\n"
              "package com.viettelex.keyboard\n\n"
              "/** Tên riêng (một dòng một tên, \"@nhóm\", \"#\" chú thích) — chỉ đọc khi bật Gợi ý tên riêng ([ProperNames]). */\n"
              "internal object ProperNamesData {\n"
              f'    const val TEXT = """\n{body}\n"""\n'
              "}\n")
    check = "--check" in sys.argv
    stale = []
    for path, content in ((SWIFT, swift), (KOTLIN, kotlin)):
        old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
        if old != content:
            stale.append(path)
            if not check:
                open(path, "w", encoding="utf-8").write(content)
    if check and stale:
        sys.exit("lệch nguồn: " + ", ".join(stale))
    print(", ".join(f"{k}: {v}" for k, v in counts.items()), f"(tổng {sum(counts.values())}, {size} byte)")
    print("ok" if not stale else "đã ghi: " + ", ".join(os.path.relpath(p, ROOT) for p in stale))


if __name__ == "__main__":
    main()
