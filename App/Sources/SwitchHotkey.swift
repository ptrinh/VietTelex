// SwitchHotkey.swift
// Phím tắt CHỈ-GỒM-MODIFIER (⌃⇧ / ⌥⇧ / ⌘⇧) để chuyển VietTelex ↔ input source
// trước đó — thứ Keyboard Shortcuts của macOS không cho gán (bắt buộc kèm một
// phím thường; field request issue #54, 15/08/2026). EXPERIMENTAL, default OFF.
//
// Vì sao làm được: CGEventTap của mình là tap TOÀN PHIÊN — thấy mọi phím kể cả
// khi VietTelex không phải source đang chọn, nên hotkey sống cả hai chiều.
// Chuyển source qua TISSelectInputSource (cùng máy móc SecureInputMonitor/
// StickyInputSource đã dùng). Cần quyền Trợ năng: không có tap = hotkey chết im
// (UI có ghi chú).
//
// Nhận diện "chord sạch": nhấn ĐÚNG bộ modifier → thả ra, KHÔNG gõ phím thường
// và không click chuột ở giữa. Điều kiện đó tránh ăn nhầm khi user giữ ⌃⇧ để
// chọn text hay bấm shortcut khác:
//   ⌃⇧ rồi thả          → chuyển
//   ⌃⇧ + C              → keyDown disarm, không chuyển (đó là một shortcut)
//   ⌃⇧ thêm ⌘ rồi thả   → thành chord khác, disarm, không chuyển
//   ⌃⇧ + click          → mouse disarm, không chuyển

import AppKit
import Carbon.HIToolbox

/// Máy trạng thái thuần, TAP-THREAD confined (không lock — mọi note đến từ đúng
/// một thread của tap). armed khi mask hiện tại == target; fire khi từ armed nhả
/// XUỐNG (subset thật sự của target); mọi thứ khác disarm.
struct ModifierChordRecognizer {
    private var armed = false
    /// Lượt bấm này đã "bẩn": có thêm modifier ngoài chord hoặc có phím thường / click chen
    /// giữa. Giữ tới khi NHẢ SẠCH mọi modifier — không được armed lại khi đường nhả đi ngang
    /// qua đúng tổ hợp (#114: ⌃⇧⌘4 chụp màn hình, nhả ⌘ trước còn ⌃⇧ ⇒ từng bị chuyển bộ gõ).
    private var spoiled = false
    /// Bốn modifier tham gia so khớp — các bit device-dependent/caps-lock bị lọc.
    static let relevant: CGEventFlags = [.maskControl, .maskShift, .maskAlternate, .maskCommand]

    /// Gọi cho mỗi flagsChanged. Trả về true đúng một lần khi chord hoàn tất.
    mutating func note(flags: CGEventFlags, target: CGEventFlags) -> Bool {
        let held = flags.intersection(Self.relevant)
        if held.isEmpty { defer { armed = false; spoiled = false }; return armed && !spoiled }
        if !held.subtracting(target).isEmpty { armed = false; spoiled = true; return false }
        if held == target { if !spoiled { armed = true }; return false }
        // Nhả bớt (held ⊂ target) từ trạng thái armed = chord xong.
        defer { armed = false }
        return armed && !spoiled
    }

    /// Phím thường / click chuột giữa lúc GIỮ modifier → không phải toggle (bẩn tới khi nhả
    /// sạch modifier). Không giữ modifier nào (gõ chữ, click bình thường) thì KHÔNG làm bẩn —
    /// #116: bản 1.8.11 làm bẩn cả khi gõ chữ thường ⇒ lượt ⌃⇧ đầu sau khi gõ/click bị nuốt.
    mutating func disarm(flags: CGEventFlags) {
        armed = false
        if !flags.intersection(Self.relevant).isEmpty { spoiled = true }
    }
}

enum SwitchHotkey {
    /// Giá trị lưu trong settings → bộ modifier tương ứng. nil = tắt (default) hoặc
    /// giá trị rác từ bản cũ/settings hỏng — coi như tắt, không crash.
    static func targetFlags(for choice: String) -> CGEventFlags? {
        switch choice {
        case "ctrl-shift": return [.maskControl, .maskShift]
        case "opt-shift":  return [.maskAlternate, .maskShift]
        case "cmd-shift":  return [.maskCommand, .maskShift]
        default:
            // "mods:<raw>": a modifier-only chord recorded in VTX's Settings (two or more
            // of ⌃⌥⇧⌘). One modifier alone would fire on every ordinary ⇧ tap.
            guard choice.hasPrefix("mods:"), let raw = UInt64(choice.dropFirst(5)) else { return nil }
            let flags = CGEventFlags(rawValue: raw).intersection(ModifierChordRecognizer.relevant)
            return flags.rawValue.nonzeroBitCount >= 2 ? flags : nil
        }
    }

    /// Source non-VietTelex gần nhất (đích của chiều VietTelex → khác). MAIN-thread
    /// confined: ghi từ observer TIS trong main.swift, đọc từ toggle() (cũng main).
    private(set) static var lastOtherSourceID: String?

    /// Gọi từ observer kTISNotifySelectedKeyboardInputSourceChanged (main thread).
    /// Chỉ nhớ bộ gõ Latinh (ASCII-capable: ABC, US, Unicode Hex…): user trộn tiếng
    /// Trung/Nhật/Hàn thì hotkey vẫn cycle Việt ↔ Anh, không kẹt ở bộ gõ CJK (#103).
    static func noteSelection(isVietTelex: Bool, currentID: String?, latin: Bool = true) {
        if !isVietTelex, latin, let currentID { lastOtherSourceID = currentID }
    }

    /// Source đang chọn gõ được ASCII (bộ Latinh) — false với Pinyin/Kana/2-Set Korean.
    static func currentInputSourceIsLatin() -> Bool {
        guard let src = TISCopyCurrentKeyboardInputSource()?.takeRetainedValue(),
              let ptr = TISGetInputSourceProperty(src, kTISPropertyInputSourceIsASCIICapable)
        else { return true }
        return CFBooleanGetValue(Unmanaged<CFBoolean>.fromOpaque(ptr).takeUnretainedValue())
    }

    /// ABC làm đích dự phòng khi chưa từng thấy source khác (máy chỉ dùng VietTelex
    /// từ lúc login): input source phổ quát nhất, có mặt trên mọi máy.
    static let fallbackOtherID = "com.apple.keylayout.ABC"

    /// MAIN thread only (TIS không an toàn ngoài main — ràng buộc đã ghi ở self-heal
    /// của tap). Đổi chiều theo trạng thái hiện tại.
    static func toggle() {
        // Hotkey modifier-only KHÔNG có keyDown nào nên StickyInputSource sẽ không
        // thấy "gesture chủ động" và giành ngược lại ngay sau khi mình chuyển —
        // stamp thủ công trước khi đổi source.
        StickyInputSource.shared.noteUserModifierChord()
        let ok: Bool
        let direction: String
        if TelexInputController.isVietTelexSelected() {
            let dest = lastOtherSourceID ?? fallbackOtherID
            ok = selectInputSource(id: dest)
            direction = "→ \(dest)"
        } else {
            ok = SecureInputMonitor.reselectVietTelex()
            direction = "→ VietTelex"
        }
        DebugLog.log("switch-hotkey: toggle \(direction) \(ok ? "ok" : "FAILED")")
        if !ok {
            Signposts.log.notice("switch-hotkey toggle FAILED \(direction, privacy: .public)")
        }
    }

    // MARK: - ⌃1…⌃4: chọn THẲNG một input source

    /// ⌃+số chọn thẳng một input source, không qua HUD của ⌃Space (giữ lâu là HUD hiện
    /// và lựa chọn chỉ chốt khi nhả ⌃, nên thỉnh thoảng không chuyển). Keycode VẬT LÝ
    /// hàng số (ANSI), nên đúng phím dù đang ở bố cục nào.
    ///   ⌃1 ABC · ⌃2 bố cục của "VTX Colemak" (DH-Việt) để gõ tiếng Anh
    ///   ⌃3 VTX Telex · ⌃4 VTX Colemak
    static let directKeys: [Int64: Int] = [
        Int64(kVK_ANSI_1): 1, Int64(kVK_ANSI_2): 2, Int64(kVK_ANSI_3): 3, Int64(kVK_ANSI_4): 4,
    ]

    /// TAP THREAD, thuần: keyDown này có phải ⌃+số của bảng trên không. Chỉ ĐÚNG ⌃ —
    /// ⌃⇧2, ⌃⌥2, ⌘⌃2 là shortcut khác, để app nhận.
    static func directSlot(keycode: Int64, flags: CGEventFlags) -> Int? {
        guard flags.intersection(ModifierChordRecognizer.relevant) == .maskControl
        else { return nil }
        return directKeys[keycode]
    }

    /// MAIN thread: ô số → id input source. ⌃2 đọc bố cục mode hai lúc bấm, nên đổi bố
    /// cục trong Cài đặt thì ⌃2 đi theo luôn.
    static func directSourceID(slot: Int) -> String? {
        switch slot {
        case 1: return fallbackOtherID
        case 2: let id = InputMode.altLayout.pinnedLayoutID; return id.isEmpty ? nil : id
        case 3: return InputMode.telex.rawValue
        case 4: return InputMode.altLayout.rawValue
        default: return nil
        }
    }

    /// MAIN thread only. Nguồn chưa bật trong Input Sources → FAILED trong log, không
    /// tự bật lại.
    static func selectDirect(slot: Int) {
        // keyDown ⌃+số bị tap nuốt nên StickyInputSource không thấy gesture — stamp tay
        // để nó không giành ngược lại ngay sau khi mình chuyển.
        StickyInputSource.shared.noteUserModifierChord()
        guard let id = directSourceID(slot: slot) else {
            DebugLog.log("switch-hotkey: direct ⌃\(slot) → no source configured")
            return
        }
        let ok = selectInputSource(id: id)
        DebugLog.log("switch-hotkey: direct ⌃\(slot) → \(id) \(ok ? "ok" : "FAILED")")
        if !ok {
            Signposts.log.notice("switch-hotkey direct FAILED \(id, privacy: .public)")
        }
    }

    /// Chọn input source theo đúng kTISPropertyInputSourceID. Chỉ nguồn đang enabled
    /// (danh sách mặc định của TISCreateInputSourceList) — không tự bật nguồn user đã gỡ.
    static func selectInputSource(id: String) -> Bool {
        guard let list = TISCreateInputSourceList(nil, false)?
            .takeRetainedValue() as? [TISInputSource] else { return false }
        for source in list {
            guard let ptr = TISGetInputSourceProperty(source, kTISPropertyInputSourceID)
            else { continue }
            if Unmanaged<CFString>.fromOpaque(ptr).takeUnretainedValue() as String == id {
                return TISSelectInputSource(source) == noErr
            }
        }
        return false
    }

    /// ID của source đang chọn — cho observer trong main.swift ghi lastOtherSourceID.
    static func currentInputSourceID() -> String? {
        guard let src = TISCopyCurrentKeyboardInputSource()?.takeRetainedValue(),
              let ptr = TISGetInputSourceProperty(src, kTISPropertyInputSourceID) else { return nil }
        return Unmanaged<CFString>.fromOpaque(ptr).takeUnretainedValue() as String
    }
}
