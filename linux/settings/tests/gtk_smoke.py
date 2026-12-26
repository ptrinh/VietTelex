#!/usr/bin/python3
"""Dựng cửa sổ Cài đặt THẬT trên bản GTK4 / libadwaita của máy (cần màn hình: xvfb-run).

Unit test của thư mục này không nạp GTK, nên một API chỉ có ở libadwaita mới (EntryRow,
MessageDialog…) dùng nhầm sẽ chỉ vỡ trên máy người dùng Ubuntu 22.04. Script này mở mọi trang,
đổi Telex ↔ VNI, đổi ngôn ngữ, đi hết luồng người dùng mới và hướng dẫn bật bộ gõ; bất kỳ lỗi
Python nào trong callback ⇒ mã thoát 1. CI (linux.yml, job settings-gtk) chạy nó trên Ubuntu
22.04 / 24.04 / 26.04.

    xvfb-run -a python3 tests/gtk_smoke.py [--shots THƯ_MỤC]     # --shots: lưu ảnh PNG từng màn
"""

import os
import sys
import tempfile
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

# Cấu hình riêng cho lần chạy: không đọc, không ghi ~/.config của máy.
ROOT = tempfile.mkdtemp(prefix="vtx-smoke-")
for var, sub in (("XDG_CONFIG_HOME", "config"), ("XDG_STATE_HOME", "state"), ("XDG_DATA_HOME", "data")):
    os.environ[var] = os.path.join(ROOT, sub)
    os.makedirs(os.path.join(ROOT, sub, "viettelex"))
with open(os.path.join(ROOT, "config", "viettelex", "shortcuts.yml"), "w", encoding="utf-8") as f:
    f.write("ko: không\nvn: Việt Nam\ndc: được\n")
with open(os.path.join(ROOT, "state", "viettelex", "app-state"), "w", encoding="utf-8") as f:
    f.write("kitty\ten\nfirefox\tvi\ncode\ten\n")
with open(os.path.join(ROOT, "state", "viettelex", "onboarding"), "w", encoding="utf-8") as f:
    f.write("done=1\ncard=1\n")

import gi  # noqa: E402

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, GLib, Gtk  # noqa: E402

from viettelex_settings import app as A  # noqa: E402
from viettelex_settings import layout  # noqa: E402

SHOTS = sys.argv[sys.argv.index("--shots") + 1] if "--shots" in sys.argv else None
errors = []


def excepthook(kind, value, tb):
    errors.append("".join(traceback.format_exception(kind, value, tb)))


sys.excepthook = excepthook          # PyGObject in lỗi của callback qua đây rồi chạy tiếp


def shot(win, name):
    """Ảnh chỉ là phần phụ: PyGObject của Ubuntu 22.04 không chuyển được GskRenderNode sang
    Python (TypeError) ⇒ bỏ chụp ảnh ở máy đó, phần kiểm tra vẫn chạy đủ."""
    global SHOTS
    if not SHOTS:
        return
    os.makedirs(SHOTS, exist_ok=True)
    w, h = win.get_width(), win.get_height()
    try:
        snapshot = Gtk.Snapshot()
        Gtk.WidgetPaintable.new(win).snapshot(snapshot, w, h)
        node = snapshot.to_node()
        saved = node is not None and win.get_renderer().render_texture(node, None).save_to_png(
            os.path.join(SHOTS, name + ".png"))
    except TypeError as e:
        print("bỏ chụp ảnh trên máy này: %s" % e)
        SHOTS = None
        return
    if not saved:
        print("không lưu được ảnh %s (%dx%d)" % (name, w, h))


def script(app):
    """Từng bước một; mỗi `yield` trả quyền cho vòng lặp GTK để cửa sổ kịp vẽ."""
    win = app.win
    for i, page in enumerate(layout.PAGES):
        app._select_page(i)
        yield
        shot(win, "%d-%s" % (i + 1, page))
    app._select_page(0)
    # Thẻ trạng thái ở nhánh "đang hoạt động" (máy CI không có bộ gõ nào chạy).
    real_assess = A.detect.assess
    A.detect.assess = lambda snap: dict(real_assess(snap), ok=True, framework="fcitx5")
    win.refresh_status()
    yield
    shot(win, "1-typing-ok")
    A.detect.assess = real_assess
    win.refresh_status()
    for method in ("vni", "telex"):
        win.cfg.set("typing", "input_method", method)
        for refresh in win.refreshers:
            refresh()
        win._apply_vni_visibility()
        yield
        if method == "vni":
            shot(win, "1-typing-vni")
    win._pick_profile("mixed")
    win.set_hotkey("Ctrl+Shift+at")
    win.set_addtones_hotkey("Ctrl+Alt+t")
    win.sc_key.set_text("tk")
    win.sc_val.set_text("tài khoản")
    win.add_shortcut()
    win.remove_shortcut("tk")
    win.mode_app.set_text("kitty")
    win.add_app_mode()
    win._refresh_recent_apps()
    win._mode_changed("kitty", "auto", rebuild=True)
    yield
    for lang in ("en", "vi"):
        app.win.cfg.set("general", "ui_language", lang)
        app.win._language_changed()
        yield
        yield
        if lang == "en":
            shot(app.win, "1-typing-en")
    win = app.win
    flow = A.OnboardingWindow(win, flow=True)
    flow.present()
    yield
    shot(flow, "welcome-1")
    flow._to_profile()
    yield
    shot(flow, "welcome-2")
    flow._choose("mixed")
    yield
    shot(flow, "welcome-3")
    flow._done()
    guide = A.OnboardingWindow(win)
    guide.present()
    yield
    shot(guide, "setup-guide")
    guide.close()
    yield


def main():
    app = A.App()
    state = {}

    def tick():
        try:
            next(state["steps"])
            return True
        except StopIteration:
            pass
        except Exception:
            errors.append(traceback.format_exc())
        app.quit()
        return False

    def activated(_app):
        if "steps" not in state:
            state["steps"] = script(app)
            GLib.timeout_add(400, tick)
    app.connect_after("activate", activated)
    app.run(["viettelex-settings", "--no-onboarding"])
    print("GTK %d.%d.%d, libadwaita %d.%d.%d" % (
        Gtk.get_major_version(), Gtk.get_minor_version(), Gtk.get_micro_version(),
        Adw.get_major_version(), Adw.get_minor_version(), Adw.get_micro_version()))
    if "steps" not in state:
        errors.append("cửa sổ không mở được (không có màn hình?)")
    for e in errors:
        print(e, file=sys.stderr)
    print("SETTINGS SMOKE %s" % ("FAIL" if errors else "OK"))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
