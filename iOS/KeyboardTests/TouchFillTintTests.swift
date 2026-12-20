import XCTest
import UIKit

/// #212 (iOS 27, theme Hệ thống): dải bo góc trên đỉnh bàn phím (kính iOS tự vẽ, ngoài cửa sổ
/// extension) sáng hơn vùng phím. Đo ảnh chụp 3x: dải + hàng 🌐/🎤 = #D1D2D9, vùng phím = #CDCED5
/// = kính × 0,99² — đúng hai lớp nền bắt chạm đen 1% chồng nhau (KeyboardView + view gốc controller).
final class TouchFillTintTests: XCTestCase {
    private func channels(_ c: RGBA) -> [Double] { [c.r, c.g, c.b].map { $0 * 255 } }

    /// Kính thật đo từ ảnh lỗi (sáng) + ước lượng tối — sắc bắt chạm phủ HAI lớp vẫn lệch < 0,5/255.
    func testTwoTouchLayersKeepSystemGlassTint() {
        let samples: [(dark: Bool, glass: RGBA)] = [
            (false, RGBA(hex: 0xD1D2D9)),   // #212, Messenger iOS 27
            (false, KeyboardTransparency.systemBackdrop(dark: false)),
            (true, RGBA(hex: 0x202020)),
            (true, RGBA(hex: 0x2C2C2E)),
        ]
        for s in samples {
            let fill = KeyboardTransparency.touchCatcher(dark: s.dark)
            let shown = fill.over(fill.over(s.glass))
            for (a, b) in zip(channels(shown), channels(s.glass)) {
                XCTAssertEqual(a, b, accuracy: 0.5, "dark=\(s.dark) glass=\(channels(s.glass))")
            }
        }
    }

    /// Bản cũ (đen 1%) tái hiện đúng số đo lỗi — chứng minh nguyên nhân, và chặn ai đổi lại thành đen.
    func testOldBlackCatcherReproducesReportedBand() {
        let glass = RGBA(hex: 0xD1D2D9)
        let black = RGBA.black.alpha(0.01)
        let shown = channels(black.over(black.over(glass))).map { $0.rounded() }
        XCTAssertEqual(shown, [205, 206, 213])
        for dark in [false, true] {
            XCTAssertNotEqual(KeyboardTransparency.touchCatcher(dark: dark).r, 0)
        }
    }

    /// Vẫn bắt chạm: alpha > 0 (alpha 0 ⇒ render server trả chạm cho app host — rớt phím).
    func testTouchCatcherStaysHitTestable() {
        for dark in [false, true] {
            XCTAssertGreaterThanOrEqual(KeyboardTransparency.touchCatcher(dark: dark).a, 0.01)
            var a: CGFloat = 0
            KeyboardView.touchableClear(dark: dark).getRed(nil, green: nil, blue: nil, alpha: &a)
            XCTAssertGreaterThan(a, 0)
            XCTAssertLessThanOrEqual(a, 0.02)
        }
    }

    /// Bàn phím thật đổi sắc nền bắt chạm theo sáng/tối và báo cho view gốc controller.
    @MainActor func testKeyboardViewFollowsAppearance() {
        let kb = KeyboardView(needsGlobe: false, inputController: nil) { _ in }
        kb.frame = CGRect(x: 0, y: 0, width: 390, height: 300)
        var reported: [Bool] = []
        kb.onTouchFillDark = { reported.append($0) }
        kb.applyAppearance(.light, style: .light)
        XCTAssertEqual(kb.debugTouchFill, KeyboardView.touchableClear(dark: false))
        kb.updateDark(true)
        XCTAssertEqual(kb.debugTouchFill, KeyboardView.touchableClear(dark: true))
        XCTAssertEqual(reported.last, true)
        kb.updateDark(false)
        XCTAssertEqual(kb.debugTouchFill, KeyboardView.touchableClear(dark: false))
        XCTAssertEqual(reported.last, false)
    }
}
