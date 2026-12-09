// ProperNamesTests.swift — "Gợi ý tên riêng" (#191, ProperNames). Song sinh android ProperNamesTests.kt
// (cùng ca thuần); thêm luồng thật qua controller (công tắc, chạm tên thay cả "hồ chí").
import XCTest

final class ProperNamesTests: XCTestCase {

    private func names(_ typed: String, _ prev: String? = nil, _ prev2: String? = nil) -> [String] {
        ProperNames.lookup(typed, prev: prev, prev2: prev2).map(\.name)
    }

    private func strong(_ typed: String, _ prev: String? = nil, _ prev2: String? = nil) -> [String] {
        ProperNames.lookup(typed, prev: prev, prev2: prev2).filter(\.strong).map(\.name)
    }

    func testExamples() {
        // một âm tiết trọn ⇒ YẾU (xếp cuối)
        XCTAssertTrue(names("cầu").contains("Cầu Giấy"), "\(names("cầu"))")
        XCTAssertTrue(strong("cầu").isEmpty)
        // ≥ 2 âm tiết ⇒ MẠNH, đứng đầu
        XCTAssertEqual(strong("chí", "hồ").first, "Hồ Chí Minh")
        XCTAssertEqual(strong("mi", "thị", "nguyễn").first, "Nguyễn Thị Minh Khai")
        // chữ thường / hoa lộn xộn vẫn ra dạng chuẩn
        XCTAssertEqual(strong("CHÍ", "Hồ").first, "Hồ Chí Minh")
        XCTAssertEqual(strong("giấy", "cầu").first, "Cầu Giấy")
        // gõ không dấu cả hai âm tiết: so dạng bỏ dấu
        XCTAssertEqual(strong("chi", "ho").first, "Hồ Chí Minh")
        // vị trí dấu kiểu mới ("hoà") ≡ kiểu cũ trong dữ liệu ("Hòa")
        XCTAssertTrue(names("hoà").contains("Hòa Bình"), "\(names("hoà"))")
        XCTAssertEqual(strong("bình", "hoà").first, "Hòa Bình")
        // 1 từ đã chốt + mới MỘT chữ của âm tiết kế ⇒ YẾU, giữ ngữ cảnh để thay cả đuôi
        XCTAssertEqual(ProperNames.lookup("c", prev: "hồ", prev2: nil),
                       [ProperNames.Match(name: "Hồ Chí Minh", context: ["hồ"], strong: false)])
    }

    /// #191 (báo lỗi 12/2026): tiền tố đủ rõ (một tên duy nhất, ≥ 2 chữ) ⇒ MẠNH, không đợi gõ trọn âm
    /// tiết. Cùng ca Android uniquePrefixIsStrong.
    func testUniquePrefixIsStrong() {
        XCTAssertEqual(ProperNames.lookup("ch", prev: "hồ", prev2: nil),
                       [ProperNames.Match(name: "Hồ Chí Minh", context: ["hồ"], strong: true)])
        XCTAssertEqual(strong("giây", "cầu"), ["Cầu Giấy"])
        XCTAssertEqual(strong("gi", "cầu"), ["Cầu Giấy"])
        XCTAssertEqual(strong("ni", "quảng"), ["Quảng Ninh"])
        XCTAssertEqual(strong("nộ", "hà"), ["Hà Nội"])
        XCTAssertEqual(strong("na", "đà"), ["Đà Nẵng"])
        XCTAssertEqual(strong("ch", "ho"), ["Hồ Chí Minh"])
        XCTAssertTrue(strong("n", "hà").isEmpty); XCTAssertEqual(names("n", "hà").count, 1)
        XCTAssertTrue(strong("t", "hà").isEmpty); XCTAssertTrue(strong("ti", "hà").isEmpty)   // Hà Tĩnh / Hà Tiên
        XCTAssertEqual(strong("na", "hà"), ["Hà Nam"])
        XCTAssertTrue(strong("g", "cầu").isEmpty)
        XCTAssertTrue(names("ni", "bác").isEmpty)
    }

    /// Dữ liệu mới (12/2026): huyện, nghệ sĩ, người của công chúng.
    func testMoreData() {
        XCTAssertEqual(strong("cang", "mù").first, "Mù Cang Chải")
        XCTAssertEqual(strong("nguyên", "thủy").first, "Thủy Nguyên")
        XCTAssertEqual(strong("tâm", "mỹ").first, "Mỹ Tâm")
        XCTAssertEqual(strong("ch", "bảo", "ngô").first, "Ngô Bảo Châu")
        XCTAssertEqual(strong("sơn", "công", "trịnh").first, "Trịnh Công Sơn")
    }

    func testNoFalseMatches() {
        XCTAssertFalse(names("câu").contains("Cầu Giấy"))
        XCTAssertFalse(names("cau").contains("Cầu Giấy"))
        XCTAssertTrue(names("ha").isEmpty)
        XCTAssertEqual(names("an"), ["An Giang"])   // tên không dấu thì gõ không dấu vẫn khớp
        XCTAssertTrue(names("cầ").isEmpty)
        XCTAssertTrue(strong("chí", "ý").isEmpty)
        XCTAssertTrue(names("").isEmpty)
    }

    func testPlacement() {
        XCTAssertEqual(ProperNames.place(["chí", "chỉ"], front: ["Hồ Chí Minh"], back: []), ["chí", "Hồ Chí Minh", "chỉ"])
        XCTAssertEqual(ProperNames.place(["cầu", "cẩu"], front: [], back: ["Cầu Giấy"]), ["cầu", "cẩu", "Cầu Giấy"])
        XCTAssertEqual(ProperNames.place(["a", "Cầu Giấy"], front: [], back: ["cầu giấy"]), ["a", "Cầu Giấy"])
    }

    /// Tách dấu ≡ Kotlin (bảng nhỏ — hai bên cùng giá trị).
    func testSyllableKeys() {
        XCTAssertEqual(ProperNames.syl("Hòa"), ProperNames.syl("hoà"))
        XCTAssertEqual(ProperNames.syl("Đắk").fold, "dak")
        XCTAssertEqual(ProperNames.syl("Nội").base, "nôi")
        XCTAssertEqual(ProperNames.syl("Nội").tone, 5)
        XCTAssertTrue(ProperNames.syl("an").plain)
        XCTAssertFalse(ProperNames.syl("ân").plain)
    }

    /// Dữ liệu: chuỗi nhúng = file nguồn; không trùng; ≥ 2 âm tiết; mỗi âm tiết viết hoa chữ đầu.
    func testDataSanity() throws {
        let src = URL(fileURLWithPath: #filePath).deletingLastPathComponent()
            .appendingPathComponent("../../Scripts/proper-names.txt")
        if let text = try? String(contentsOf: src, encoding: .utf8) {
            XCTAssertEqual(text.trimmingCharacters(in: .newlines), ProperNamesData.text.trimmingCharacters(in: .newlines),
                           "chạy python3 Scripts/gen-proper-names.py")
        }
        let all = ProperNames.entries()
        XCTAssertGreaterThanOrEqual(all.count, 1000)
        XCTAssertEqual(Set(all.map { $0.name.lowercased() }).count, all.count)
        // ngoại lệ chữ thường: chưa có (thêm vào đây kèm lý do nếu cần)
        let lowerOk: Set<String> = []
        for e in all {
            let parts = e.name.split(separator: " ", omittingEmptySubsequences: false)
            XCTAssertTrue(parts.count >= 2 && parts.allSatisfy { !$0.isEmpty }, e.name)
            for p in parts { XCTAssertTrue(lowerOk.contains(String(p)) || p.first!.isUppercase, e.name) }
        }
        XCTAssertEqual(Set(all.map(\.category)),
                       ["tinh-thanh", "dia-danh", "nhan-vat", "duong-pho", "quan-huyen", "nghe-si", "nhan-vat-cong-chung"])
    }

    func testSettingDefault() {
        XCTAssertTrue(KeyboardSettings().properNameSuggestions)
    }

    // MARK: luồng thật (controller + proxy giả)

    @MainActor private func run(_ on: Bool, _ keys: String) -> KeyboardBenchTests.Rig {
        let d = KeyboardBenchTests.makeDefaults("PN")
        d.set(on, forKey: "properNameSuggestions")
        d.set(5, forKey: SuggestionCount.key)
        UserDefaultsProvider.shared = d
        let rig = KeyboardBenchTests.Rig()
        for c in keys { rig.vc.debugHandle(c == " " ? .space : .letter(c)) }
        KeyboardBenchTests.spin(0.15)
        return rig
    }

    /// "hồ chí" ⇒ ô "Hồ Chí Minh"; chạm ⇒ thay cả "hồ chí". Tắt ⇒ không tên, dữ liệu không nạp.
    @MainActor func testControllerFlow() {
        let saved = UserDefaultsProvider.shared
        defer { UserDefaultsProvider.shared = saved }
        ProperNames.unloadForTest()
        let off = run(false, "hoof chis")
        XCTAssertFalse(off.vc.debugKeyboard.debugSlotTitles().contains { $0?.contains(" ") == true },
                       "\(off.vc.debugKeyboard.debugSlotTitles())")
        XCTAssertFalse(ProperNames.isLoaded)
        off.close()
        let rig = run(true, "hoof chis")
        defer { rig.close() }
        let titles = rig.vc.debugKeyboard.debugSlotTitles()
        XCTAssertTrue(titles.contains("Hồ Chí Minh"), "\(titles)")
        rig.vc.debugAcceptSuggestion("Hồ Chí Minh")
        KeyboardBenchTests.spin(0.1)
        XCTAssertEqual(rig.proxy.text, "Hồ Chí Minh ")
    }
}
