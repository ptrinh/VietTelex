// HotkeyBindings.swift
// The user-recordable hotkeys of VTX: four "pick this input source" keys (default
// ⌃1…⌃4) and one key that flips QWERTY ⇄ Colemak (default ⌃`). Settings › Shortcuts
// records them; the session-wide tap (TerminalTap) swallows a match and runs the
// action on main.
//
// A binding is either one physical key plus modifiers (fires on keyDown; keycodes are
// physical, so it fires on the same key whichever layout is active) or a modifier-only
// chord of two or more modifiers (⌃⇧, ⌘⇧), which fires on release through
// ModifierChordRecognizer, the same way the Việt ⇄ Anh key does. That key is not here:
// it lives in AppState.switchHotkey.
//
// Stored in the settings suite under "hotkeyBindings" as [action: "keyCode:mods:label"].
// A missing entry means the default; an empty string means the user cleared it.
//
// THREADING: `action(keycode:flags:)` runs on the tap thread, everything else on main.
// The parsed table sits behind `lock`.

import AppKit
import Carbon.HIToolbox

struct KeyCombo: Equatable {
    /// `chordKeyCode` for a modifier-only chord.
    var keyCode: Int64
    /// Only the four relevant modifier bits (ModifierChordRecognizer.relevant).
    var modifiers: CGEventFlags
    /// What the key printed when it was recorded ("1", "`", "K"), for display only.
    var label: String

    init(keyCode: Int64, modifiers: CGEventFlags, label: String) {
        self.keyCode = keyCode
        self.modifiers = modifiers.intersection(ModifierChordRecognizer.relevant)
        self.label = label
    }

    init?(stored: String) {
        let parts = stored.split(separator: ":", maxSplits: 2, omittingEmptySubsequences: false)
        guard parts.count == 3, let code = Int64(parts[0]), let raw = UInt64(parts[1]) else { return nil }
        self.init(keyCode: code, modifiers: CGEventFlags(rawValue: raw), label: String(parts[2]))
        guard !modifiers.isEmpty, !isChord || modifiers.rawValue.nonzeroBitCount >= 2 else { return nil }
    }

    static let chordKeyCode: Int64 = -1

    /// A modifier-only chord, fired on release. Two or more modifiers: one alone would
    /// fire on every ordinary ⇧ or ⌘ tap.
    static func chord(_ modifiers: CGEventFlags) -> KeyCombo {
        KeyCombo(keyCode: chordKeyCode, modifiers: modifiers, label: "")
    }

    var isChord: Bool { keyCode == Self.chordKeyCode }

    var stored: String { "\(keyCode):\(modifiers.rawValue):\(label)" }

    /// "⌃⌥ K", or "⌃ ⇧" for a chord — modifiers in the order macOS menus print them.
    var display: String {
        isChord ? KeyCombo.symbols(modifiers).map(String.init).joined(separator: " ")
                : KeyCombo.symbols(modifiers) + " " + label
    }

    static func symbols(_ flags: CGEventFlags) -> String {
        var s = ""
        if flags.contains(.maskControl) { s += "⌃" }
        if flags.contains(.maskAlternate) { s += "⌥" }
        if flags.contains(.maskShift) { s += "⇧" }
        if flags.contains(.maskCommand) { s += "⌘" }
        return s
    }

    /// Display label for a keycode when the recorder's event gave no printable character.
    static func label(keyCode: Int, characters: String?) -> String {
        switch keyCode {
        case kVK_Space: return "Space"
        case kVK_Return: return "↩"
        case kVK_Tab: return "⇥"
        case kVK_ANSI_Grave: return "`"
        default:
            if let f = fKeys[keyCode] { return f }
            let c = (characters ?? "").uppercased()
            return c.isEmpty ? "#\(keyCode)" : c
        }
    }

    private static let fKeys: [Int: String] = [
        kVK_F1: "F1", kVK_F2: "F2", kVK_F3: "F3", kVK_F4: "F4", kVK_F5: "F5", kVK_F6: "F6",
        kVK_F7: "F7", kVK_F8: "F8", kVK_F9: "F9", kVK_F10: "F10", kVK_F11: "F11", kVK_F12: "F12",
    ]
}

enum HotkeyAction: String, CaseIterable {
    case slot1, slot2, slot3, slot4, layoutToggle

    var defaultCombo: KeyCombo {
        switch self {
        case .slot1: return KeyCombo(keyCode: Int64(kVK_ANSI_1), modifiers: .maskControl, label: "1")
        case .slot2: return KeyCombo(keyCode: Int64(kVK_ANSI_2), modifiers: .maskControl, label: "2")
        case .slot3: return KeyCombo(keyCode: Int64(kVK_ANSI_3), modifiers: .maskControl, label: "3")
        case .slot4: return KeyCombo(keyCode: Int64(kVK_ANSI_4), modifiers: .maskControl, label: "4")
        case .layoutToggle: return KeyCombo(keyCode: Int64(kVK_ANSI_Grave), modifiers: .maskControl, label: "`")
        }
    }

    /// The SwitchHotkey slot number of the four "pick a source" actions.
    var slot: Int? {
        switch self {
        case .slot1: return 1
        case .slot2: return 2
        case .slot3: return 3
        case .slot4: return 4
        case .layoutToggle: return nil
        }
    }
}

enum HotkeyBindings {
    static let defaultsKey = "hotkeyBindings"

    private static let lock = NSLock()
    private static var table: [HotkeyAction: KeyCombo] = resolve(stored: loadStored())

    private static func loadStored() -> [String: String] {
        AppState.shared.defaults.dictionary(forKey: defaultsKey) as? [String: String] ?? [:]
    }

    /// Stored strings → effective table: missing = default, "" or garbage = off.
    static func resolve(stored: [String: String]) -> [HotkeyAction: KeyCombo] {
        var out: [HotkeyAction: KeyCombo] = [:]
        for a in HotkeyAction.allCases {
            if let s = stored[a.rawValue] {
                if let c = KeyCombo(stored: s) { out[a] = c }
            } else {
                out[a] = a.defaultCombo
            }
        }
        return out
    }

    static func combo(for action: HotkeyAction) -> KeyCombo? {
        lock.withLock { table[action] }
    }

    /// MAIN. Sets one binding (nil = clear). Another action holding the same combo is
    /// cleared, so one key never means two things. Returns that action, for the UI.
    @discardableResult
    static func set(_ combo: KeyCombo?, for action: HotkeyAction) -> HotkeyAction? {
        var stored = loadStored()
        var displaced: HotkeyAction?
        lock.withLock {
            if let combo {
                for (other, c) in table where other != action && c.keyCode == combo.keyCode
                    && c.modifiers == combo.modifiers {
                    displaced = other
                    table[other] = nil
                    stored[other.rawValue] = ""
                }
            }
            table[action] = combo
            stored[action.rawValue] = combo?.stored ?? ""
        }
        AppState.shared.defaults.set(stored, forKey: defaultsKey)
        return displaced
    }

    /// MAIN. Back to ⌃1…⌃4 and ⌃`.
    static func resetAll() {
        lock.withLock { table = resolve(stored: [:]) }
        AppState.shared.defaults.removeObject(forKey: defaultsKey)
    }

    /// TAP THREAD, pure lookup: the action bound to this keyDown, if any. Modifiers must
    /// match exactly — ⌃⇧2 is not ⌃2.
    static func action(keycode: Int64, flags: CGEventFlags) -> HotkeyAction? {
        let held = flags.intersection(ModifierChordRecognizer.relevant)
        guard !held.isEmpty else { return nil }
        return lock.withLock {
            table.first { !$0.value.isChord && $0.value.keyCode == keycode && $0.value.modifiers == held }?.key
        }
    }

    /// TAP THREAD: the modifier-only chords to feed ModifierChordRecognizer on flagsChanged.
    static func chordTargets() -> [(action: HotkeyAction, flags: CGEventFlags)] {
        lock.withLock { table.compactMap { $0.value.isChord ? ($0.key, $0.value.modifiers) : nil } }
    }

    /// MAIN. The action whose chord is exactly `flags`, if any (Settings: one chord, one job).
    static func action(chord flags: CGEventFlags) -> HotkeyAction? {
        lock.withLock { table.first { $0.value.isChord && $0.value.modifiers == flags }?.key }
    }

    /// MAIN. Runs a matched action.
    static func perform(_ action: HotkeyAction) {
        if let slot = action.slot {
            SwitchHotkey.selectDirect(slot: slot)
        } else {
            InputModeState.toggleLayout()
        }
    }
}

extension InputModeState {
    /// MAIN. Flip between the QWERTY and Colemak side without changing language:
    /// VTX Telex ⇄ VTX Colemak while typing Vietnamese, ABC ⇄ the Colemak mode's layout
    /// (DH-Việt) while typing English.
    static func toggleLayout() {
        StickyInputSource.shared.noteUserModifierChord()
        let target: String
        if TelexInputController.isVietTelexSelected() {
            target = current == .telex ? InputMode.altLayout.rawValue : InputMode.telex.rawValue
        } else {
            let colemak = InputMode.altLayout.pinnedLayoutID
            let here = SwitchHotkey.currentInputSourceID()
            target = (here == colemak || colemak.isEmpty) ? SwitchHotkey.fallbackOtherID : colemak
        }
        let ok = SwitchHotkey.selectInputSource(id: target)
        DebugLog.log("layout-toggle → \(target) \(ok ? "ok" : "FAILED")")
    }
}

/// Set while Settings › Shortcuts is recording a key, so the tap lets the key reach
/// the recorder instead of firing the binding it is replacing. Written on main, read
/// on the tap thread.
enum HotkeyRecorderState {
    private static let lock = NSLock()
    private static var _recording = false
    static var isRecording: Bool {
        get { lock.withLock { _recording } }
        set { lock.withLock { _recording = newValue } }
    }
}
