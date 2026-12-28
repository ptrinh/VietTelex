// docs/WINDOWS-APP-FEEL-SPEC.md — the portable decisions behind "cài xong là gõ được, dùng
// như một app" (core/app_feel.h) and the portable build (core/portable.h), plus the two
// guide pages it rewrites (no other input method named there).
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "app_feel.h"
#include "idle_trim.h"
#include "input_switch.h"
#include "onboarding.h"
#include "portable.h"
#include "switch_sound.h"
#include "settings.h"
#include "settings_pages.h"
#include "strings.h"
#include "test.h"

using namespace vtx;

namespace {
constexpr unsigned kVi = 0x042A;
constexpr uintptr_t kUs = 0x04090409, kUk = 0x08090809, kFr = 0x040C040C, kViHkl = 0x042A042A;

std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
}  // namespace

// ---------------------------------------------------------------- §1 keyboard at start

TEST(feel_keyboard_nothing_for_portable_system_or_unregistered) {
    KeyboardStatus s;
    s.inUserList = false;
    s.firstRun = true;
    s.reselectPending = true;
    for (int i = 0; i < 3; ++i) {
        KeyboardStatus t = s;
        if (i == 0) t.portable = true;
        if (i == 1) t.systemAccount = true;
        if (i == 2) t.tipRegistered = false;
        const KeyboardPlan p = planKeyboardAtStart(t);
        CHECK(!p.add && !p.makeDefault && !p.select && !p.rememberPrevious);
    }
}

TEST(feel_keyboard_missing_is_added_made_default_and_selected) {
    KeyboardStatus s;
    s.inUserList = false;  // removed by hand, or never reached this user
    const KeyboardPlan p = planKeyboardAtStart(s);
    CHECK(p.add && p.makeDefault && p.select && p.rememberPrevious);
}

TEST(feel_keyboard_first_run_selects_even_when_listed) {
    KeyboardStatus s;
    s.inUserList = true;  // the MSI's SetupUser already added it
    s.firstRun = true;
    const KeyboardPlan p = planKeyboardAtStart(s);
    CHECK(p.add && p.makeDefault && p.select);
}

TEST(feel_keyboard_existing_user_untouched) {
    KeyboardStatus s;
    s.inUserList = true;
    const KeyboardPlan p = planKeyboardAtStart(s);
    CHECK(!p.add && !p.makeDefault && !p.select && !p.rememberPrevious);
}

TEST(feel_keyboard_reopen_after_tray_exit_selects_again) {
    KeyboardStatus s;
    s.inUserList = true;
    s.reselectPending = true;
    const KeyboardPlan p = planKeyboardAtStart(s);
    CHECK(p.select && p.rememberPrevious);
    CHECK(!p.add && !p.makeDefault);  // the default stays whatever the user has
}

// ---------------------------------------------------------------- §2 new vs existing users

TEST(feel_new_user_gets_tray_existing_keeps_choice) {
    CHECK(isNewUser(false, false, false));
    CHECK(!isNewUser(true, false, false));   // settings stored by an older version
    CHECK(!isNewUser(false, true, false));   // set up before
    CHECK(!isNewUser(false, false, true));   // saw the welcome before
    Settings s;
    CHECK(!s.showTrayIcon);  // the shared default (TIP snapshot) is unchanged
    applyNewUserDefaults(s);
    CHECK(s.showTrayIcon);
    CHECK(s.trayIconStyle == "letter");  // V/E letter by default
    // Nothing else moves.
    Settings d, n;
    applyNewUserDefaults(n);
    n.showTrayIcon = d.showTrayIcon;
    CHECK(n == d);
}

// ---------------------------------------------------------------- built-in keyboard removal

TEST(feel_after_builtin_removal_puts_viettelex_back) {
    // Report 12/11/2026: the removal took VietTelex out of the list too ⇒ it is added back.
    BuiltInRemovalOutcome o = afterBuiltInRemoval(true, false, false, true);
    CHECK(o.readd);
    CHECK(o.ok);
    // VietTelex still there: nothing to add.
    CHECK(!afterBuiltInRemoval(true, false, true, true).readd);
    // Portable / not registered: never added (nothing to add).
    CHECK(!afterBuiltInRemoval(true, false, false, false).readd);
    // Windows said done but the keyboard is still listed: not reported as removed.
    CHECK(!afterBuiltInRemoval(true, true, true, true).ok);
    CHECK(!afterBuiltInRemoval(false, false, true, true).ok);
}

// ---------------------------------------------------------------- switch sound

TEST(feel_switch_sound_is_off_by_default_and_never_in_a_game) {
    CHECK(!Settings().switchSound);
    CHECK(!playsSwitchSound(false, false));
    CHECK(playsSwitchSound(true, false));
    CHECK(!playsSwitchSound(true, true));  // keys pass through: stay silent
    Settings s;
    s.switchSound = true;
    const std::vector<uint8_t> blob = serialize(s);
    Settings r;
    CHECK(deserialize(blob.data(), blob.size(), r) && r.switchSound);  // bit 31 round-trips
}

TEST(feel_switch_sound_is_a_valid_short_wav_rising_for_viet) {
    const std::vector<uint8_t> vi = switchSoundWav(true), en = switchSoundWav(false);
    CHECK(vi.size() == en.size() && vi != en);
    CHECK(std::string(vi.begin(), vi.begin() + 4) == "RIFF" && std::string(vi.begin() + 8, vi.begin() + 12) == "WAVE");
    auto u32 = [](const std::vector<uint8_t>& w, size_t at) {
        return static_cast<uint32_t>(w[at]) | (w[at + 1] << 8) | (w[at + 2] << 16) | (static_cast<uint32_t>(w[at + 3]) << 24);
    };
    CHECK_EQ(u32(vi, 4), static_cast<uint32_t>(vi.size() - 8));
    CHECK_EQ(u32(vi, 40), static_cast<uint32_t>(vi.size() - 44));
    CHECK_EQ(u32(vi, 24), static_cast<uint32_t>(kSwitchSoundRate));
    const size_t frames = (vi.size() - 44) / 2;
    CHECK(frames * 1000 / kSwitchSoundRate <= 300);  // short: never in the way of typing
    // Zero crossings per half: Việt goes low -> high, Anh high -> low; quiet (well under full scale).
    auto crossings = [&](const std::vector<uint8_t>& w, size_t from, size_t to) {
        int n = 0, peak = 0;
        int16_t prev = 0;
        for (size_t i = from; i < to; ++i) {
            const int16_t v = static_cast<int16_t>(w[44 + i * 2] | (w[45 + i * 2] << 8));
            if ((prev < 0) != (v < 0)) ++n;
            if (v > peak) peak = v;
            prev = v;
        }
        CHECK(peak < 32767 / 3);
        return n;
    };
    CHECK(crossings(vi, 0, frames / 2) < crossings(vi, frames / 2, frames));
    CHECK(crossings(en, 0, frames / 2) > crossings(en, frames / 2, frames));
}

// ---------------------------------------------------------------- #159 start hidden

TEST(feel_start_hidden_keeps_settings_closed_on_plain_start) {
    CHECK(!Settings().startHidden);                    // off by default: a plain start opens Settings
    CHECK(opensSettingsAtStart(false, false, false));
    CHECK(!opensSettingsAtStart(false, false, true));  // the option: tray only
    CHECK(!opensSettingsAtStart(true, false, false));  // autostart: never a window
    CHECK(!opensSettingsAtStart(true, false, true));
    CHECK(opensSettingsAtStart(false, true, true));    // --settings (installer) always opens it
    // Round trip through the stored snapshot.
    Settings s;
    s.startHidden = true;
    const std::vector<uint8_t> blob = serialize(s);
    Settings r;
    CHECK(deserialize(blob.data(), blob.size(), r) && r.startHidden);
}

// ---------------------------------------------------------------- §2/§3 tray state

TEST(feel_tray_state_installed) {
    // The TIP's own word wins.
    CHECK(trayStateFor(false, 1, false, 0x0409, false, false) == TrayState::Vietnamese);
    CHECK(trayStateFor(false, 2, false, kVi, true, false) == TrayState::English);
    // VietTelex selected, per-app memory.
    CHECK(trayStateFor(false, 0, false, kVi, true, false) == TrayState::Vietnamese);
    CHECK(trayStateFor(false, 0, false, kVi, false, false) == TrayState::English);
    CHECK(trayStateFor(false, 0, false, kVi, true, true) == TrayState::English);  // Luôn tiếng Anh
    // Another keyboard selected (Win+Space by mistake): off.
    CHECK(trayStateFor(false, 0, false, 0x0409, true, false) == TrayState::Off);
    CHECK(trayStateFor(false, 0, false, 0x0411, false, false) == TrayState::Off);
    // Unknown layout: no claim of "off".
    CHECK(trayStateFor(false, 0, false, 0, true, false) == TrayState::Vietnamese);
    // Console without the prop: its thread layout is cmd's — English, never "off".
    CHECK(trayStateFor(false, 0, true, 0x0409, true, false) == TrayState::English);
}

TEST(feel_tray_state_portable) {
    CHECK(trayStateFor(true, 0, false, 0x0409, true, false) == TrayState::Vietnamese);
    CHECK(trayStateFor(true, 0, false, 0x0409, false, false) == TrayState::English);
    CHECK(trayStateFor(true, 0, false, 0x0409, true, true) == TrayState::English);
    // The installed TIP or another Vietnamese keyboard there: portable yields -> off.
    CHECK(trayStateFor(true, 1, false, kVi, true, false) == TrayState::Off);
    CHECK(trayStateFor(true, 2, false, 0x0409, true, false) == TrayState::Off);
    CHECK(trayStateFor(true, 0, false, kVi, true, false) == TrayState::Off);
    // Consoles are typed by the portable hook like any app.
    CHECK(trayStateFor(true, 0, true, 0x0409, true, false) == TrayState::Vietnamese);
}

TEST(feel_tray_left_click) {
    CHECK(trayClickAction(TrayState::Vietnamese, false) == TrayClick::ToggleLanguage);
    CHECK(trayClickAction(TrayState::English, false) == TrayClick::ToggleLanguage);
    CHECK(trayClickAction(TrayState::Off, false) == TrayClick::SelectVietTelex);
    CHECK(trayClickAction(TrayState::English, true) == TrayClick::ToggleLanguage);
    CHECK(trayClickAction(TrayState::Off, true) == TrayClick::SwitchToEnglishKeys);
}

// ---------------------------------------------------------------- §4 welcome "Xử lý" row

// (2.0.8) First start after install, English keyboard only: the taskbar stayed ENG and the
// welcome's try box took "tieengs vieetj" raw until Win+Space.
// 1. "Select for the session" never asked for the session: the fallback for a header without
//    the flags had TF_IPPMF_FORSESSION = 1, which is TF_IPPMF_ENABLEPROFILE. The values are
//    the Windows SDK's (msctf.h).
TEST(feel_session_select_flags_are_the_sdk_values) {
    CHECK_EQ(kIppmfForProcess, 0x10000000u);
    CHECK_EQ(kIppmfForSession, 0x20000000u);
    CHECK_EQ(kIppmfEnableProfile, 0x00000001u);
    CHECK_EQ(kIppmfDisableProfile, 0x00000002u);
    CHECK_EQ(kIppmfDontCareCurrentInputLanguage, 0x00000004u);
    const uint32_t f = sessionSelectFlags();
    CHECK_EQ(f, 0x20000004u);                 // 2.0.7 passed 0x00000005
    CHECK(f & kIppmfForSession);
    CHECK(f & kIppmfDontCareCurrentInputLanguage);
    CHECK(!(f & kIppmfEnableProfile));        // the user's list is never changed as a side effect
    CHECK(!(f & kIppmfDisableProfile));
    CHECK(!(f & kIppmfForProcess));
}

// 2. With another input language current, ActivateProfile only marks the profile; the
//    welcome window, once in front, requests the Vietnamese input language in its try box
//    and checks that the text service is active there — and says so when Windows does not
//    follow, instead of "ready" over an English keyboard.
TEST(feel_welcome_selects_the_keyboard_and_checks) {
    // Installed, the text service not active in the window: request, a few times.
    CHECK(welcomeSelectStep(false, false, 0) == WelcomeSelect::Request);
    CHECK(welcomeSelectStep(false, false, 1) == WelcomeSelect::Request);
    CHECK(welcomeSelectStep(false, false, kWelcomeSelectRequests - 1) == WelcomeSelect::Request);
    // Windows did not follow: the window says so and offers the action.
    CHECK(welcomeSelectStep(false, false, kWelcomeSelectRequests) == WelcomeSelect::AskUser);
    CHECK(welcomeSelectStep(false, false, kWelcomeSelectRequests + 5) == WelcomeSelect::AskUser);
    // Active here (at once, after a request, or after the user's own Win+Space): done.
    CHECK(welcomeSelectStep(false, true, 0) == WelcomeSelect::Done);
    CHECK(welcomeSelectStep(false, true, 1) == WelcomeSelect::Done);
    CHECK(welcomeSelectStep(false, true, kWelcomeSelectRequests) == WelcomeSelect::Done);
    // Portable: no text service, the hook types in the box whatever the keyboard.
    CHECK(welcomeSelectStep(true, false, 0) == WelcomeSelect::Done);
    CHECK(welcomeSelectStep(true, false, kWelcomeSelectRequests) == WelcomeSelect::Done);
    CHECK(kWelcomeSelectRequests >= 2);
    // The whole wait before the window speaks up stays short.
    CHECK(kWelcomeSelectRequests * kWelcomeSelectWaitMs <= 2000u);
}

// Windows' own Vietnamese keyboard loaded next to VietTelex (left in the session by an older
// uninstall): the request goes to VietTelex's input locale, not to the first Vietnamese one.
TEST(feel_welcome_requests_viettelex_input_locale) {
    const uint32_t us = 0x04090409;  // registration.h kSubstituteLayout
    const uintptr_t both[] = {0x04090409, 0x042A042A, 0x0409042A};
    CHECK(pickVietTelexHkl(both, 3, us) == 0x0409042A);
    CHECK(pickVietnameseHkl(both, 3) == 0x042A042A);  // the plain picker: the first
    const uintptr_t onlyOurs[] = {0x04090409, 0x0409042A};
    CHECK(pickVietTelexHkl(onlyOurs, 2, us) == 0x0409042A);
    // Ours is not there under that form: the first Vietnamese one, as before.
    const uintptr_t other[] = {0x04090409, 0x042A042A};
    CHECK(pickVietTelexHkl(other, 2, us) == 0x042A042A);
    const uintptr_t none[] = {0x04090409};
    CHECK(pickVietTelexHkl(none, 1, us) == 0);
    CHECK(pickVietTelexHkl(nullptr, 0, us) == 0);
    // A sign-extended handle (64-bit) still matches on its 32 bits.
    const uintptr_t wide[] = {static_cast<uintptr_t>(0xFFFFFFFF0409042AULL)};
    if (sizeof(uintptr_t) == 8) CHECK(pickVietTelexHkl(wide, 1, us) == wide[0]);
}

TEST(feel_welcome_select_row_strings) {
    app::setEnglish(false);
    CHECK(std::wstring(app::tr(app::S::WelcomeSelectAsk)).find(L"Win+Space") != std::wstring::npos);
    CHECK(std::wstring(app::tr(app::S::WelcomeSelectAsk)).find(app::tr(app::S::WelcomeSelectButton)) !=
          std::wstring::npos);
    CHECK(std::wstring(app::tr(app::S::WelcomeSelectButton)) == L"Chọn VietTelex");
    CHECK(std::wstring(app::tr(app::S::WelcomeSelectDone)).find(L"VietTelex") != std::wstring::npos);
    app::setEnglish(true);
    CHECK(std::wstring(app::tr(app::S::WelcomeSelectAsk)).find(L"Win+Space") != std::wstring::npos);
    CHECK(std::wstring(app::tr(app::S::WelcomeSelectAsk)).find(app::tr(app::S::WelcomeSelectButton)) !=
          std::wstring::npos);
    CHECK(std::wstring(app::tr(app::S::WelcomeSelectButton)) == L"Select VietTelex");
    app::setEnglish(false);
}

TEST(feel_welcome_resolve_row) {
    // Third-party kinds by property, not by name (this file names no other input method).
    std::vector<ConflictKind> others;
    for (int i = 0; i <= static_cast<int>(ConflictKind::WindowsHotkey); ++i)
        if (isThirdPartyIme(static_cast<ConflictKind>(i))) others.push_back(static_cast<ConflictKind>(i));
    // One kind for every other vendor's IME; the name shown comes from the running image.
    CHECK(others.size() == 1 && others[0] == ConflictKind::OtherIme);
    // Two different products running at once: still the "other input method" row.
    CHECK(welcomeResolveRow({ConflictKind::OtherIme, ConflictKind::OtherIme}) == ResolveRow::OtherInputMethod);
    CHECK(welcomeResolveRow({}) == ResolveRow::None);
    CHECK(welcomeResolveRow({ConflictKind::WindowsHotkey}) == ResolveRow::None);  // Kiểu gõ card covers it
    CHECK(welcomeResolveRow({ConflictKind::MicrosoftVietnamese}) == ResolveRow::WindowsKeyboard);
    for (ConflictKind k : others) {
        CHECK(welcomeResolveRow({k}) == ResolveRow::OtherInputMethod);
        CHECK(welcomeResolveRow({k, ConflictKind::WindowsHotkey}) == ResolveRow::OtherInputMethod);
        CHECK(welcomeResolveRow({ConflictKind::MicrosoftVietnamese, k}) == ResolveRow::Both);
    }
}

// ---------------------------------------------------------------- §5 tray Thoát

TEST(feel_exit_layout) {
    const uintptr_t list[] = {kViHkl, kFr, kUk, kUs};
    CHECK(pickExitLayout(list, 4, kUk) == kUk);      // the one used before VietTelex
    CHECK(pickExitLayout(list, 4, 0) == kUs);        // nothing saved: US English
    CHECK(pickExitLayout(list, 4, 0x04070407) == kUs);  // saved one no longer installed
    CHECK(pickExitLayout(list, 4, kViHkl) == kUs);   // never "back" to a Vietnamese one
    const uintptr_t noUs[] = {kViHkl, kFr};
    CHECK(pickExitLayout(noUs, 2, 0) == kFr);        // first non-Vietnamese
    const uintptr_t onlyVi[] = {kViHkl};
    CHECK(pickExitLayout(onlyVi, 1, kUs) == 0);      // nothing to switch to
    CHECK(pickExitLayout(nullptr, 0, kUs) == 0);
    CHECK(rememberableLayout(kUs) && !rememberableLayout(kViHkl) && !rememberableLayout(0));
}

// ---------------------------------------------------------------- portable: mode + paths

TEST(portable_marker_detection) {
    std::set<std::wstring> files;
    auto exists = [&files](const std::wstring& p) { return files.count(p) != 0; };
    CHECK(!portable::detectPortable(L"D:\\Tools\\VietTelex", exists));
    files.insert(L"D:\\Tools\\VietTelex\\portable.ini");
    CHECK(portable::detectPortable(L"D:\\Tools\\VietTelex", exists));
    CHECK(portable::detectPortable(L"D:\\Tools\\VietTelex\\", exists));  // trailing separator
    files = {L"E:\\VietTelex.portable"};
    CHECK(portable::detectPortable(L"E:\\", exists));
    CHECK(!portable::detectPortable(L"", exists));
    CHECK(portable::exeDirOf(L"C:\\Program Files\\VietTelex\\VietTelex.exe") == L"C:\\Program Files\\VietTelex");
    CHECK(portable::exeDirOf(L"VietTelex.exe") == L"");
}

TEST(portable_settings_path) {
    CHECK(portable::settingsPath(L"D:\\VT", true, L"C:\\Users\\a\\AppData\\Roaming") == L"D:\\VT\\settings.ini");
    CHECK(portable::settingsPath(L"D:\\VT", false, L"C:\\Users\\a\\AppData\\Roaming") ==
          L"C:\\Users\\a\\AppData\\Roaming\\VietTelex\\settings.ini");  // read-only folder / CD / share
    CHECK(portable::settingsPath(L"D:\\VT", false, L"") == L"");
    CHECK(portable::settingsPath(L"", true, L"C:\\R\\") == L"C:\\R\\VietTelex\\settings.ini");
}

TEST(portable_start_and_yield) {
    CHECK(portable::decideStart(false) == portable::StartAction::Run);
    CHECK(portable::decideStart(true) == portable::StartAction::ExitInstalledRunning);
    CHECK(!portable::yields(0, 0x0409));
    CHECK(!portable::yields(0, 0));
    CHECK(portable::yields(1, 0x0409));   // installed TIP active, Vietnamese
    CHECK(portable::yields(2, 0x0409));   // installed TIP active, English: still its window
    CHECK(portable::yields(0, kVi));      // a Vietnamese keyboard selected
    // Names that keep the installed TIP from ever talking to a portable copy.
    CHECK(std::wstring(portable::kWindowClass) != L"VietTelexAppWindow");
    CHECK(std::wstring(portable::kMutexName) != L"Local\\VietTelex.App");
}

// Báo lỗi 1.3.17 ("bản portable không hoạt động"): Explorer's "Run" inside the zip copies
// only the exe to a temp folder — no portable.ini, so it started as the installed build.
TEST(portable_launched_from_archive) {
    const std::wstring tmp = L"C:\\Users\\a\\AppData\\Local\\Temp\\";
    CHECK(portable::launchedFromArchive(
        tmp + L"Temp1_VietTelex-1.3.17-portable-x64.zip\\VietTelex-1.3.17-portable-x64\\VietTelex.exe"));
    CHECK(portable::launchedFromArchive(tmp + L"Temp2_vt.ZIP\\VietTelex.exe"));  // case, Temp2_
    CHECK(portable::launchedFromArchive(tmp + L"7zO4A1B2C3D\\VietTelex.exe"));
    CHECK(portable::launchedFromArchive(tmp + L"Rar$EXa1234.5678\\VietTelex-1.3.17-portable-x64\\VietTelex.exe"));
    CHECK(portable::launchedFromArchive(L"C:/Users/a/AppData/Local/Temp/Temp1_x.zip/VietTelex.exe"));
    // Unzipped folders, installed builds, the update watcher's copy: not from an archive.
    CHECK(!portable::launchedFromArchive(L"D:\\Tools\\VietTelex-1.3.17-portable-x64\\VietTelex.exe"));
    CHECK(!portable::launchedFromArchive(L"C:\\Program Files\\VietTelex\\VietTelex.exe"));
    CHECK(!portable::launchedFromArchive(L"C:\\Users\\a\\AppData\\Local\\VietTelex\\VietTelex.exe"));
    CHECK(!portable::launchedFromArchive(tmp + L"VietTelex-update-1234.exe"));
    CHECK(!portable::launchedFromArchive(L"D:\\zip\\VietTelex.exe"));         // a folder just named "zip"
    CHECK(!portable::launchedFromArchive(L"D:\\VietTelex.zip.exe"));          // the file name never counts
    CHECK(!portable::launchedFromArchive(L"D:\\.zip"));
    CHECK(!portable::launchedFromArchive(L""));
}

// Portable tray click while it yields: with only Vietnamese keyboards in the list there is
// nothing to switch to — explain instead of a silent no-op.
TEST(portable_yield_click) {
    const uintptr_t onlyVi[] = {0x042A042A};
    CHECK(portable::yieldClick(pickExitLayout(onlyVi, 1, 0)) == portable::YieldClick::ExplainNoOtherKeyboard);
    const uintptr_t withUs[] = {0x042A042A, 0x04090409};
    CHECK(portable::yieldClick(pickExitLayout(withUs, 2, 0)) == portable::YieldClick::SwitchLayout);
}

TEST(portable_hook_plan) {
    for (AppMode m : {AppMode::InPlace, AppMode::Composition, AppMode::HookFallback, AppMode::Direct}) {
        const portable::HookPlan p = portable::hookPlan(m, false, false);
        CHECK(p.install && !p.direct);  // no TIP to fall back to: plain hook typing everywhere
        CHECK(!portable::hookPlan(m, true, false).install);   // password box
        CHECK(!portable::hookPlan(m, false, true).install);   // yields
    }
    CHECK(!portable::hookPlan(AppMode::Off, false, false).install);  // Luôn tiếng Anh
    CHECK(portable::isPasswordField("Edit", 0x20));
    CHECK(portable::isPasswordField("RichEdit20W", 0x50010020));
    CHECK(!portable::isPasswordField("Edit", 0x50010000));
    CHECK(!portable::isPasswordField("Chrome_RenderWidgetHostHWND", 0x20));
}

TEST(portable_autostart_points_at_this_copy) {
    const std::wstring exe = L"D:\\Tools\\VietTelex\\VietTelex.exe";
    CHECK(portable::autostartCommand(exe) == L"\"D:\\Tools\\VietTelex\\VietTelex.exe\" --background");
    CHECK(portable::autostartPointsHere(L"\"d:\\tools\\viettelex\\VIETTELEX.EXE\" --background", exe));
    CHECK(!portable::autostartPointsHere(L"\"C:\\Program Files\\VietTelex\\VietTelex.exe\" --background", exe));
    CHECK(!portable::autostartPointsHere(L"", exe));
}

// ---------------------------------------------------------------- portable: settings.ini

TEST(portable_kv_round_trip) {
    portable::KeyValueFile f;
    f.setDword("vniMode", 1);
    f.setDword("showTrayIcon", 0);
    f.setQword("lastUpdateCheck", 13412345678901234567ull);
    f.setString("switchHotkey", "ctrl-shift");
    f.setString("note", "dòng 1\nline\t2 \\ end\r");
    static const char kBin[] = "{\"ko\":\"kh\xC3\xB4ng\"}\0\xFF";
    const std::string bin(kBin, sizeof kBin - 1);
    f.setBinary("shortcuts", bin);
    f.setDword("AppLanguage\\notepad.exe", 0);
    f.setDword("AppLanguage\\chrome.exe", 1);
    const std::string text = f.serialize();
    portable::KeyValueFile g;
    g.parse(text);
    uint32_t d = 9;
    uint64_t q = 0;
    std::string s;
    CHECK(g.getDword("vniMode", d) && d == 1);
    CHECK(g.getDword("showTrayIcon", d) && d == 0);
    CHECK(g.getQword("lastUpdateCheck", q) && q == 13412345678901234567ull);
    CHECK(g.getString("switchHotkey", s) && s == "ctrl-shift");
    CHECK(g.getString("note", s) && s == "dòng 1\nline\t2 \\ end\r");
    CHECK(g.getBinary("shortcuts", s) && s == bin);
    CHECK(!g.getString("vniMode", s));  // typed: a DWORD is not a string
    const auto langs = g.dwordsWithPrefix("AppLanguage\\");
    CHECK(langs.size() == 2 && langs.at("notepad.exe") == 0 && langs.at("chrome.exe") == 1);
    CHECK(g.serialize() == text);
    CHECK(text.find('\n') != std::string::npos && text.find("[VietTelex]") != std::string::npos);
}

TEST(portable_kv_tolerates_hand_edits_and_garbage) {
    portable::KeyValueFile f;
    f.parse("\xEF\xBB\xBF; comment\r\n# other\r\n[VietTelex]\r\n\r\nvniMode=dword:1\nbad line\n=dword:1\n"
            "x=dword:-1\ny=dword:99999999999\nz=hex:abc\nw=sz:a\\q\nv=what:1\nok=sz:yes\nhx=hex:00FF\n");
    uint32_t d = 0;
    std::string s;
    CHECK(f.getDword("vniMode", d) && d == 1);
    CHECK(!f.getDword("x", d) && !f.getDword("y", d));
    CHECK(!f.getBinary("z", s) && !f.getString("w", s));
    CHECK(f.getString("ok", s) && s == "yes");
    CHECK(f.getBinary("hx", s) && s == std::string("\0\xFF", 2));
    CHECK(f.entries().size() == 3);
    // Invalid names are never written.
    portable::KeyValueFile g;
    g.setDword("", 1);
    g.setDword("a=b", 1);
    g.setDword("a\nb", 1);
    g.setDword(";x", 1);
    CHECK(g.entries().empty());
}

// ---------------------------------------------------------------- portable: Settings pages

TEST(portable_settings_pages_hide_keyboard_rows) {
    Settings s;
    s.showTrayIcon = true;
    app::PageContext c;
    for (bool& e : c.expanded) e = true;
    c.offerDefaultInput = true;
    auto has = [](const std::vector<app::PageRow>& rows, app::PageControl pc) {
        for (const app::PageRow& r : rows)
            if (r.kind == app::RowKind::Control && r.id == static_cast<int>(pc)) return true;
        return false;
    };
    auto all = [&](const app::PageContext& ctx) {
        std::vector<app::PageRow> out;
        for (int p = 0; p < static_cast<int>(app::SettingsPage::Count); ++p)
            for (const app::PageRow& r : app::settingsPageRows(static_cast<app::SettingsPage>(p), s, ctx))
                out.push_back(r);
        return out;
    };
    const auto installed = all(c);
    c.portable = true;
    const auto port = all(c);
    for (app::PageControl pc : {app::PageControl::PerAppWin, app::PageControl::DefaultInput,
                                app::PageControl::IconPicker, app::PageControl::Uninstall}) {
        CHECK(has(installed, pc));
        CHECK(!has(port, pc));
    }
    // Everything else stays: the switch key, tray, updates check, links.
    for (app::PageControl pc : {app::PageControl::SwitchHotkey, app::PageControl::About,
                                app::PageControl::Links, app::PageControl::TrayStyle})
        CHECK(has(port, pc));
}

// ---------------------------------------------------------------- strings + guide pages

TEST(feel_new_strings) {
    app::setEnglish(false);
    CHECK(std::wstring(app::tr(app::S::ReadyTitle)).find(L"Đã sẵn sàng") == 0);
    CHECK(std::wstring(app::tr(app::S::ReadySwitchLine)).find(L"Ctrl+Shift") != std::wstring::npos);
    CHECK(std::wstring(app::tr(app::S::MenuExit)).find(L"Thoát") == 0);
    app::setEnglish(true);
    CHECK(std::wstring(app::tr(app::S::ReadySwitchLine)).find(L"Ctrl+Shift") != std::wstring::npos);
    app::setEnglish(false);
}

// #225: "Ẩn biểu tượng khay" sat directly above "Thoát VietTelex"; a user aiming at Thoát hid
// the icon and could not find the way back. Thoát is alone under the last separator, the
// item next to it only opens a window, and the notice after hiding says how to undo it.
TEST(feel_tray_menu_keeps_hide_away_from_exit) {
    using E = TrayMenuEntry;
    for (int tools = 0; tools < 2; ++tools) {
        for (int portable = 0; portable < 2; ++portable) {
            const std::vector<E> m = trayMenuLayout(tools != 0, portable != 0);
            const size_t n = m.size();
            CHECK(n >= 8);
            if (n < 8) continue;
            CHECK(m[n - 1] == E::Exit);
            CHECK(m[n - 2] == E::Separator);
            CHECK(m[n - 3] == E::About);  // opens a window: harmless when hit by mistake
            size_t hide = n, count[10] = {};
            for (size_t i = 0; i < n; ++i) {
                ++count[static_cast<size_t>(m[i])];
                if (m[i] == E::HideTray) hide = i;
                if (i) CHECK(!(m[i] == E::Separator && m[i - 1] == E::Separator));
            }
            CHECK(hide + 4 < n);  // a separator and three items between it and Thoát
            // Every item exactly once; the tools and the portable switch only where they belong.
            for (E e : {E::GameMode, E::HideTray, E::Settings, E::CheckUpdate, E::About, E::Exit})
                CHECK_EQ(count[static_cast<size_t>(e)], size_t{1});
            CHECK_EQ(count[static_cast<size_t>(E::TextTools)], size_t(tools));
            CHECK_EQ(count[static_cast<size_t>(E::Convert)], size_t(tools));
            CHECK_EQ(count[static_cast<size_t>(E::Autostart)], size_t(portable));
            CHECK(m[0] != E::Separator);
        }
    }
    // The notice: one line, both languages, names the way back (start VietTelex again -> the
    // Chung page, where the switch is) and stays long enough to be read.
    CHECK(kTrayHiddenNoticeMs >= 5000);
    app::setEnglish(false);
    const std::wstring vi = app::tr(app::S::TrayHiddenNotice);
    CHECK(vi.find(L"VietTelex") != std::wstring::npos);
    CHECK(vi.find(app::tr(app::S::TabAbout)) != std::wstring::npos);  // "Chung"
    CHECK(vi.find(L'\n') == std::wstring::npos && vi.size() <= 80);
    app::setEnglish(true);
    const std::wstring en = app::tr(app::S::TrayHiddenNotice);
    CHECK(en.find(L"VietTelex") != std::wstring::npos);
    CHECK(en.find(app::tr(app::S::TabAbout)) != std::wstring::npos);  // "General"
    CHECK(en.find(L'\n') == std::wstring::npos && en.size() <= 80);
    app::setEnglish(false);
}

// The rewritten Windows guide pages (spec item 6) never name another Vietnamese input
// method: behaviour is described instead. Names stored ROT13 (as settings_pages_tests).
TEST(feel_guide_pages_name_no_other_input_method) {
    const char* const kRot13[] = {"havxrl", "bcraxrl", "rixrl", "ivrgxrl", "tbgvrativrg", "ynonaxrl", "onzobb", "kxrl"};
    std::vector<std::string> names;
    for (const char* r : kRot13) {
        std::string n;
        for (const char* c = r; *c; ++c) n.push_back(static_cast<char>((*c - 'a' + 13) % 26 + 'a'));
        names.push_back(n);
    }
    for (const char* page : {"/hdsd/index.html", "/en/guide/index.html", "/download/index.html",
                             "/en/download/index.html"}) {
        std::string text = readFile(std::string(VTX_DOCS_DIR) + page);
        CHECK(!text.empty());
        for (char& c : text)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        for (const std::string& n : names)
            if (text.find(n) != std::string::npos) {
                std::printf("  %s names another input method\n", page);
                CHECK(false);
            }
    }
}

// ---- idle working-set trim (core/idle_trim.h, GitHub #153) ---------------------------------
TEST(idle_trim_only_when_nothing_is_on_screen_and_the_user_is_quiet) {
    using namespace vtx::idletrim;
    State s;
    s.idleMs = kQuietMs;
    CHECK(decide(s) == Decision::Trim);
    s.idleMs = 60000;
    CHECK(decide(s) == Decision::Trim);
    // a window on screen: never (its closing asks again), whatever the idle time
    s.windowOpen = true;
    CHECK(decide(s) == Decision::Drop);
    s.windowOpen = false;
    // typing / clicking just now, or a text tool mid-job: wait, then try again
    s.idleMs = kQuietMs - 1;
    CHECK(decide(s) == Decision::Wait);
    s.idleMs = 0;
    CHECK(decide(s) == Decision::Wait);
    s.idleMs = 60000;
    s.textJobBusy = true;
    CHECK(decide(s) == Decision::Wait);
    // non-stop typing: give up after kMaxRetries waits (no timer forever)
    s.retries = kMaxRetries - 1;
    CHECK(decide(s) == Decision::Wait);
    s.retries = kMaxRetries;
    CHECK(decide(s) == Decision::Drop);
    s.textJobBusy = false;
    CHECK(decide(s) == Decision::Trim);
    // the quiet gap is shorter than the first delay: a trim right after a window closes is
    // never the reason a keystroke stalls (the user had stopped typing for ≥ kQuietMs)
    CHECK(kQuietMs < kDelayMs && kRetryMs >= kQuietMs);
}

// ---------------------------------------------------------------- one-click built-in removal

TEST(feel_built_in_keyboard_removals) {
    const std::string ours = "{12345678-1234-1234-1234-123456789ABC}";
    ViProfile us;  // VietTelex itself: never removed
    us.langId = 0x042A;
    us.isTip = true;
    us.enabled = true;
    us.clsid = ours;
    us.profile = "{87654321-4321-4321-4321-CBA987654321}";
    ViProfile telex = us;  // Windows' built-in Vietnamese TIP
    telex.clsid = "{11111111-2222-3333-4444-555555555555}";
    telex.profile = "{AAAAAAAA-BBBB-CCCC-DDDD-EEEEEEEEEEEE}";
    ViProfile legacy;  // the legacy "Vietnamese" layout
    legacy.langId = 0x042A;
    legacy.enabled = true;
    legacy.hkl = 0x042A042A;
    ViProfile disabled = telex;  // installed, not in the user's list
    disabled.enabled = false;
    disabled.profile = "{BBBBBBBB-BBBB-CCCC-DDDD-EEEEEEEEEEEE}";
    ViProfile variant = legacy;  // a variant layout id: left to Windows Settings
    variant.hkl = 0xF0C1042A;
    const std::vector<std::string> r = builtInKeyboardRemovals({us, telex, legacy, telex, disabled, variant}, ours);
    CHECK_EQ(r.size(), static_cast<size_t>(2));
    CHECK_EQ(r[0], std::string("042A:{11111111-2222-3333-4444-555555555555}{AAAAAAAA-BBBB-CCCC-DDDD-EEEEEEEEEEEE}"));
    CHECK_EQ(r[1], std::string("042A:0000042A"));
    CHECK(builtInKeyboardRemovals({us}, ours).empty());
    CHECK(builtInKeyboardRemovals({}, ours).empty());
}
