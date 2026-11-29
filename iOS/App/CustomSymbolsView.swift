// "Ký tự của tôi": emoji / ký tự đặc biệt / đoạn ngắn người dùng tự thêm — hiện thành nhóm
// đầu của tab ký tự đặc biệt trong bảng emoji (Keyboard/EmojiPlane.kaomojiGroups).
// Lưu: Shared/StringListPref.swift (CustomSymbols). Song sinh Android.
import SwiftUI

/// Dòng mở trang quản lý, đặt cạnh "Nút emoji".
struct CustomSymbolsRow: View {
    @AppStorage(CustomSymbols.key, store: UserDefaults(suiteName: AppFlavor.appGroup)) private var stored = "[]"

    var body: some View {
        let n = StringListPref.decode(stored, maxItems: CustomSymbols.maxItems, maxLength: CustomSymbols.maxLength).count
        NavigationLink { CustomSymbolsView() } label: {
            HStack {
                settingTitle(L("Ký tự của tôi"), L(SettingCaption.customSymbols))
                Spacer()
                Text(n == 0 ? L("Trống") : L("%@ mục", n)).foregroundStyle(.secondary)
            }
        }
    }
}

struct CustomSymbolsView: View {
    @AppStorage(CustomSymbols.key, store: UserDefaults(suiteName: AppFlavor.appGroup)) private var stored = "[]"
    @State private var draft = ""
    @State private var rejected = false

    private var items: [String] {
        StringListPref.decode(stored, maxItems: CustomSymbols.maxItems, maxLength: CustomSymbols.maxLength)
    }
    private func save(_ v: [String]) {
        stored = StringListPref.encode(v, maxItems: CustomSymbols.maxItems, maxLength: CustomSymbols.maxLength)
    }

    private func add() {
        guard let next = CustomSymbols.adding(draft, to: items) else {
            rejected = !draft.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
            return
        }
        save(next)
        draft = ""
        rejected = false
    }

    var body: some View {
        List {
            Section {
                HStack {
                    TextField(L("Dán emoji hoặc ký tự"), text: $draft)
                        .textInputAutocapitalization(.never)
                        .autocorrectionDisabled()
                        .onSubmit(add)
                    Button(L("Thêm"), action: add)
                        .disabled(draft.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)
                }
                if rejected {
                    Text(L("Không thêm được: đã có, dài quá %@ ký tự hoặc danh sách đã đầy.", CustomSymbols.maxLength))
                        .font(.footnote).foregroundStyle(.red)
                }
            } footer: {
                Text(L(SettingCaption.customSymbols))
            }
            Section {
                if items.isEmpty {
                    Text(L("Chưa có mục nào — dán emoji hoặc ký tự rồi bấm Thêm."))
                        .foregroundStyle(.secondary)
                }
                ForEach(items, id: \.self) { Text($0) }
                    .onDelete { idx in var v = items; v.remove(atOffsets: idx); save(v) }
                    .onMove { from, to in var v = items; v.move(fromOffsets: from, toOffset: to); save(v) }
            }
        }
        .navigationTitle(L("Ký tự của tôi"))
        .toolbar { if !items.isEmpty { EditButton() } }
    }
}
