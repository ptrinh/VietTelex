# Cài đặt VTX tối giản

Trạng thái: chờ duyệt mockup. Mockup: https://claude.ai/artifact/GowESUDkB9s6ssuqzXj3kV

## Kết quả mong muốn

Cửa sổ cài đặt chỉ còn 3 tab ở sidebar (Gõ phím, Phím tắt, Gợi ý), kiểu System Settings của macOS.
Logo mới chữ VTX, biểu tượng thanh menu VTX (Telex) và CM (Colemak). Bỏ VNI.

## Giữ lại

| Tab | Mục |
|---|---|
| Gõ phím | Bố cục của VTX Telex và VTX Colemak; Bỏ dấu kiểu mới; Tự trả lại từ tiếng Anh |
| Phím tắt | 4 phím chọn thẳng nguồn nhập (mặc định ⌃1…⌃4), phím đảo QWERTY ⇄ Colemak (**mới**, mặc định ⌃\`), phím Việt/Anh (mặc định ⌃⇧). Cả 6 đều bấm vào để ghi phím mới |
| Gợi ý | Gợi ý sửa lỗi gõ (Tab chọn, Esc bỏ); Gợi ý thêm dấu; Học từ bạn hay gõ, kèm nút xoá |

Cảnh báo thiếu quyền Trợ năng và cảnh báo có bộ gõ khác đang chạy vẫn hiện ở đầu tab Gõ phím. Đó là lối thoát khi gõ hỏng, không phải tuỳ chọn.

## Bỏ khỏi giao diện

Code của các mục này vẫn giữ, chỉ bỏ khỏi giao diện. Mỗi mục bị bỏ chạy theo giá trị mặc định hiện tại, nên không phải sửa engine và không xung đột khi kéo bản upstream.

- VNI: ép `vniMode = false` khi khởi động, xoá bộ chọn.
- Telex nâng cao: Telex đơn giản, bỏ dấu tự do, gõ nhanh, gõ tắt phụ âm, teencode, phím ngoặc, tự thêm dấu mũ, sửa dấu từ đã gõ.
- Gõ lẫn tiếng Anh nâng cao: hồ sơ, theo ngữ cảnh, sửa lùi, theo tần suất, ưu tiên tiếng Việt khi trùng.
- Kiểm tra chính tả khi gõ (để tắt).
- Âm thanh khi chuyển và tuỳ chọn "Giữ VTX khi macOS tự đổi" (để bật).
- Tab Ứng dụng: bỏ khỏi giao diện, mọi app vẫn chạy chế độ Tự động.
- Gợi ý & công cụ: kết quả phép tính, số tiền, ngày giờ, lọc từ nhạy cảm, bảng công cụ văn bản, phím thêm dấu, dịch.
- Tab Chung: ngôn ngữ (theo hệ thống), chọn icon thanh menu, iCloud, chẩn đoán. Cập nhật thu về một link "Kiểm tra cập nhật" ở đáy sidebar.

## Các bước

1. **Khung sidebar.** Thay tab bar tự vẽ trong `SettingsWindow.swift` bằng `NavigationSplitView` (hoặc HStack với List) gồm 3 mục. `SettingsTab` còn `.typing, .shortcuts, .hints`. Giữ nguyên `SettingsModel`.
2. **Tab Gõ phím.** Thu `TypingTab` về 2 nhóm như mockup. Bỏ `advancedRow`, bộ chọn Telex/VNI và nhóm gõ lẫn tiếng Anh. Bỏ dấu kiểu mới và tự trả lại từ tiếng Anh nối vào key đang có.
3. **Tab Phím tắt.** View mới có 6 dòng, mỗi dòng một ô ghi phím: bấm vào ô, nhấn tổ hợp mới; Esc huỷ, ⌫ bỏ phím. Ô ghi dùng `NSEvent.addLocalMonitorForEvents` (keyDown, flagsChanged) khi đang ghi. Phím thường bắt buộc có ít nhất một phím bổ trợ; riêng Việt/Anh nhận cả tổ hợp chỉ có phím bổ trợ (⌃⇧, ⌥⇧).
   - Lưu mỗi phím là `{keyCode, modifiers}` trong `com.vtx.settings` (key `hotkey.slot1…4`, `hotkey.layoutToggle`). Phím Việt/Anh đi vào `switchHotkey` có sẵn, mở rộng từ danh sách cố định sang tổ hợp tự ghi.
   - `SwitchHotkey.directSlot` đọc bảng phím đã lưu thay cho `directKeys` cố định. `TerminalTap` nuốt phím khớp rồi gọi `selectDirect` hoặc `InputModeState.toggleLayout()`. Hàm này đổi `.telex` ⇄ `.altLayout` khi đang gõ Việt, và ABC ⇄ DH-Việt khi đang gõ Anh.
   - Ghi trùng phím của dòng khác: dòng cũ thành "Chưa đặt" và hiện một dòng báo dưới bảng.
4. **Tab Gợi ý.** Rút `ToolsTab` còn 3 công tắc và một ô xem trước tĩnh. Các công tắc bị bỏ giữ giá trị mặc định: tắt toán, tiền và ngày để gợi ý chỉ còn sửa lỗi và thêm dấu.
5. **VNI.** Ép `vniMode = false` trong `AppState.init`. `SettingsDeps` và `OnboardingLogic` vẫn nhận tham số nhưng giao diện luôn truyền `false`. Engine VNI giữ nguyên để không lệch upstream.
6. **Logo và icon.** Logo theo phương án đã chọn trên canvas (đề xuất B: nền #16223a, VT trắng, X cam #ff8a1f), làm `Assets.xcassets` và `AppIcon.icns`. Icon nguồn nhập dạng template đơn sắc: trên thanh menu dùng chữ trong khung rỗng (VI, CM), trong danh sách nguồn nhập dùng khung đặc. Kiểm tra cách macOS lấy hai ảnh này (`tsInputModeMenuIconFileKey` và `tsInputModeAlternateMenuIconFileKey` trong Info.plist). Script SVG → PDF/ICNS (`rsvg-convert` + `iconutil`), nguồn SVG trong `App/Resources/icon-src/`.
7. **Kiểm tra.** Sửa `SettingsDepsTests` và `SwitchHotkeyTests`, thêm test cho phím đảo bố cục, cho phím tự ghi (lưu, đọc lại, trùng phím). Build Release, chạy `Scripts/notarize-install.sh`, rồi thử: đổi tab, ⌃\` khi đang gõ Việt và khi đang gõ Anh, gợi ý tpoi → tôi bằng Tab, icon trên thanh menu ở chế độ sáng và tối.

## Rủi ro

- Upstream sửa `SettingsWindow.swift` rất thường xuyên. Viết view mới trong file riêng (`App/Sources/SimpleSettings.swift`) và chỉ đổi chỗ mở cửa sổ, để lần kéo upstream sau ít xung đột.
- ⌃\` có thể trùng phím của app khác, nên để chọn được (⌥Space, Tắt).

## Câu hỏi chờ chốt

1. Sidebar: mockup đặt bên trái như System Settings. Bạn muốn bên phải thật không? Tweak "sidebar" trong mockup đổi được.
2. Gõ tắt (ko → không, bảng tự định nghĩa) có giữ không? Mockup đang bỏ.
3. Phím đảo QWERTY ⇄ Colemak: ⌃\` có ổn không? Đổi được trong cài đặt nên chỉ là mặc định.
4. Logo: phương án nào (đề xuất B)?
