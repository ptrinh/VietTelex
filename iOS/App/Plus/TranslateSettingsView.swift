// Dịch trên máy (Plus) — chọn ngôn ngữ đích + tải gói dịch Apple cho cặp Việt ↔ đích.
// Bàn phím không tải gói được (TranslationSession(installedSource:) không xin tải) nên
// việc tải nằm ở app: .translationTask → prepareTranslation() để hệ thống hỏi người dùng.
// Lối vào: màn Plus (dòng "Dịch trên máy") và viettelex://dich từ chip báo thiếu gói.
import SwiftUI
#if canImport(Translation)
import Translation
#endif

@available(iOS 26.0, *)
struct TranslateSettingsView: View {
    @AppStorage(TranslatePrefs.targetKey, store: UserDefaults(suiteName: PlusConfig.appGroup))
    private var storedTarget = TranslatePrefs.defaultTarget
    @AppStorage(TranslatePrefs.aiKey, store: UserDefaults(suiteName: PlusConfig.appGroup))
    private var useAI = false
    @State private var aiAvailable = false
    @State private var languages: [String] = []
    @AppStorage(TranslatePrefs.extraKey, store: UserDefaults(suiteName: PlusConfig.appGroup))
    private var storedExtras = "[]"
    /// Trạng thái gói dịch theo ngôn ngữ (thiếu = đang kiểm).
    @State private var statuses: [String: LanguageAvailability.Status] = [:]
    @State private var downloadingLang: String?
    @State private var config: TranslationSession.Configuration?
    @State private var downloading = false
    @State private var failed = false

    private var target: String { TranslatePrefs.normalized(storedTarget) }
    private var extras: [String] {
        TranslatePrefs.extras(StringListPref.decode(storedExtras, maxItems: 16, maxLength: 12), main: target)
    }
    private func toggleExtra(_ id: String) {
        var v = extras
        if let i = v.firstIndex(of: id) { v.remove(at: i) } else if v.count < TranslatePrefs.maxExtras { v.append(id) }
        storedExtras = StringListPref.encode(v, maxItems: TranslatePrefs.maxExtras, maxLength: 12)
    }

    var body: some View {
        List {
            Section {
                Picker(L("Dịch sang"), selection: $storedTarget) {
                    ForEach(languages, id: \.self) { id in
                        Text(TranslatePrefs.displayName(id)).tag(id)
                    }
                }
                .pickerStyle(.navigationLink)
            } footer: {
                Text(L("Chip “Dịch ↔ …” dịch chữ sang ngôn ngữ này; chữ vốn đã là ngôn ngữ này thì dịch về tiếng Việt."))
            }

            Section {
                NavigationLink {
                    List(languages.filter { $0 != target }, id: \.self) { id in
                        Button { toggleExtra(id) } label: {
                            HStack {
                                Text(TranslatePrefs.displayName(id)).foregroundStyle(.primary)
                                Spacer()
                                if extras.contains(id) { Image(systemName: "checkmark").foregroundStyle(.tint) }
                            }
                        }
                        .disabled(!extras.contains(id) && extras.count >= TranslatePrefs.maxExtras)
                    }
                    .navigationTitle(L("Ngôn ngữ chọn nhanh"))
                } label: {
                    LabeledContent(L("Ngôn ngữ chọn nhanh"),
                                   value: extras.isEmpty ? L("Không")
                                       : extras.map { TranslatePrefs.displayName($0) }.joined(separator: ", "))
                }
            } footer: {
                Text(L("Mỗi ngôn ngữ thêm một chip Dịch trong Công cụ trên bàn phím (tối đa %@).", TranslatePrefs.maxExtras))
            }

            Section {
                ForEach([target] + extras, id: \.self) { lang in
                    HStack {
                        Text(L("Tiếng Việt ↔ %@", TranslatePrefs.displayName(lang)))
                        Spacer()
                        statusLabel(statuses[lang])
                    }
                    if statuses[lang] == .supported {
                        Button {
                            failed = false
                            downloading = true
                            downloadingLang = lang
                            if config == nil {
                                config = .init(source: Locale.Language(identifier: TranslatePrefs.vietnamese),
                                               target: Locale.Language(identifier: lang))
                            } else {
                                config?.source = Locale.Language(identifier: TranslatePrefs.vietnamese)
                                config?.target = Locale.Language(identifier: lang)
                                config?.invalidate()
                            }
                        } label: {
                            HStack {
                                Text(L("Tải gói dịch"))
                                if downloading, downloadingLang == lang { Spacer(); ProgressView() }
                            }
                        }
                        .disabled(downloading)
                    }
                }
                if failed {
                    Text(L("Chưa tải được gói dịch — thử lại sau.")).font(.footnote).foregroundStyle(.red)
                }
            } header: { Text(L("Gói dịch")) } footer: {
                Text(L("Gói dịch của Apple tải một lần, sau đó dịch hoàn toàn trên máy — chữ bạn gõ không gửi đi đâu. Xoá gói: Cài đặt → Ứng dụng → Dịch thuật."))
            }

            // Chỉ hiện khi máy có Apple Intelligence dùng được (hoặc đã bật trước đó — để tắt được).
            if aiAvailable || useAI {
                Section {
                    Toggle(L("Dịch bằng Apple Intelligence (thử nghiệm)"), isOn: $useAI)
                } footer: {
                    Text(L("Dịch tự nhiên hơn, hiểu ngữ cảnh và thành ngữ nhưng chậm hơn; lỗi hoặc quá lâu thì dùng Apple Translation. Vẫn chạy hoàn toàn trên máy."))
                }
            }
        }
        .navigationTitle(L("Dịch trên máy"))
        .task {
            let ids = await LanguageAvailability().supportedLanguages.map(\.minimalIdentifier)
            languages = TranslatePrefs.pickerTargets((ids.isEmpty ? TranslatePrefs.knownTargets : ids) + [target])
            aiAvailable = AIAvailability.isAvailable
            await refresh()
        }
        .onChange(of: storedTarget) {
            Task { await refresh() }
        }
        .onChange(of: storedExtras) {
            Task { await refresh() }
        }
        .translationTask(config) { session in
            var ok = true
            do { try await session.prepareTranslation() } catch { ok = false }
            await MainActor.run {
                downloading = false
                failed = !ok
            }
            await refresh()
        }
    }

    @ViewBuilder private func statusLabel(_ status: LanguageAvailability.Status?) -> some View {
        switch status {
        case .installed:
            Label(L("Đã tải"), systemImage: "checkmark.circle.fill")
                .labelStyle(.titleAndIcon).foregroundStyle(.green)
        case .supported:
            Text(L("Chưa tải")).foregroundStyle(.secondary)
        case .unsupported:
            Text(L("Máy không hỗ trợ")).foregroundStyle(.secondary)
        default:
            ProgressView()
        }
    }

    @MainActor private func refresh() async {
        var out: [String: LanguageAvailability.Status] = [:]
        for lang in [target] + extras {
            out[lang] = await LanguageAvailability().status(from: Locale.Language(identifier: TranslatePrefs.vietnamese),
                                                            to: Locale.Language(identifier: lang))
        }
        statuses = out
    }
}
