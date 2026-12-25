// TypingScriptFile.swift — kịch bản "gõ như người thật" ghi ra file cho phiên gõ C++ phát lại
// (windows/ime/tests/person_typing_tests.cpp): cùng phím, cùng kết quả mong đợi, không cần viết lại
// người gõ. Mỗi dòng: cấu hình ⇥ teencode (0/1) ⇥ phím ⇥ văn bản cuối (xuống dòng ghi là {enter}).

import Foundation
import TelexCore

public enum TypingScriptFile {
    public struct Row {
        public let config: String, teencode: Bool, events: [TypingEvent], expected: String
    }

    public static let configs = SimConfig.all + [.vni]
    public static let url = MixedCorpus.defaultURL.deletingLastPathComponent()
        .appendingPathComponent("typing-scripts.tsv")

    public static func make(_ corpus: [MixedSentence]) -> String {
        var out = "# Sinh bởi: swift run -c release mixed-eval --write-typing-scripts (docs/REGRESSION.md)\n"
        for (n, cfg) in configs.enumerated() {
            for (i, s) in corpus.enumerated() where i % 36 == n {
                let e = PersonTypist.script(s, cfg, seed: 1).events
                let row = Row(config: cfg.name, teencode: s.category == "teen", events: e, expected: "")
                out += [cfg.name, row.teencode ? "1" : "0", TypingEvent.text(e), result(row) ?? ""].joined(separator: "\t") + "\n"
            }
        }
        return out
    }

    public static func read(_ text: String) -> [Row]? {
        var rows: [Row] = []
        for line in text.split(separator: "\n") where !line.hasPrefix("#") {
            let f = line.split(separator: "\t", omittingEmptySubsequences: false).map(String.init)
            guard f.count == 4, let e = TypingEvent.parse(f[2]) else { return nil }
            rows.append(Row(config: f[0], teencode: f[1] == "1", events: e, expected: f[3]))
        }
        return rows
    }

    /// Văn bản cuối theo engine hiện tại; nil = không có cấu hình đó.
    public static func result(_ r: Row) -> String? {
        guard let cfg = configs.first(where: { $0.name == r.config }) else { return nil }
        var f = TypingField(cfg, category: r.teencode ? "teen" : "")
        f.apply(r.events)
        return f.string.replacingOccurrences(of: "\n", with: "{enter}")
    }
}
