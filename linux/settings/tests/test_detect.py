import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from viettelex_settings import detect  # noqa: E402

PROFILE = """[Groups/0]
Name=Default
Default Layout=us
DefaultIM=viettelex

[Groups/0/Items/0]
Name=keyboard-us
Layout=

[Groups/0/Items/1]
Name=viettelex
Layout=
"""


def snap(**kw):
    base = {"env": {}, "xinputrc": "", "fcitx5_profile": "", "ibus_preload": "",
            "gnome_sources": "", "other_vn": []}
    base.update(kw)
    return base


class DetectTests(unittest.TestCase):
    def test_fcitx5_ok(self):
        a = detect.assess(snap(env={"GTK_IM_MODULE": "fcitx"}, fcitx5_running=True,
                               fcitx5_addon=True, fcitx5_profile=PROFILE))
        self.assertEqual(a["framework"], "fcitx5")
        self.assertTrue(a["ok"])

    def test_fcitx5_not_enabled(self):
        a = detect.assess(snap(env={"XMODIFIERS": "@im=fcitx"}, fcitx5_running=True,
                               fcitx5_addon=True, fcitx5_profile=PROFILE.replace("Name=viettelex\n", "")))
        self.assertFalse(a["enabled"]["fcitx5"])
        self.assertFalse(a["ok"])

    def test_defaultim_line_is_not_enabled(self):
        # DefaultIM=viettelex không có nghĩa là đã có Items.
        self.assertFalse(detect._fcitx5_enabled("DefaultIM=viettelex\n"))

    def test_ibus_gnome(self):
        a = detect.assess(snap(env={"GTK_IM_MODULE": "ibus"}, ibus_running=True, ibus_component=True,
                               gnome_sources="[('xkb', 'us'), ('ibus', 'viettelex')]"))
        self.assertEqual(a["framework"], "ibus")
        self.assertTrue(a["ok"])

    def test_running_process_beats_gnome_env(self):
        # GNOME đặt XMODIFIERS=@im=ibus cho mọi phiên; Fcitx5 đã thế chỗ ibus-daemon.
        a = detect.assess(snap(env={"XMODIFIERS": "@im=ibus", "QT_IM_MODULE": "ibus"},
                               fcitx5_running=True, fcitx5_addon=True, fcitx5_profile=PROFILE))
        self.assertEqual(a["framework"], "fcitx5")
        self.assertTrue(a["ok"])

    def test_both_running_falls_back_to_env(self):
        a = detect.assess(snap(env={"XMODIFIERS": "@im=ibus"}, fcitx5_running=True, ibus_running=True))
        self.assertEqual(a["framework"], "ibus")
        self.assertIn("both_running", a["warnings"])

    def test_xinputrc_fallback(self):
        a = detect.assess(snap(xinputrc="# im-config\nrun_im fcitx5\n"))
        self.assertEqual(a["framework"], "fcitx5")

    def test_nothing(self):
        a = detect.assess(snap())
        self.assertIsNone(a["framework"])
        self.assertFalse(a["ok"])

    def test_warnings(self):
        a = detect.assess(snap(env={"XDG_SESSION_TYPE": "wayland"}, other_vn=["another-vn-im"]))
        self.assertIn("other_vn", a["warnings"])
        self.assertIn("wayland_chromium", a["warnings"])
        self.assertNotIn("uinput_im", a["warnings"])

    def test_uinput_im_is_another_vietnamese_im(self):
        self.assertIn(detect.UINPUT_IM_ADDON, detect.OTHER_VN_IMS)

    def test_uinput_im_warning(self):
        a = detect.assess(snap(other_vn=[detect.OTHER_VN_IMS[detect.UINPUT_IM_ADDON]], uinput_im=True))
        self.assertIn("other_vn", a["warnings"])
        self.assertIn("uinput_im", a["warnings"])


GNOME_IBUS = dict(env={"GTK_IM_MODULE": "ibus"}, ibus_running=True, ibus_component=True,
                  gnome_sources="[('xkb', 'us'), ('ibus', 'viettelex')]")


class TextToolPathTests(unittest.TestCase):
    """Thiếu viettelex-text-tools ⇒ trang Gợi ý & công cụ hiện cảnh báo + lệnh cài."""

    def test_finds_multiarch_lib64_and_env(self):
        files = {"/usr/lib/x86_64-linux-gnu/viettelex/viettelex-text-tool"}
        glob_ = lambda pat: [f for f in files if __import__("fnmatch").fnmatch(f, pat)]
        exe = lambda p: p in files
        self.assertEqual(detect.text_tool_path({}, glob_, exe),
                         "/usr/lib/x86_64-linux-gnu/viettelex/viettelex-text-tool")
        files = {"/usr/lib64/viettelex/viettelex-text-tool"}
        self.assertEqual(detect.text_tool_path({}, glob_, exe), "/usr/lib64/viettelex/viettelex-text-tool")
        files = {"/opt/x/tool"}
        self.assertEqual(detect.text_tool_path({"VIETTELEX_TEXT_TOOL": "/opt/x/tool"}, glob_, exe),
                         "/opt/x/tool")

    def test_missing(self):
        self.assertIsNone(detect.text_tool_path({}, lambda _p: [], lambda _p: False))
        # file có nhưng không chạy được = chưa cài đúng
        self.assertIsNone(detect.text_tool_path(
            {}, lambda p: ["/usr/lib/viettelex/viettelex-text-tool"] if p.startswith("/usr/lib/v") else [],
            lambda _p: False))


class IBusLoadedTests(unittest.TestCase):
    """Daemon IBus đang chạy đã nạp engine VietTelex chưa (`ibus list-engine --name-only`)."""

    def test_parse_name_only(self):
        self.assertEqual(detect.ibus_engine_names("xkb:us::eng\nviettelex\n\nanthy\n"),
                         {"xkb:us::eng", "viettelex", "anthy"})

    def test_parse_long_form(self):
        out = "language: English\n  xkb:us::eng - English (US)\nlanguage: Vietnamese\n  viettelex - VietTelex\n"
        self.assertEqual(detect.ibus_engine_names(out), {"xkb:us::eng", "viettelex"})

    def test_name_must_match_exactly(self):
        self.assertNotIn("viettelex", detect.ibus_engine_names("viettelex-old\nxviettelex\n"))

    def test_loaded(self):
        a = detect.assess(snap(ibus_engines="xkb:us::eng\nviettelex\n", **GNOME_IBUS))
        self.assertTrue(a["ibus_loaded"])
        self.assertTrue(a["ok"])
        self.assertIsNone(detect.ibus_restart_action(a, False))

    def test_running_but_missing(self):
        # Vừa cài gói: component có, nguồn nhập GNOME có, nhưng daemon chưa biết engine.
        a = detect.assess(snap(ibus_engines="xkb:us::eng\n", **GNOME_IBUS))
        self.assertIs(a["ibus_loaded"], False)
        self.assertFalse(a["ok"])
        self.assertEqual(detect.ibus_restart_action(a, False), "restart")
        self.assertEqual(detect.ibus_restart_action(a, True), "still_missing")  # chỉ một lần

    def test_unknown_when_not_asked(self):
        for kw in ({}, {"ibus_engines": None}):
            a = detect.assess(snap(**dict(GNOME_IBUS, **kw)))
            self.assertIsNone(a["ibus_loaded"])
            self.assertTrue(a["ok"])
            self.assertIsNone(detect.ibus_restart_action(a, False))

    def test_unknown_when_daemon_not_running(self):
        a = detect.assess(snap(env={"GTK_IM_MODULE": "ibus"}, ibus_component=True, ibus_engines=""))
        self.assertIsNone(a["ibus_loaded"])
        self.assertIsNone(detect.ibus_restart_action(a, False))

    def test_no_restart_without_package_or_on_fcitx5(self):
        a = detect.assess(snap(**dict(GNOME_IBUS, ibus_component=False, ibus_engines="xkb:us::eng\n")))
        self.assertIsNone(detect.ibus_restart_action(a, False))
        a = detect.assess(snap(env={"GTK_IM_MODULE": "fcitx"}, fcitx5_running=True, fcitx5_addon=True,
                               fcitx5_profile=PROFILE))
        self.assertIsNone(a["ibus_loaded"])
        self.assertIsNone(detect.ibus_restart_action(a, False))


DEVICES_WITH_UINPUT_IM = """I: Bus=0011 Vendor=0001 Product=0001 Version=ab41
N: Name="AT Translated Set 2 keyboard"
H: Handlers=sysrq kbd event0 leds

I: Bus=0003 Vendor=0000 Product=0000 Version=0000
N: Name="%s"
P: Phys=
H: Handlers=sysrq kbd event7
""" % detect.UINPUT_IM_DEVICE

DEVICES_PLAIN = """I: Bus=0011 Vendor=0001 Product=0001 Version=ab41
N: Name="AT Translated Set 2 keyboard"
H: Handlers=sysrq kbd event0 leds
"""


class UinputImTests(unittest.TestCase):
    """Dò server uinput của một bộ gõ khác trên một cây thư mục giả (addon + /proc)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = self.tmp.name
        self.asked = []

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, path, text=""):
        full = self.root + path
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, "w", encoding="utf-8") as f:
            f.write(text)

    def systemd(self, active):
        def check(unit):
            self.asked.append(unit)
            return active
        return check

    def test_no_addon_reads_nothing(self):
        self.write(detect.INPUT_DEVICES, DEVICES_WITH_UINPUT_IM)
        self.assertFalse(detect.uinput_im_active(self.root, self.systemd(True), "phil"))
        self.assertEqual(self.asked, [])  # rẻ: không có addon thì không hỏi systemd

    def test_uinput_device_present(self):
        self.write(detect.UINPUT_IM_ADDON)
        self.write(detect.INPUT_DEVICES, DEVICES_WITH_UINPUT_IM)
        self.assertTrue(detect.uinput_im_active(self.root, self.systemd(False), "phil"))
        self.assertEqual(self.asked, [])

    def test_server_unit_running(self):
        self.write(detect.UINPUT_IM_ADDON)
        self.write(detect.INPUT_DEVICES, DEVICES_PLAIN)
        self.assertTrue(detect.uinput_im_active(self.root, self.systemd(True), "phil"))
        self.assertEqual(self.asked, [detect.UINPUT_IM_SERVER_UNIT % "phil"])

    def test_uinput_im_in_preedit_mode(self):
        self.write(detect.UINPUT_IM_ADDON)
        self.write(detect.INPUT_DEVICES, DEVICES_PLAIN)
        self.assertFalse(detect.uinput_im_active(self.root, self.systemd(False), "phil"))

    def test_unreadable_proc(self):
        self.write(detect.UINPUT_IM_ADDON)
        self.assertFalse(detect.uinput_im_active(self.root, self.systemd(False), "phil"))

    def test_device_name_must_be_on_a_name_line(self):
        self.assertFalse(detect.uinput_im_device('P: Phys=%s\n' % detect.UINPUT_IM_DEVICE))
        self.assertTrue(detect.uinput_im_device('N: Name="%s"\n' % detect.UINPUT_IM_DEVICE))


if __name__ == "__main__":
    unittest.main()
