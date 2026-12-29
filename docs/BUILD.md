# Building VietTelex

Hai phần: package Swift thuần (`TelexCore`) và app bundle (`VietTelex.app`) bọc nó
thành một IMK input method.

## Requirements

- macOS 14+ (deployment target), Apple Silicon hoặc Intel
- Xcode 26 / Swift 6.3 toolchain
- `xcodegen` (Homebrew: `brew install xcodegen`) — chỉ để regenerate project

## 1. TelexCore (engine + validator)

```bash
cd TelexCore
swift build -c release      # clean release build
swift test                  # unit + benchmark tests (debug)
swift test -c release       # số benchmark chuẩn (ghi vào BENCHMARKS.md)
```

Package không có dependency, không cần Xcode GUI.

## 2. VietTelex.app (input method)

### Focus-change cache regression without Xcode

With macOS Command Line Tools installed, run:

```bash
python3 Scripts/test-focus-scan-races.py
```

The test extracts the current secure-field and field-routing cache code from
`TerminalTap.swift` and controls the asynchronous Accessibility scan boundary.
It checks that a result started before focus invalidation cannot republish the old
field's verdict, that the dropped scan is replaced at once by a scan for the field
now in focus without waiting for a read (the `prefetch()` at activation must survive
a second invalidation), and that the replacement publishes normally. Password
state is tested in both directions; routing and text-input eligibility are also
covered. The harness does not register an input method or inspect typed text.
This is a focused regression check, not a replacement for the app's hosted tests
and manual typing checks below. The macOS app CI job also runs this regression.

Xcode project được sinh từ `project.yml`:

```bash
xcodegen generate
xcodebuild -project VietTelex.xcodeproj \
           -scheme VietTelex -configuration Release \
           -destination 'platform=macOS' build
```

Build tay như trên thì bundle nằm trong DerivedData mặc định của Xcode; còn
`Scripts/notarize-install.sh` build vào đường dẫn cố định
`$TMPDIR/viettelex-derived/Build/Products/Release/VietTelex.app` (tránh vụ nhiều
DerivedData tồn đọng làm cài nhầm bản cũ). `TelexCore` link tĩnh, bundle tự chứa.

**Debug và Release có định danh IMK khác nhau.** Xcode Debug dùng bundle ID
`com.viettelex.inputmethod.viettelexdev`, input source `…viettelexdev.vi`, connection
`…viettelexdev_Connection` và executable `VietTelexDev`; Release giữ nguyên các ID
stable. Để thử song song mà không thay bản đang dùng, chạy
`Scripts/dev-install-viettelex-dev.sh`: script chạy test app, kiểm tra metadata chữ ký,
cài riêng vào `~/Library/Input Methods/VietTelex Dev.app` và bỏ đăng ký bản test trong
DerivedData. Script chỉ dừng process `VietTelexDev`, không dừng hay ghi vào bản stable.
Debug được ký ad-hoc, nên quyền Accessibility phải cấp riêng. macOS 26 trở lên từ chối
bản Dev chưa notarize; khi đó dùng bản stable đã notarize để thử input source.

### Cài để test tay

**macOS 26 (Tahoe) yêu cầu input method phải NOTARIZED mới đăng ký được làm input
source.** Đã chứng minh bằng đối chứng: một input method bên thứ ba đã notarized thả
vào `~/Library/Input Methods` đăng ký được sau một lần logout, trong khi build
đúng-từng-byte nhưng *chưa notarize* của mình thì không bao giờ — thử đủ ad-hoc,
Developer ID (chưa notarize), Apple Development, sandbox on/off, `~/Library` lẫn
`/Library`. Không có log; login scanner lặng lẽ bỏ qua bundle chưa notarize.
`spctl -a -t exec` phân biệt được: notarized = "accepted", chưa = "rejected".

Để kiểm tra riêng engine trên các macOS cũ hơn, dùng `Scripts/dev-install-viettelex-dev.sh`;
script từ chối cài bản ad-hoc trên macOS 26 trở lên trước khi thay bundle nào.

Cài bằng **`Scripts/notarize-install.sh`** (build → ký Developer ID + hardened
runtime → notarize → staple → install). Vòng lặp dev nhanh hơn:
**`Scripts/dev-install.sh`** — cài bản local GIỮ NGUYÊN quyền Accessibility và
settings (cùng Developer ID identity; ad-hoc sign sẽ mất quyền). Setup credential một lần (tự chạy để secret
không đi qua agent): tạo app-specific password ở appleid.apple.com, rồi
`xcrun notarytool store-credentials VietTelexNotary --apple-id <email> --team-id 84T567KMYD`.

Các yêu cầu khác cũng bắt buộc (mỗi cái đều từng độc lập chặn registration khi debug):

1. **Bundle id phải chứa "inputmethod"** — `com.viettelex.inputmethod.telex`. Input-mode
   key có prefix là nó (`com.viettelex.inputmethod.telex.vi`).
2. **`TISInputSourceID` top-level** (= bundle id), `NSPrincipalClass` = NSApplication,
   `LSBackgroundOnly` = false.
3. **Không sandbox** cho bản Developer ID (`VietTelex.entitlements`,
   `app-sandbox = false`, không `get-task-allow` — notarization từ chối flag này).
   Sandbox chỉ thuộc bản MAS (`VietTelex-MAS.entitlements`).
4. Cài vào **`~/Library/Input Methods`** (user-owned, không cần sudo).
5. **Log out / log in một lần** sau lần cài đầu hoặc sau khi đổi bundle id /
   input-mode metadata. Mỗi lần đổi code phải re-notarize (staple theo từng build);
   `notarize-install.sh` lo trọn gói.

Sau đó: System Settings → Keyboard → Input Sources → + → Vietnamese →
"Tiếng Việt (VietTelex)".

Chọn input source và gõ thử trong TextEdit. Menu bộ gõ (icon thanh menu) có dòng
tình trạng quyền Accessibility và **Cài đặt…**

## Icons

- **App icon**: `App/Resources/AppIcon.icns` (~246KB) ghép thẳng từ 7 slice PNG
  palette 256 màu trong `App/Resources/Assets.xcassets/AppIcon.appiconset` (sinh từ
  `assets/VietTelex-logo.png`) dưới dạng PNG chunk — KHÔNG qua actool (từng re-encode
  palette sang 32-bit trong `Assets.car` + kèm thêm một `.icns`: ~396KB) và KHÔNG qua
  iconutil (ARGB không nén, ~671KB). Asset catalog chỉ còn là nguồn slice, không
  compile. Regenerate: `python3 Scripts/make_appicon.py` (cần Pillow).
- **`.strings`** ship UTF-8 (`STRINGS_FILE_OUTPUT_ENCODING`), không phải UTF-16 mặc
  định; bảng `en` chỉ giữ dòng khác key (VTLocalized fallback về key).
- **Menu badge** (`MenuIcon.pdf` — VECTOR 26×16pt, hộp golden-ratio, VT khoét even-odd;
  PDF là format chuẩn cho icon input method, theo cách Squirrel làm — TIFF bitmap từng
  gây mờ/bé/lệch): `swift Scripts/make_icon.swift App/Resources`.

## Cấu trúc

- **TelexCore** — engine + validator, Swift 6 strict-concurrency clean, có benchmark.
- **App target** — Swift 5 language mode (AppKit/IMK singleton sống trên main thread;
  strict concurrency chỉ thêm noise, không thêm an toàn).
- Đường gõ chính: `insertText(replacementRange:)` in-place; app không tôn trọng
  replacementRange được **probe read-back** tự phát hiện rồi chuyển marked-text hoặc
  tap-mode. Chi tiết 5 chiến lược per-app: DESIGN.md.
- Gõ tắt chỉ tra ở word boundary.

## Compatibility hardening

1. **Remote-desktop force-passthrough** — `ClientPolicy.forcePassthroughBundleIDs`
   (TelexCore, có unit test) hard-code bundle id của RDP/VM/screen-share (Microsoft
   Remote Desktop *và* Windows App mới cùng dùng `com.microsoft.rdc.macos`, cộng
   Parallels, VMware Fusion, UTM, Screen Sharing, Citrix, TeamViewer, RealVNC,
   Remotix, RustDesk, AnyDesk). Các client này forward scancode thô nên IME hành xử như OFF.
   Chrome Remote Desktop trong browser không có bundle id riêng — `isRemoteDesktopURL`
   (`remotedesktop.google.com` + extension id) passthrough theo ô, để máy remote gõ.
2. **Secure input** — `IsSecureEventInputEnabled()` được check đầu `handle()`; khi
   active thì passthrough sạch và reset buffer (không xử lý, không log). Chi phí đo
   được ≈ **0.06 µs/call** — an toàn trên hot path.
3. **replacementRange probe** — lần replace thật đầu tiên vào app lạ được kiểm chứng
   bằng cách đọc lại text (`attributedSubstring(from:)`). App bỏ qua replacementRange
   được nhớ vào `AppState.fallbackApps` (persist), các keystroke sau đi đường
   marked-text/tap. Probe một lần mỗi app, app đã phân loại giữ hot path sạch.

## Signing & phân phối

Kênh phân phối chính thức: **Developer ID + notarize** (`notarize-install.sh` cho
app, `make-pkg.sh` cho installer). Đây là kênh DUY NHẤT khả thi cho input method.

**Đóng gói một bản release** (sau khi `notarize-install.sh` đã notarize + staple app):
`Scripts/make-release.sh` tạo artifact vào `~/Desktop` — `VietTelex-<VER>.app.zip`
(zip từ app đã staple), `VietTelex-<VER>.pkg`, và copy `typing-modes.yml` — rồi in
sha256 của app.zip + lệnh upload. **Homebrew cask tải `.app.zip`** (stanza `artifact`
vào `~/Library/Input Methods`, vì pkg là user-home domain), nên release nào cũng PHẢI
đính `.app.zip`. `.pkg` bọc cùng app đã notarize; hai kênh dùng cùng version, bundle
ID Release và đường dẫn user. Mỗi máy chỉ nên dùng một manager để quản lý app tại một
thời điểm. Sau khi `gh release upload`:

1. Bump `Casks/viettelex.rb` trong tap `ptrinh/homebrew-viettelex`: `version` + `sha256`.
2. Khi bản đó đủ tin cậy → **promote lên kênh stable**: bump `docs/stable.json`
   (`version` + `url`) trên GitHub Pages. Auto-update hàng tuần trong app (opt-in)
   CHỈ theo kênh này — release chưa promote thì user không được nhắc update.

Khi đổi manager, gỡ app bằng manager đang sở hữu trước: chạy `brew uninstall --cask
viettelex` trước khi chuyển sang `.pkg`; khi rời `.pkg`, chuyển sang ABC, thoát app,
xoá `~/Library/Input Methods/VietTelex.app` rồi mới cài Homebrew. Không đổi đường
dẫn cài đặt sang `/Library` hay `/Applications`.

**Mac App Store: ĐÃ VERIFY — KHÔNG KHẢ THI (2026-07).** App MAS cài vào
`/Applications`, nhưng macOS chỉ nạp input method từ `~/Library/Input Methods`;
app sandbox không được phép tự copy bundle ra ngoài container, và App Review cấm
cài thêm code. macOS không có cơ chế keyboard-extension như iOS. Vì vậy KHÔNG có
bộ gõ bên thứ ba nào trên MAS (các bộ gõ tiếng Việt khác lẫn Squirrel/vChewing đều ngoài Store).
Refs: Apple DevForums #134115, #43817. `VietTelex-MAS.entitlements` giữ lại
phòng khi Apple mở đường sau này; đừng tốn công submit trước đó.

## Checklist thủ công còn lại

- [ ] Test tay các mục còn mở trong `checklist.md`: Google Docs/Sheets, Photoshop,
      Lark Docs/Sheets, VS Code EditContext (watch item), nhóm cross-app.
      (Đã pass: Terminal/iTerm2, Word, Excel, Chrome/Safari, Discord, Lark, Slack,
      VSCode, Spotlight, WhatsApp — mode chốt trong `typing-modes.yml`.)
- [ ] Đo RSS sau 1h (< 20MB), cold start (< 300ms) — Instruments / `footprint`
      trên bản đã cài. (Engine latency đã đo: BENCHMARKS.md.)
