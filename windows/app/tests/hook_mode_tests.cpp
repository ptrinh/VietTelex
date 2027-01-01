// hook_mode_tests.cpp — the installed build typing by keyboard hook (app/core/hook_mode.h):
// when it turns on, and that a Windows with working text services never changes.
#include "app_feel.h"
#include "hook_mode.h"
#include "portable.h"
#include "test.h"

using namespace vtx;

namespace {
// The three machines measured on 01/01/2027 (hook_mode.h).
constexpr InputStack kWindowsDesktop{true, true, true};
constexpr InputStack kWindowsOverSsh{false, false, false};
constexpr InputStack kNoTextServices{true, false, false};
}  // namespace

TEST(hook_typing_setting_names) {
    CHECK(parseHookTyping("auto") == HookTyping::Auto && parseHookTyping("") == HookTyping::Auto);
    CHECK(parseHookTyping("?") == HookTyping::Auto);
    CHECK(parseHookTyping("on") == HookTyping::On && parseHookTyping("off") == HookTyping::Off);
    for (HookTyping v : {HookTyping::Auto, HookTyping::On, HookTyping::Off})
        CHECK(parseHookTyping(hookTypingName(v)) == v);
    CHECK(Settings().hookTyping == "auto");
}

TEST(text_services_usable_only_denied_by_both_measurements) {
    CHECK(textServicesUsable(InputStack()));
    CHECK(textServicesUsable(kWindowsDesktop));
    CHECK(!textServicesUsable(kNoTextServices));
    // A service / SSH session reads like the machine without text services: not a desktop,
    // never a reason to change mode.
    CHECK(textServicesUsable(kWindowsOverSsh));
    // One measurement alone never turns the text service off.
    CHECK(textServicesUsable(InputStack{true, true, false}));
    CHECK(textServicesUsable(InputStack{true, false, true}));
}

TEST(hook_types_everywhere_default_unchanged_on_working_windows) {
    // Default setting, text services work: the text service types, as before this mode existed.
    CHECK(!hookTypesEverywhere(false, parseHookTyping(Settings().hookTyping), textServicesUsable(kWindowsDesktop)));
    CHECK(!hookTypesEverywhere(false, HookTyping::Auto, textServicesUsable(kWindowsOverSsh)));
    // Auto where they cannot work: the hook.
    CHECK(hookTypesEverywhere(false, HookTyping::Auto, textServicesUsable(kNoTextServices)));
    // The setting wins both ways.
    CHECK(hookTypesEverywhere(false, HookTyping::On, true));
    CHECK(!hookTypesEverywhere(false, HookTyping::Off, false));
    // The portable build always types by hook, whatever is stored.
    for (HookTyping v : {HookTyping::Auto, HookTyping::On, HookTyping::Off})
        for (bool usable : {false, true}) CHECK(hookTypesEverywhere(true, v, usable));
}

TEST(hook_never_types_beside_a_vietnamese_keyboard) {
    constexpr unsigned kVi = 0x042A, kEn = 0x0409;
    // Forced on where text services work: the portable rule — out wherever the installed
    // VietTelex keyboard (its window prop) or any Vietnamese keyboard is the input method.
    CHECK(portable::yields(1, yieldLangId(true, kVi)) && portable::yields(2, yieldLangId(true, kEn)));
    CHECK(portable::yields(0, yieldLangId(true, kVi)));
    CHECK(!portable::yields(0, yieldLangId(true, kEn)));
    CHECK(trayStateFor(true, 0, false, yieldLangId(true, kVi), true, false) == TrayState::Off);
    // Where they cannot work the VietTelex keyboard is often the window's language and types
    // nothing: the hook types there (before: `tieengs` stayed `tieengs`).
    CHECK(!portable::yields(0, yieldLangId(false, kVi)));
    CHECK(trayStateFor(true, 0, false, yieldLangId(false, kVi), true, false) == TrayState::Vietnamese);
    CHECK(trayStateFor(true, 0, false, yieldLangId(false, kVi), false, false) == TrayState::English);
    // A text service that did load (its prop on the window) is still yielded to.
    CHECK(portable::yields(1, yieldLangId(false, kVi)));
}

TEST(hook_mode_keyboard_list_untouched) {
    // main.cpp ensureKeyboardAtStart passes hookTyping() as `portable`: nothing is added,
    // made the default or selected, on a first run and after tray "Thoát" alike.
    KeyboardStatus ks;
    ks.portable = true;
    ks.firstRun = true;
    ks.reselectPending = true;
    const KeyboardPlan p = planKeyboardAtStart(ks);
    CHECK(!p.add && !p.makeDefault && !p.select && !p.rememberPrevious);
}

TEST(input_mode_line) {
    CHECK(describeInputMode(false, HookTyping::Auto, kWindowsDesktop) ==
          "text service (TSF) (hookTyping auto); text services usable: interactive 1, SM_IMMENABLED 1, default IME window 1");
    CHECK(describeInputMode(false, HookTyping::Auto, kNoTextServices) ==
          "hook types in every app (hookTyping auto); text services NOT usable: interactive 1, SM_IMMENABLED 0, "
          "default IME window 0");
    CHECK(describeInputMode(false, HookTyping::Off, kNoTextServices).rfind("text service (TSF) (hookTyping off)", 0) == 0);
    CHECK(describeInputMode(true, HookTyping::Off, kWindowsDesktop).rfind("hook types in every app (portable build)", 0) == 0);
}
