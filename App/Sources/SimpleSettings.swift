// SimpleSettings.swift
// VTX's Settings window: a System Settings-style sidebar with three panes (Gõ phím,
// Phím tắt, Gợi ý) instead of VietTelex's five tabs. It binds to the same
// SettingsModel, so every switch writes the same AppState key as the full UI did;
// options that are no longer shown keep their defaults (VTXDefaults pins the few VTX
// turned off). Kept in its own file so pulling upstream VietTelex only ever touches the
// one line in SettingsWindow that picks the root view.
//
// Copy is Vietnamese literals: VTX is a Vietnamese-only fork, the window does not need
// the en/vi string tables.

import AppKit
import Carbon.HIToolbox
import SwiftUI

enum SimplePane: String, CaseIterable, Identifiable {
    case typing, shortcuts, hints
    var id: String { rawValue }

    var title: String {
        switch self {
        case .typing: return "Gõ phím"
        case .shortcuts: return "Phím tắt"
        case .hints: return "Gợi ý"
        }
    }

    var icon: String {
        switch self {
        case .typing: return "keyboard"
        case .shortcuts: return "command"
        case .hints: return "lightbulb"
        }
    }
}

struct SimpleSettingsView: View {
    @EnvironmentObject var model: SettingsModel
    @State private var pane: SimplePane = .typing
    @State private var showUpdates = false

    var body: some View {
        HStack(spacing: 0) {
            sidebar
            Divider()
            VStack(spacing: 0) {
                Text(pane.title).font(.headline)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(.horizontal, 20).padding(.vertical, 12)
                Divider()
                Group {
                    switch pane {
                    case .typing: TypingPane()
                    case .shortcuts: ShortcutsPane()
                    case .hints: HintsPane()
                    }
                }
                .frame(maxWidth: .infinity, maxHeight: .infinity)
            }
        }
        .frame(minWidth: 640, minHeight: 440)
    }

    private var sidebar: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack(spacing: 10) {
                Image(nsImage: NSApp.applicationIconImage ?? NSImage())
                    .resizable().frame(width: 36, height: 36)
                VStack(alignment: .leading, spacing: 1) {
                    Text(verbatim: "VTX").font(.system(size: 14, weight: .bold))
                    Text(verbatim: Self.versionLine).font(.caption).foregroundStyle(.secondary)
                }
            }
            .padding(.horizontal, 6).padding(.bottom, 12)
            ForEach(SimplePane.allCases) { p in
                Button { pane = p } label: {
                    Label(p.title, systemImage: p.icon)
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .padding(.vertical, 6).padding(.horizontal, 10)
                        .background(RoundedRectangle(cornerRadius: 7, style: .continuous)
                            .fill(pane == p ? Color.accentColor : Color.clear))
                        .foregroundStyle(pane == p ? Color.white : Color.primary)
                        .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .accessibilityAddTraits(pane == p ? [.isSelected] : [])
            }
            Spacer()
            Button("Kiểm tra cập nhật") { showUpdates = true }
                .buttonStyle(.link).font(.caption).padding(.horizontal, 8)
                .popover(isPresented: $showUpdates, arrowEdge: .trailing) {
                    Form { UpdateSection() }.formStyle(.grouped)
                        .frame(width: 380, height: 260)
                        .environmentObject(model)
                }
        }
        .padding(12)
        .frame(width: 196)
        .frame(maxHeight: .infinity, alignment: .top)
        .background(Color(nsColor: .underPageBackgroundColor).opacity(0.5))
    }

    static var versionLine: String {
        let v = Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "?"
        return "\(v) · Telex"
    }
}

// MARK: - Gõ phím

private struct TypingPane: View {
    @EnvironmentObject var model: SettingsModel

    var body: some View {
        Form {
            if !model.accessibilityTrusted {
                Section {
                    Text("⚠️ Chưa có quyền Trợ năng: chữ sẽ bị gạch chân khi gõ")
                        .foregroundStyle(.red)
                    Button {
                        SettingsModel.openAccessibilitySettings()
                    } label: {
                        Label("Mở cài đặt Trợ năng", systemImage: "accessibility")
                    }
                    .prominentGlass()
                    Text("Tích VTX trong Quyền riêng tư & Bảo mật → Trợ năng. Phím tắt cũng cần quyền này.")
                        .font(.caption).foregroundStyle(.secondary)
                }
            }
            if !model.conflictingTools.isEmpty {
                let names = model.conflictingTools.joined(separator: ", ")
                Section {
                    Text("⚠️ Bộ gõ khác đang chạy: \(names)").foregroundStyle(.orange)
                    Button { model.quitConflictingTools() } label: {
                        Label("Thoát \(names)", systemImage: "xmark.circle")
                    }
                }
            }
            Section("Nguồn nhập") {
                layoutPicker(badge: "VI", title: "VTX Telex", selection: $model.keyboardLayoutID)
                layoutPicker(badge: "CM", title: "VTX Colemak", selection: $model.altKeyboardLayoutID)
            }
            Section("Cách gõ Telex") {
                Toggle(isOn: $model.modernOrthography) {
                    SettingRowLabel(title: "Bỏ dấu kiểu mới", caption: "hoà, thuý thay cho hòa, thúy")
                }
                Toggle(isOn: $model.autoRestore) {
                    SettingRowLabel(title: "Tự trả lại từ tiếng Anh", caption: "Gõ “class” không thành “clá”")
                }
            }
        }
        .formStyle(.grouped)
        .onAppear { model.refreshAccessibilityStatus(); model.refreshConflicts() }
        .onReceive(NotificationCenter.default.publisher(for: NSWindow.didBecomeKeyNotification)) { _ in
            model.refreshAccessibilityStatus(); model.refreshConflicts()
        }
        .onReceive(DistributedNotificationCenter.default()
            .publisher(for: Notification.Name("com.apple.accessibility.api"))
            .receive(on: DispatchQueue.main)) { _ in model.accessibilityMayHaveChanged() }
        .onReceive(NotificationCenter.default.publisher(for: .telexTrustStateChanged)) { _ in
            model.refreshAccessibilityStatus()
        }
    }

    private func layoutPicker(badge: String, title: String, selection: Binding<String>) -> some View {
        Picker(selection: selection) {
            Text("Theo nguồn nhập trước đó").tag(KeyboardLayoutOverride.systemDefault)
            Divider()
            ForEach(model.keyboardLayouts) { layout in
                Text(layout.name).tag(layout.id)
            }
        } label: {
            HStack(spacing: 10) {
                SourceBadge(text: badge)
                Text(verbatim: title)
            }
        }
    }
}

/// The filled VI / CM box used in lists — same look as MenuIconList.pdf.
struct SourceBadge: View {
    let text: String
    var body: some View {
        Text(verbatim: text)
            .font(.system(size: 9, weight: .heavy, design: .rounded))
            .foregroundStyle(Color(nsColor: .windowBackgroundColor))
            .frame(width: 26, height: 18)
            .background(RoundedRectangle(cornerRadius: 4, style: .continuous).fill(Color.primary))
            .accessibilityHidden(true)
    }
}

// MARK: - Phím tắt

private struct ShortcutsPane: View {
    @EnvironmentObject var model: SettingsModel
    @State private var notice: String?
    /// Bumped after every change so the rows re-read HotkeyBindings.
    @State private var revision = 0

    private static let slots: [(HotkeyAction, String, String)] = [
        (.slot1, "Tiếng Anh", "QWERTY (ABC)"),
        (.slot2, "Tiếng Anh", "bố cục của VTX Colemak"),
        (.slot3, "VTX Telex", "gõ Việt"),
        (.slot4, "VTX Colemak", "gõ Việt"),
    ]

    var body: some View {
        Form {
            Section("Chọn thẳng nguồn nhập") {
                ForEach(Self.slots, id: \.0) { action, name, detail in
                    row(name: name, detail: detail, action: action)
                }
            }
            Section {
                row(name: "QWERTY ⇄ Colemak", detail: "Giữ nguyên Việt hay Anh, chỉ đổi bố cục", action: .layoutToggle)
                HStack {
                    SettingRowLabel(title: "Việt ⇄ Anh",
                                    caption: "Nhấn rồi thả, chỉ gồm phím bổ trợ (⌃⇧, ⌘⇧…)")
                    Spacer()
                    HotkeyRecorder(text: chordText, allowKey: false) { rec in
                        switch rec {
                        case .chord(let flags):
                            if let other = HotkeyBindings.action(chord: flags) {
                                HotkeyBindings.set(nil, for: other)
                                notice = "\(KeyCombo.chord(flags).display) đã chuyển từ “\(Self.title(of: other))” sang Việt ⇄ Anh."
                            } else { notice = nil }
                            model.switchHotkey = "mods:\(flags.rawValue)"
                        case .cleared: model.switchHotkey = "off"
                        case .key: break
                        }
                        revision += 1
                    }
                }
            } header: {
                Text("Đảo nhanh")
            } footer: {
                VStack(alignment: .leading, spacing: 6) {
                    if let notice { Text(notice).foregroundStyle(.orange) }
                    HStack {
                        Text("Bấm vào ô rồi nhấn tổ hợp mới, hoặc giữ hai phím bổ trợ (⌃⇧) rồi thả. Esc để huỷ, ⌫ để bỏ phím.")
                        Spacer()
                        Button("Đặt lại mặc định") {
                            HotkeyBindings.resetAll()
                            model.switchHotkey = "ctrl-shift"
                            notice = nil; revision += 1
                        }
                    }
                }
                .font(.caption).foregroundStyle(.secondary)
            }
        }
        .formStyle(.grouped)
        .id(revision)
    }

    private var chordText: String {
        guard let flags = SwitchHotkey.targetFlags(for: model.switchHotkey) else { return "" }
        return KeyCombo.symbols(flags).map(String.init).joined(separator: " ")
    }

    private func row(name: String, detail: String, action: HotkeyAction) -> some View {
        HStack {
            SettingRowLabel(title: name, caption: detail)
            Spacer()
            HotkeyRecorder(text: HotkeyBindings.combo(for: action)?.display ?? "", allowKey: true) { rec in
                switch rec {
                case .key(let combo): assign(combo, to: action)
                case .chord(let flags): assign(.chord(flags), to: action)
                case .cleared:
                    HotkeyBindings.set(nil, for: action); notice = nil
                }
                revision += 1
            }
        }
    }

    /// One combination, one job: taking a combination from another row (or from
    /// Việt ⇄ Anh) clears it there and says so.
    private func assign(_ combo: KeyCombo, to action: HotkeyAction) {
        if combo.isChord, SwitchHotkey.targetFlags(for: model.switchHotkey) == combo.modifiers {
            model.switchHotkey = "off"
            notice = "\(combo.display) đã chuyển từ “Việt ⇄ Anh” sang dòng này."
        } else {
            notice = nil
        }
        if let other = HotkeyBindings.set(combo, for: action) {
            notice = "\(combo.display) đã chuyển từ “\(Self.title(of: other))” sang dòng này."
        }
    }

    private static func title(of action: HotkeyAction) -> String {
        if action == .layoutToggle { return "QWERTY ⇄ Colemak" }
        let s = slots.first { $0.0 == action }
        return s.map { "\($0.1), \($0.2)" } ?? action.rawValue
    }
}

/// A key-capture button: click it, press a combination, it reports the result.
/// Esc cancels, ⌫ clears. Holding two or more modifiers and releasing them records a
/// chord (⌃⇧, ⌘⇧); with `allowKey`, a key pressed with at least one modifier records
/// that combination instead.
struct HotkeyRecorder: View {
    enum Result { case key(KeyCombo), chord(CGEventFlags), cleared }

    let text: String
    let allowKey: Bool
    let onRecord: (Result) -> Void

    @State private var recording = false
    @State private var held = ""
    @State private var monitor: Any?
    @State private var peak: CGEventFlags = []

    var body: some View {
        Button(action: toggle) {
            Text(verbatim: recording ? (held.isEmpty ? "Nhấn phím…" : held) : (text.isEmpty ? "Chưa đặt" : text))
                .font(.system(size: 12, weight: .semibold))
                .frame(minWidth: 76)
                .foregroundStyle(recording ? Color.accentColor : (text.isEmpty ? Color.secondary : Color.primary))
        }
        .buttonStyle(.bordered)
        .overlay(RoundedRectangle(cornerRadius: 6).stroke(Color.accentColor, lineWidth: recording ? 2 : 0))
        .accessibilityLabel(recording ? "Đang ghi phím" : "Phím tắt: \(text.isEmpty ? "chưa đặt" : text)")
        .onDisappear(perform: stop)
    }

    private func toggle() { recording ? stop() : start() }

    private func start() {
        recording = true; held = ""; peak = []
        HotkeyRecorderState.isRecording = true
        monitor = NSEvent.addLocalMonitorForEvents(matching: [.keyDown, .flagsChanged]) { event in
            handle(event)
            return nil
        }
    }

    private func stop() {
        if let monitor { NSEvent.removeMonitor(monitor) }
        monitor = nil; recording = false; held = ""; peak = []
        HotkeyRecorderState.isRecording = false
    }

    private func handle(_ event: NSEvent) {
        let flags = CGEventFlags(rawValue: UInt64(event.modifierFlags.rawValue))
            .intersection(ModifierChordRecognizer.relevant)
        if event.type == .flagsChanged {
            if flags.rawValue.nonzeroBitCount > peak.rawValue.nonzeroBitCount { peak = flags }
            // Released after holding two or more modifiers: that is the chord.
            if flags.isEmpty, peak.rawValue.nonzeroBitCount >= 2 {
                let chord = peak
                stop(); onRecord(.chord(chord)); return
            }
            if flags.isEmpty { peak = [] }
            held = KeyCombo.symbols(flags)
            return
        }
        switch Int(event.keyCode) {
        case kVK_Escape: stop(); return
        case kVK_Delete, kVK_ForwardDelete: stop(); onRecord(.cleared); return
        default: break
        }
        if !allowKey { held = "Chỉ phím bổ trợ"; peak = []; return }
        guard !flags.isEmpty else { held = "Cần ⌃ ⌥ ⇧ hoặc ⌘"; return }
        let label = KeyCombo.label(keyCode: Int(event.keyCode), characters: event.charactersIgnoringModifiers)
        let combo = KeyCombo(keyCode: Int64(event.keyCode), modifiers: flags, label: label)
        stop(); onRecord(.key(combo))
    }
}

// MARK: - Gợi ý

private struct HintsPane: View {
    @EnvironmentObject var model: SettingsModel

    var body: some View {
        Form {
            Section("Gợi ý cạnh con trỏ") {
                Toggle(isOn: $model.typoHints) {
                    SettingRowLabel(title: "Gợi ý sửa lỗi gõ", caption: "tpoi → tôi hiện dưới con trỏ, Tab chọn, Esc bỏ")
                }
                Toggle(isOn: $model.toneHints) {
                    SettingRowLabel(title: "Gợi ý thêm dấu", caption: "toi di hoc → tôi đi học, Tab chọn")
                }
                Toggle(isOn: $model.learnWords) {
                    SettingRowLabel(title: "Học từ bạn hay gõ", caption: "Chỉ lưu trên máy này")
                }
                Button("Xoá từ đã học…", action: confirmClear)
            }
        }
        .formStyle(.grouped)
    }

    private func confirmClear() {
        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = "Xoá từ đã học?"
        alert.informativeText = "Gợi ý sẽ quên mọi từ và cặp từ đã học từ những gì bạn gõ trên máy này. Không hoàn tác được."
        alert.addButton(withTitle: "Huỷ")
        alert.addButton(withTitle: "Xoá")
        guard alert.runModal() == .alertSecondButtonReturn else { return }
        LearnedWords.shared.clearAll()
    }
}
