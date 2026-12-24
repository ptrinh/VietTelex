// Prewarm.swift
// Nạp sẵn lúc khởi động những bảng mà nếu không thì phím đầu tiên phải tự dựng.
//
// Engine (TelexCore) giữ các bảng luật của nó trong `static let` — Swift chỉ dựng lần
// đầu có người đọc: trie âm đầu/vần, bảng tách dấu, các tập từ tiếng Anh theo ngữ cảnh,
// bảng tần suất… Process bộ gõ được macOS mở đúng lúc người dùng chọn VietTelex, tức
// ngay trước khi họ gõ, nên các bảng đó trước đây được dựng TRÊN ĐƯỜNG PHÍM.
//
// Đo 24/12/2026 (M-series, engine -O, process mới; số nhỏ = máy rảnh, số lớn = máy bận):
//   phím đầu tiên            ≈ 200–270 µs   (sau khi ấm: 0,1–0,4 µs)
//   ranh giới từ đầu tiên    ≈ 210–220 µs
//   ranh giới từ thứ hai     ≈ 110–120 µs
//   cả câu thử 49 phím       ≈ 600–720 µs lần đầu, ≈ 18 µs khi ấm
// Tức 0,2–0,7 ms dồn vào bốn từ đầu sau mỗi lần khởi động. Nhỏ so với một vòng XPC của
// IMK (~2 ms/phím), nhưng với kênh tap nó nằm trong callback của event tap — nơi macOS
// tính giờ. Nạp sẵn (cả lượt ≈ 0,2 ms ở luồng nền) đưa phần đó ra khỏi đường phím: sau
// đó phím thật đầu tiên đo được 0,1–0,4 µs.
//
// AN TOÀN:
//   • Engine nạp sẵn là một `TelexEngine` RIÊNG, bỏ đi khi xong. Engine là struct, không
//     có trạng thái toàn cục thay đổi được (mọi `static` trong TelexCore là `let`), nên
//     engine của controller và của tap không hề biết tới lần chạy này — gõ ra y như cũ
//     (PrewarmTests khoá điều đó).
//   • `static let` khởi tạo qua swift_once: phím thật tới giữa chừng chỉ chờ đúng phần
//     còn lại của bảng đang dựng, không bao giờ dựng hai lần, không bao giờ thấy bảng dở.
//   • Không đọc màn hình, không gọi Trợ năng/TCC, không đụng UserDefaults.
//   • Không chạy trong test host (main.swift) — test tự gọi khi cần.

import Foundation
import TelexCore

enum Prewarm {
    /// Các câu chạy qua engine. Chọn để đi qua mọi nhánh có bảng riêng: từ có dấu + mũ,
    /// đ, ươ; từ tiếng Anh bị khôi phục; từ trùng Anh–Việt sau một từ tiếng Anh; viết
    /// tắt/teencode; ngoặc ơ ư; xoá lùi giữa từ. KHÔNG phải chữ của người dùng.
    static let telexSample = "vieetj nam ddaats nuwowcs the windows pass his tooi wa dz th[ t] google list"
    static let vniSample = "vie65t nam d9a61t nu7o71c the windows to6i"

    /// Một lần chạy đầy đủ. Thuần với phần còn lại của app: chỉ đọc các bảng tĩnh.
    /// Trả về số phím đã chạy (test dùng để biết nó thật sự chạy hết).
    @discardableResult
    static func run() -> Int {
        AppState.prewarmRules()
        var keys = 0
        // Hai bộ cờ: mặc định của app, rồi bật hết — mỗi cờ mở một nhóm bảng riêng
        // (teencode, tần suất, sửa ngược…), và người dùng có thể bật bất kỳ cờ nào.
        var allOn = AppState.EngineFlags()
        allOn.freeMarking = true; allOn.modernTone = true; allOn.liveSpellCheck = true
        allOn.quickTelex = true; allOn.consonantShorthand = true; allOn.bracketVowels = true
        allOn.contextualEnglish = true; allOn.retroactiveEnglish = true
        allOn.englishByFrequency = true; allOn.teencode = true; allOn.autoCircumflex = true
        allOn.autoRestore = true
        var vni = AppState.EngineFlags()
        vni.vniMode = true
        for (flags, sample) in [(AppState.EngineFlags(), telexSample), (allOn, telexSample), (vni, vniSample)] {
            keys += typeSample(sample, flags: flags)
        }
        return keys
    }

    /// Gõ `sample` qua một engine mới với `flags`: chữ → feed, dấu cách → chốt từ như
    /// đường phím thật (commitText + báo ký tự ranh giới), cuối cùng xoá lùi một từ.
    private static func typeSample(_ sample: String, flags: AppState.EngineFlags) -> Int {
        var engine = TelexEngine()
        engine.apply(flags)
        var keys = 0
        for ch in sample {
            keys += 1
            if ch == " " {
                _ = engine.commitText(autoRestore: flags.autoRestore, boundary: " ")
                engine.noteBoundaryCharacter(" ")
                _ = engine.takeRetroCorrection()
                _ = engine.takeRestoreUndo()
            } else {
                _ = engine.feed(ch)
                _ = engine.composed
            }
        }
        while !engine.isEmpty {
            keys += 1
            _ = engine.backspace()
        }
        _ = engine.commitText(autoRestore: flags.autoRestore, boundary: "\n")
        return keys
    }

    /// Chạy nền một lần lúc khởi động. `.userInitiated`: kịp xong trước phím đầu tiên
    /// (việc cần làm cỡ một mili-giây) mà không chiếm luồng chính đang dựng IMKServer.
    static func schedule() {
        DispatchQueue.global(qos: .userInitiated).async { _ = run() }
    }
}
