// VTXDefaults.swift
// Settings that VTX's simplified Settings window no longer shows, pinned at launch so a
// value left over from an older build (or from the full VietTelex UI) cannot linger
// with no switch to turn it back.
//
// Only behaviour the user dropped on purpose is pinned: VNI (VTX is Telex-only), live
// spell-check, the first-run onboarding window, and the maths / money / date suggestion chips (suggestions are typo
// fixes and tone hints only). Everything else hidden from the window keeps its
// upstream default and is left alone.

enum VTXDefaults {
    /// MAIN, once, before the first keystroke is handled.
    static func apply() {
        let s = AppState.shared
        if s.vniMode { s.vniMode = false }
        if s.liveSpellCheck { s.liveSpellCheck = false }
        if s.mathResults { s.mathResults = false }
        if s.numberChips { s.numberChips = false }
        if s.dateHints { s.dateHints = false }
        // Việt ⇄ Anh starts on ⌃⇧ (upstream ships it off) until the user records another.
        if s.defaults.object(forKey: "switchHotkey") == nil { s.switchHotkey = "ctrl-shift" }
        // VietTelex's first-run "How do you usually type?" window points at the mixed
        // English group the simplified window dropped, and its result card would too.
        // Mark it done so it never opens; the mixed-typing switches keep their defaults.
        if s.defaults.object(forKey: OnboardingLogic.doneKey) as? Bool != true {
            OnboardingLogic.finish(s.defaults)
        }
        OnboardingLogic.dismissCard(s.defaults)
        // The icon picker is gone: the menu bar always shows the VI badge (MenuIcon1).
        if s.menuIcon != MenuIconSwitcher.defaultChoice { s.menuIcon = MenuIconSwitcher.defaultChoice }
    }
}
