import XCTest

/// Tab Mẫu Câu: thêm/sửa mẫu câu (App/TemplateEdit.swift). Lỗi người dùng báo 27/09/2026:
/// nhập label "Ig😊" + câu dài có "→"/"&" bấm ⊕ "không thêm được" — thật ra lần bấm đầu
/// ĐÃ thêm nhưng ô nhập không xoá (SwiftUI reset binding lúc bàn phím còn chữ đang soạn),
/// nút xám; sửa lại thì trùng → `return` IM LẶNG. Giờ mọi lần từ chối đều có lý do.
final class TemplateEditTests: XCTestCase {
    private let base = [
        TemplateItem(label: "👋", text: "Chào buổi sáng"),
        TemplateItem(label: "", text: "Cảm ơn nhiều nhé!"),
    ]

    func testAddUserReportedTemplate() {
        let label = "Ig😊"
        let text = "Vào Cài đặt → Avatar iCloud → Phương tiện & Mục mua"
        guard case .ok(let out) = TemplateEdit.add(base, label: label, text: text) else {
            return XCTFail("phải thêm được")
        }
        XCTAssertEqual(out.count, 3)
        XCTAssertEqual(out.last, TemplateItem(label: label, text: text))
        // Khứ hồi YAML (bàn phím + export đọc cùng định dạng) giữ nguyên label emoji + "→"/"&".
        XCTAssertEqual(TemplateEdit.parseYAML(TemplateEdit.exportYAML(out)), out)
    }

    func testTrimsWhitespaceAndNewlinesIncludingLabel() {
        guard case .ok(let out) = TemplateEdit.add([], label: " Ig😊\n", text: "\n  Đi nhé  \n") else {
            return XCTFail()
        }
        XCTAssertEqual(out, [TemplateItem(label: "Ig😊", text: "Đi nhé")])
    }

    func testEmptyIsRejectedWithMessage() {
        XCTAssertEqual(TemplateEdit.add(base, label: "Ig😊", text: "  \n "), .rejected(.emptyText))
        XCTAssertFalse(TemplateEdit.message(.emptyText, items: base).isEmpty)
    }

    func testDuplicateIsRejectedWithLineNumber() {
        let r = TemplateEdit.add(base, label: "khác", text: " Cảm ơn nhiều nhé! ")
        XCTAssertEqual(r, .rejected(.duplicate(index: 1)))
        XCTAssertTrue(TemplateEdit.message(.duplicate(index: 1), items: base).contains("dòng 2"))
        XCTAssertTrue(TemplateEdit.message(.duplicate(index: 0), items: base).contains("👋"))
    }

    /// Câu gõ bằng bàn phím khác nhau có thể ra NFC hoặc NFD — vẫn phải coi là trùng.
    func testDuplicateAcrossUnicodeNormalization() {
        let nfd = "Cảm ơn nhiều nhé!".decomposedStringWithCanonicalMapping
        XCTAssertEqual(TemplateEdit.add(base, label: "", text: nfd), .rejected(.duplicate(index: 1)))
    }

    func testNoItemLimit() {
        let many = (0..<500).map { TemplateItem(label: "", text: "câu \($0)") }
        guard case .ok(let out) = TemplateEdit.add(many, label: "Ig😊", text: "mới") else { return XCTFail() }
        XCTAssertEqual(out.count, 501)
    }

    func testUpdate() {
        guard case .ok(let out) = TemplateEdit.update(base, at: 0, label: "Ig😊", text: "Chào") else {
            return XCTFail()
        }
        XCTAssertEqual(out[0], TemplateItem(label: "Ig😊", text: "Chào"))
        // Giữ nguyên câu của chính dòng đó không tính là trùng.
        if case .rejected = TemplateEdit.update(base, at: 1, label: "x", text: "Cảm ơn nhiều nhé!") { XCTFail() }
        XCTAssertEqual(TemplateEdit.update(base, at: 0, label: "", text: "Cảm ơn nhiều nhé!"),
                       .rejected(.duplicate(index: 1)))
        XCTAssertEqual(TemplateEdit.update(base, at: 0, label: "", text: " "), .rejected(.emptyText))
    }
}


/// Chế độ "Sửa" tab Mẫu Câu (App/TemplateEdit.swift): xoá nhiều, đưa lên đầu, ↑ ↓ / kéo đổi thứ tự.
/// Cùng ca với Android `TemplateListEditTests`.
final class TemplateListEditTests: XCTestCase {
    private let a = TemplateItem(label: "👋", text: "Chào buổi sáng")
    private let b = TemplateItem(label: "", text: "Cảm ơn nhiều nhé!")
    private let c = TemplateItem(label: "📞", text: "Em gọi lại sau")
    private let d = TemplateItem(label: "✅", text: "Đã nhận")
    private var all: [TemplateItem] { [a, b, c, d] }

    func testRemovesSelectedKeepsOrder() {
        XCTAssertEqual(TemplateEdit.removing(all, selected: [c.id, b.id]), [a, d])
        XCTAssertEqual(TemplateEdit.removing(all, selected: Set(all.map(\.id))), [])
        XCTAssertEqual(TemplateEdit.removing(all, selected: []), all)
        XCTAssertEqual(TemplateEdit.removing(all, selected: [d.id, "lạ"]), [a, b, c])
    }

    func testMoveUpDownAndClamp() {
        XCTAssertEqual(TemplateEdit.moved(all, from: 1, to: 0), [b, a, c, d])
        XCTAssertEqual(TemplateEdit.moved(all, from: 1, to: 2), [a, c, b, d])
        XCTAssertEqual(TemplateEdit.moved(all, from: 0, to: 99), [b, c, d, a])
        XCTAssertEqual(TemplateEdit.moved(all, from: 0, to: -1), all)
        XCTAssertEqual(TemplateEdit.moved(all, from: 3, to: 4), all)
        XCTAssertEqual(TemplateEdit.moved(all, from: 7, to: 0), all)
        XCTAssertEqual(TemplateEdit.moved([], from: 0, to: 0), [])
    }

    func testSelectedToTopKeepsRelativeOrder() {
        XCTAssertEqual(TemplateEdit.movedToTop(all, selected: [d.id, b.id]), [b, d, a, c])
        XCTAssertEqual(TemplateEdit.movedToTop(all, selected: []), all)
    }

    /// Kéo-thả qua `.onMove`: `toOffset` tính theo mảng TRƯỚC khi chuyển (SwiftUI). Kết quả phải
    /// giống `Array.move(fromOffsets:toOffset:)` và giống ↑ ↓ (`moved(from:to:)`).
    func testOnMoveOffsets() {
        XCTAssertEqual(TemplateEdit.moved(all, fromOffsets: [0], toOffset: 2), [b, a, c, d])
        XCTAssertEqual(TemplateEdit.moved(all, fromOffsets: [0], toOffset: 4), [b, c, d, a])
        XCTAssertEqual(TemplateEdit.moved(all, fromOffsets: [3], toOffset: 0), [d, a, b, c])
        XCTAssertEqual(TemplateEdit.moved(all, fromOffsets: [2], toOffset: 1), [a, c, b, d])
        // Thả tại chỗ (ngay trên hoặc ngay dưới chính nó) ⇒ không đổi.
        XCTAssertEqual(TemplateEdit.moved(all, fromOffsets: [1], toOffset: 1), all)
        XCTAssertEqual(TemplateEdit.moved(all, fromOffsets: [1], toOffset: 2), all)
        // Kẹp hai đầu, chỉ số lạ bỏ qua.
        XCTAssertEqual(TemplateEdit.moved(all, fromOffsets: [1], toOffset: 99), [a, c, d, b])
        XCTAssertEqual(TemplateEdit.moved(all, fromOffsets: [2], toOffset: -5), [c, a, b, d])
        XCTAssertEqual(TemplateEdit.moved(all, fromOffsets: [9], toOffset: 0), all)
        XCTAssertEqual(TemplateEdit.moved([], fromOffsets: [0], toOffset: 0), [])
        // Nhiều dòng một lúc giữ thứ tự tương đối.
        XCTAssertEqual(TemplateEdit.moved(all, fromOffsets: [0, 2], toOffset: 4), [b, d, a, c])
        // Khớp ↑ ↓: kéo dòng i xuống 1 = toOffset i + 2.
        for i in 0..<3 {
            XCTAssertEqual(TemplateEdit.moved(all, fromOffsets: [i], toOffset: i + 2),
                           TemplateEdit.moved(all, from: i, to: i + 1))
        }
    }

    /// Thứ tự mới giữ qua export/import YAML (bàn phím, sao lưu đọc cùng mảng đã lưu).
    func testOrderSurvivesExport() {
        let reordered = TemplateEdit.movedToTop(TemplateEdit.moved(all, from: 0, to: 3), selected: [c.id])
        XCTAssertEqual(reordered, [c, b, d, a])
        XCTAssertEqual(TemplateEdit.parseYAML(TemplateEdit.exportYAML(reordered)), reordered)
    }

    func testToggleAllAndPrune() {
        XCTAssertEqual(TemplateEdit.toggleAll(all, selected: [a.id]), Set(all.map(\.id)))
        XCTAssertEqual(TemplateEdit.toggleAll(all, selected: Set(all.map(\.id))), [])
        XCTAssertEqual(TemplateEdit.toggleAll([], selected: []), [])
        XCTAssertEqual(TemplateEdit.pruned([a, c], selected: [a.id, b.id]), [a.id])
    }
}
