"""Dò bộ khung gõ (Fcitx5 / IBus) và trạng thái VietTelex — phục vụ màn hình "Bắt đầu".

Tách phần thu thập (collect: đọc /proc, file, gsettings) khỏi phần kết luận
(assess: hàm thuần trên dict) để test được không cần máy có Fcitx5/IBus.
"""

import glob
import os
import shutil
import subprocess

from . import gnome_fcitx5

FCITX5_ADDON = "viettelex"          # /usr/share/fcitx5/addon/viettelex.conf
IBUS_ENGINE = "viettelex"           # engine name trong /usr/share/ibus/component/viettelex.xml

FCITX5_ADDON_FILES = ("/usr/share/fcitx5/addon/viettelex.conf",)
IBUS_COMPONENT_FILES = ("/usr/share/ibus/component/viettelex.xml",)

# Bộ gõ Việt khác — bật cùng lúc dễ gõ đúp (spec §6: không can thiệp, chỉ báo). Đường dẫn
# addon/component và tên gói phải là chuỗi thật để dò được trên máy (danh sách tên hiển thị
# lấy từ đây).
OTHER_VN_IMS = {
    "/usr/share/ibus/component/unikey.xml": "ibus-unikey",
    "/usr/share/ibus/component/bamboo.xml": "ibus-bamboo",
    "/usr/share/fcitx5/addon/unikey.conf": "fcitx5-unikey",
    "/usr/share/fcitx5/addon/bamboo.conf": "fcitx5-bamboo",
    "/usr/share/fcitx5/addon/lotus.conf": "fcitx5-lotus",
}

# Một bộ gõ Việt khác có chế độ uinput: một server (unit systemd theo user) tạo thiết bị ảo
# và gửi phím BackSpace THẬT để sửa chữ — đổi bộ gõ / cửa sổ giữa chừng thì BackSpace của nó
# rơi vào chữ VietTelex vừa gõ. Chỉ dò khi addon của bộ gõ đó có mặt, và chỉ trong app cài
# đặt (không bao giờ trong đường phím). Ba chuỗi dưới là định danh thật của nó, cần để dò.
UINPUT_IM_ADDON = "/usr/share/fcitx5/addon/lotus.conf"
UINPUT_IM_DEVICE = "Lotus-Uinput-Server"
UINPUT_IM_SERVER_UNIT = "fcitx5-lotus-server@%s.service"
INPUT_DEVICES = "/proc/bus/input/devices"


def _running(names):
    found = set()
    try:
        pids = [p for p in os.listdir("/proc") if p.isdigit()]
    except OSError:
        return found
    for pid in pids:
        try:
            with open("/proc/%s/comm" % pid) as f:
                comm = f.read().strip()
        except OSError:
            continue
        if comm in names:
            found.add(comm)
    return found


def _read(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _gsettings(schema, key):
    if not shutil.which("gsettings"):
        return ""
    try:
        r = subprocess.run(["gsettings", "get", schema, key], capture_output=True,
                           text=True, timeout=2)
        return r.stdout.strip() if r.returncode == 0 else ""
    except (OSError, subprocess.SubprocessError):
        return ""


def _systemd_active(unit):
    if not shutil.which("systemctl"):
        return False
    try:
        r = subprocess.run(["systemctl", "is-active", "--quiet", unit], capture_output=True,
                           timeout=2)
        return r.returncode == 0
    except (OSError, subprocess.SubprocessError):
        return False


def _user_name():
    name = os.environ.get("USER", "")
    if name:
        return name
    try:
        import pwd
        return pwd.getpwuid(os.getuid()).pw_name
    except (ImportError, KeyError, OSError):
        return ""


def uinput_im_device(devices_text):
    """/proc/bus/input/devices có thiết bị ảo của bộ gõ đó (dòng `N: Name="<UINPUT_IM_DEVICE>"`)."""
    for line in devices_text.splitlines():
        if line.startswith("N:") and UINPUT_IM_DEVICE in line:
            return True
    return False


def uinput_im_active(root="", systemd_active=None, user=None):
    """Server uinput của bộ gõ đó đang chạy? `root` / `systemd_active` / `user` để test.

    Rẻ: không có addon của nó thì không đọc gì thêm; có thì đọc một file /proc nhỏ, chỉ hỏi
    systemctl khi file đó không cho thấy thiết bị."""
    if not os.path.exists(root + UINPUT_IM_ADDON):
        return False
    if uinput_im_device(_read(root + INPUT_DEVICES)):
        return True
    user = _user_name() if user is None else user
    check = systemd_active or _systemd_active
    return bool(user) and check(UINPUT_IM_SERVER_UNIT % user)


def ibus_engine_names(output):
    """Tên engine trong output của `ibus list-engine --name-only` (mỗi dòng một tên).

    Nhận cả dạng không có --name-only ("language: English" rồi "  tên - Tên dài"). Tên engine
    không có ": " (vd "xkb:us::eng") nên dòng tiêu đề nhận ra được."""
    names = set()
    for line in output.splitlines():
        if not line.strip() or (not line[:1].isspace() and ": " in line):
            continue          # dòng trống / tiêu đề ngôn ngữ
        name = line.strip().split(" - ", 1)[0].strip()
        if name:
            names.add(name)
    return names


def _ibus_engines():
    """Output của `ibus list-engine --name-only` từ daemon đang chạy; None = không hỏi được."""
    if not shutil.which("ibus"):
        return None
    try:
        r = subprocess.run(["ibus", "list-engine", "--name-only"], capture_output=True,
                           text=True, timeout=3)
        return r.stdout if r.returncode == 0 else None
    except (OSError, subprocess.SubprocessError):
        return None


def ibus_loaded(snap):
    """ibus-daemon đang chạy đã nạp engine VietTelex chưa: True / False / None (không biết:
    IBus không chạy, hoặc không hỏi được daemon)."""
    if not snap.get("ibus_running"):
        return None
    out = snap.get("ibus_engines")
    if out is None:
        return None
    return IBUS_ENGINE in ibus_engine_names(out)


def ibus_restart_action(a, already_restarted):
    """Hướng dẫn tự `ibus restart` MỘT lần khi daemon chạy mà chưa thấy VietTelex (vừa cài gói;
    `ibus write-cache` không giúp daemon đang chạy). 'restart' = khởi động lại ngay;
    'still_missing' = đã thử rồi mà vẫn chưa thấy (còn nút tay); None = không cần."""
    if a.get("framework") != "ibus" or not a.get("installed", {}).get("ibus"):
        return None
    if a.get("ibus_loaded") is not False:
        return None
    return "still_missing" if already_restarted else "restart"


# viettelex-text-tool (gói viettelex-text-tools): thư mục riêng ${libdir}/viettelex —
# Debian /usr/lib/<multiarch>, Fedora /usr/lib64, Arch /usr/lib (CMake VT_TEXT_TOOL_INSTALLED).
TEXT_TOOL_GLOBS = ("/usr/lib/*/viettelex/viettelex-text-tool", "/usr/lib64/viettelex/viettelex-text-tool",
                   "/usr/lib/viettelex/viettelex-text-tool")


def text_tool_path(env=None, globber=None, executable=None):
    """Đường dẫn helper công cụ văn bản / gợi ý, hoặc None khi chưa cài viettelex-text-tools."""
    env = os.environ if env is None else env
    globber = globber or glob.glob
    executable = executable or (lambda p: os.access(p, os.X_OK))
    cands = [env["VIETTELEX_TEXT_TOOL"]] if env.get("VIETTELEX_TEXT_TOOL") else []
    for g in TEXT_TOOL_GLOBS:
        cands += sorted(globber(g))
    for p in cands:
        if executable(p):
            return p
    return None


def fcitx5_profile_path():
    base = os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config")
    return os.path.join(base, "fcitx5", "profile")


def collect():
    """Ảnh chụp môi trường (chỉ đọc, không sửa gì)."""
    running = _running({"fcitx5", "ibus-daemon"})
    xinputrc = _read(os.path.expanduser("~/.xinputrc"))
    ibus_component = any(os.path.exists(p) for p in IBUS_COMPONENT_FILES)
    return {
        "fcitx5_installed": bool(shutil.which("fcitx5")),
        "ibus_installed": bool(shutil.which("ibus-daemon") or shutil.which("ibus")),
        "fcitx5_running": "fcitx5" in running,
        "ibus_running": "ibus-daemon" in running,
        "fcitx5_addon": any(os.path.exists(p) for p in FCITX5_ADDON_FILES),
        "ibus_component": ibus_component,
        # Chỉ hỏi daemon khi nó chạy và gói VietTelex đã cài (một lệnh ngắn, chỉ trong app cài đặt).
        "ibus_engines": _ibus_engines() if "ibus-daemon" in running and ibus_component else None,
        "fcitx5_profile": _read(fcitx5_profile_path()),
        "ibus_preload": _gsettings("org.freedesktop.ibus.general", "preload-engines"),
        "gnome_sources": _gsettings("org.gnome.desktop.input-sources", "sources"),
        "env": {k: os.environ.get(k, "") for k in (
            "GTK_IM_MODULE", "QT_IM_MODULE", "XMODIFIERS", "XDG_SESSION_TYPE",
            "XDG_CURRENT_DESKTOP")},
        "xinputrc": xinputrc,
        "other_vn": sorted(n for p, n in OTHER_VN_IMS.items() if os.path.exists(p)),
        "uinput_im": uinput_im_active(),
        "has_configtool": bool(shutil.which("fcitx5-configtool")),
        "has_gnome_settings": bool(shutil.which("gnome-control-center")),
        "has_ibus_setup": bool(shutil.which("ibus-setup")),
        "gnome_fcitx5": gnome_fcitx5.is_enabled(),
    }


def _fcitx5_enabled(profile):
    """~/.config/fcitx5/profile có mục `Name=viettelex` trong một Groups/*/Items/*."""
    for line in profile.splitlines():
        k, _, v = line.partition("=")
        if k.strip() == "Name" and v.strip() == FCITX5_ADDON:
            return True
    return False


def _ibus_enabled(preload, gnome_sources):
    return ("'%s'" % IBUS_ENGINE) in preload or ("('ibus', '%s')" % IBUS_ENGINE) in gnome_sources


def active_framework(snap):
    """Framework mà app đang dùng: 'fcitx5' | 'ibus' | None.

    Chỉ một trong hai đang chạy ⇒ tin process: trên GNOME env luôn là ibus (gnome-shell đặt),
    kể cả khi Fcitx5 đã thế chỗ ibus-daemon. Còn lại: env, rồi im-config, rồi process."""
    fcitx5, ibus = snap.get("fcitx5_running"), snap.get("ibus_running")
    if fcitx5 and not ibus:
        return "fcitx5"
    if ibus and not fcitx5:
        return "ibus"
    env = snap.get("env", {})
    vals = [env.get("GTK_IM_MODULE", ""), env.get("QT_IM_MODULE", ""),
            env.get("XMODIFIERS", "")]
    joined = " ".join(v.lower() for v in vals)
    if "fcitx" in joined:
        return "fcitx5"
    if "ibus" in joined:
        return "ibus"
    rc = snap.get("xinputrc", "")
    for line in rc.splitlines():
        s = line.strip()
        if s.startswith("run_im"):
            if "fcitx" in s:
                return "fcitx5"
            if "ibus" in s:
                return "ibus"
    if snap.get("fcitx5_running"):
        return "fcitx5"
    if snap.get("ibus_running"):
        return "ibus"
    return None


def assess(snap):
    """Kết luận cho UI: framework, từng bước đã xong chưa, cảnh báo."""
    fw = active_framework(snap)
    if fw is None:
        # Chưa có gì chạy: ưu tiên cái đã cài VietTelex (Fcitx5 trước — quyết định đã chốt).
        if snap.get("fcitx5_addon"):
            fw = "fcitx5"
        elif snap.get("ibus_component"):
            fw = "ibus"
    installed = {
        "fcitx5": snap.get("fcitx5_addon", False),
        "ibus": snap.get("ibus_component", False),
    }
    enabled = {
        "fcitx5": _fcitx5_enabled(snap.get("fcitx5_profile", "")),
        "ibus": _ibus_enabled(snap.get("ibus_preload", ""), snap.get("gnome_sources", "")),
    }
    running = {"fcitx5": snap.get("fcitx5_running", False),
               "ibus": snap.get("ibus_running", False)}
    warnings = []
    if snap.get("other_vn"):
        warnings.append("other_vn")
    if snap.get("uinput_im"):
        warnings.append("uinput_im")
    if snap.get("env", {}).get("XDG_SESSION_TYPE", "").lower() == "wayland":
        warnings.append("wayland_chromium")
    if fw == "ibus" and snap.get("fcitx5_running") and snap.get("ibus_running"):
        warnings.append("both_running")
    loaded = ibus_loaded(snap)
    ok = bool(fw) and installed.get(fw, False) and running.get(fw, False) and enabled.get(fw, False)
    if fw == "ibus" and loaded is False:
        ok = False        # nguồn nhập có VietTelex nhưng daemon chưa biết nó: gõ không ra gì
    return {
        "framework": fw,
        "installed": installed,
        "enabled": enabled,
        "running": running,
        "ibus_loaded": loaded,
        "ok": ok,
        "warnings": warnings,
        "other_vn": snap.get("other_vn", []),
        "gnome_fcitx5": snap.get("gnome_fcitx5", False),
    }

