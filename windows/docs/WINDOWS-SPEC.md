# VietTelex Windows — Spec

> Trạng thái: SPEC (26/09/2026). Nguồn sự thật hành vi gõ: `TelexCore/` (Swift, dùng chung
> macOS/iOS) + app macOS 1.7.12 (`App/Sources/`). Mục tiêu: **gõ y hệt macOS** (cùng engine,
> cùng tuỳ chọn, cùng mặc định), triết lý giữ nguyên: tối giản, nhanh, ổn định, không thu thập
> dữ liệu, mã nguồn mở (MIT, cùng repo public, thư mục `windows/`).

---

## 1. Nguyên tắc

- **Bộ gõ thật của hệ thống** — Text Services Framework (TSF) Text Input Processor (TIP), tương
  đương InputMethodKit bên macOS. **Không** dùng global keyboard hook + giả lập phím làm đường
  chính (kiểu các bộ gõ dùng hook): hook dễ vỡ, bị anti-cheat/antivirus nghi ngờ, xung đột app khác.
  Hook chỉ là đường dự phòng theo từng app (§5.3).
- **Không gạch chân** từ đang gõ, con trỏ luôn ở cuối chữ, undo/autocomplete của app giữ nguyên.
- **Hiệu năng**: engine ≤ 200 ns/phím, xử lý một phím trong TIP (key event → text đã sửa) < 1 ms
  p99; DLL TIP < 1 MB mỗi kiến trúc; nạp vào process mới < 5 ms; 0% CPU khi không gõ
  (không timer, không polling).
- **Không mạng** trừ khi user bấm/bật *Kiểm tra cập nhật*. Không telemetry, không crash SDK.
- Mỗi bug sửa phải kèm regression test (quy ước dự án).

## 2. Kiến trúc

```
windows/
├── engine/          C++20 thư viện tĩnh, không phụ thuộc Win32 — port TelexCore 1:1
│   └── tests/       golden corpus chung (§3.2) + unit test (GoogleTest hoặc doctest)
├── tip/             VietTelexTIP.dll — COM in-process, TSF TIP (x86, x64, ARM64)
├── app/             VietTelex.exe — tray + cửa sổ Cài đặt + cập nhật + (tuỳ) hook dự phòng
├── installer/       WiX v4 → MSI per-machine, đăng ký COM + TSF profile
└── docs/
```

- **Ngôn ngữ**: C++20 (MSVC, `/permissive-`, không exception qua ranh giới COM, không RTTI trong
  TIP). Lý do: TIP là DLL được nạp vào **mọi** process có ô nhập — cần nhỏ, không runtime phụ,
  COM là C++ tự nhiên. (Phương án thay thế: Rust + `windows-rs` — xem §14.)
- **Engine port 1:1 từ `TelexCore/Sources/TelexCore/`** (`TelexEngine`, `SyllableValidator`,
  `Tables`, `EnglishCollisions`, `EnglishContextWords`). Không mang `InPlaceProbe`,
  `IMEActivation`, `ClientPolicy` (đặc sản macOS) — Windows có chính sách app riêng (§5).
- **Một nguồn settings** dùng chung TIP ↔ app (§9).

## 3. Engine

### 3.1 API (giữ tên Swift)
`feed(ch) → Action{Passthrough | Replace(backspaces, insert) | None}`, `backspace()`,
`commitBoundary(autoRestore)`, `peekCommitText()` (không đổi state), `composed`,
`rawKeystrokes`, `reset()`, `resetContext()`, `reopenLastCommit()` (gõ lại dấu cho từ trước con
trỏ). Cờ: `freeMarking, simpleTelex, liveSpellCheck, quickTelex, modernTone, teencode,
contextualEnglish, bracketVowels, vniMode, collisionPrefersVietnamese`.

Hiệu năng: bảng tra compile sẵn (constexpr / mảng tĩnh), buffer cố định trên stack
(`std::array<char16_t, 32>`), **0 cấp phát** ở phím không đổi màn hình; bộ từ Anh dạng
perfect-hash/trie nằm trong `.rdata` (không nạp file).

### 3.2 Golden corpus
Dùng lại target Swift `gen-golden` (`TelexCore/Sources/GenGolden`, đã có cho Android, ~358k ca):
sinh `golden.tsv.gz`, test C++ phải khớp **100%**. Mỗi lần sửa engine Swift: `swift run
gen-golden` → port → `ctest` xanh. CI chạy cả ba (Swift, Kotlin, C++).

## 4. TIP (TSF)

### 4.1 Đăng ký
- CLSID riêng, profile **vi-VN (0x042A)**, tên hiển thị **"Tiếng Việt (VietTelex)"**, icon Vᴛ.
- Layout thay thế US (`SubstituteLayout = 0x04090409`), nhưng KHÔNG dựa hẳn vào nó (#121): phím
  TIP để app tự gõ (số, dấu câu, chế độ Anh, Direct) đi qua layout của thread; nếu đó là layout
  "Vietnamese" gốc (1→ă…) thì TIP nuốt phím và tự gõ ký tự US (SendInput Unicode) — chỉ phím
  layout gõ khác US, chỉ trong ô nhận chữ, không trong game/app "off"/secure desktop
  (`keymap.h` `shouldRetypeAsUs`, `TextService::retypeAsUs`).
- Category: `GUID_TFCAT_TIP_KEYBOARD`, `GUID_TFCAT_TIPCAP_UIELEMENTENABLED`,
  `GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT` (UWP/Store/Start/Search), `GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT`,
  `GUID_TFCAT_TIPCAP_SECUREMODE` (hộp thoại UAC/lock screen: chạy chế độ tối thiểu, không đọc
  settings/từ điển người dùng), `GUID_TFCAT_TIPCAP_COMLESS` (nếu áp dụng).
- DLL cài vào `%ProgramFiles%\VietTelex\` (x64/ARM64) và `%ProgramFiles(x86)%\VietTelex\` (x86);
  ACL đọc/thực thi cho `ALL APPLICATION PACKAGES` + `ALL RESTRICTED APPLICATION PACKAGES`
  để process AppContainer nạp được.

### 4.2 Luồng gõ
- `ITfKeyEventSink::OnTestKeyDown/OnKeyDown`: chỉ ăn phím chữ/số (VNI)/dấu Telex khi đang ở chế độ
  Việt và ô nhập không phải mật khẩu; Ctrl/Alt/Win + phím → passthrough + `reset()`.
- **Chế độ mặc định: composition không gạch chân.** Mở `ITfComposition` cho từ đang gõ, gán
  display attribute `TF_DISPLAYATTRIBUTE` với `lsStyle = TF_LS_NONE` (không gạch chân, không nền),
  mỗi phím `SetText` lại cả range bằng `composed`. Ranh giới từ (space, dấu câu, Enter, click,
  mũi tên) → `commitBoundary` → `EndComposition`. Ưu điểm: một nguồn sự thật, app nhận text cuối,
  autocomplete/undo không bị vỡ bởi backspace giả.
- **Chế độ in-place (theo app)**: không composition, sửa trực tiếp range trước con trỏ
  (`ITfRange::ShiftStart(-n)` + `SetText`) — dùng khi app vẽ composition xấu hoặc xử lý sai
  (tương đương đường replacementRange bên macOS). Học/ghi đè theo app (§5).
- **Gõ lại từ trước con trỏ** (`reEditWord`, mặc định bật): con trỏ đứng ngay sau một từ và gõ
  phím dấu → đọc lại từ qua `ITfRange::GetText`, `reopenLastCommit`/seed engine rồi áp dấu.
- Theo dõi con trỏ bằng `ITfTextEditSink::OnEndEdit` + `ITfThreadMgrEventSink`; selection đổi từ
  ngoài (click, phím điều hướng, app tự sửa) → `reset()` không chèn gì.
- Input scope `IS_PASSWORD / IS_PRIVATE / IS_NUMBER / IS_TELEPHONE_*` → passthrough (literal).
  `IS_EMAIL_*`, `IS_URL` → passthrough mặc định (như macOS với ô không autocorrect).

### 4.3 Chuyển Việt ↔ Anh
- Trong TIP: phím tắt chuyển mặc định **Ctrl+Shift** (giống thói quen của các bộ gõ quen thuộc), đổi được
  (Alt+Z, Ctrl+Space, Win+Space dành cho hệ thống). Đăng ký bằng
  `ITfKeystrokeMgr::PreserveKey`. Trạng thái lưu **theo từng app** (exe name), như macOS nhớ theo
  bundle ID.
- Chỉ báo: nút **Language Bar / system tray input indicator** (`ITfLangBarItemButton`) hiện **V**
  / **E** (hoặc icon Vᴛ / chữ E theo tuỳ chọn `menuIcon`), click = đổi, chuột phải = menu (Cài
  đặt, bảng mã, kiểu gõ Telex/VNI, Kiểm tra cập nhật, Thoát chế độ Việt).

## 5. Tương thích ứng dụng

### 5.1 Chính sách theo app (tương đương macOS `manualAppModes` / `fallbackApps`)
Mỗi exe có một mode: `composition` (mặc định) · `inPlace` · `hookFallback` · `off` (luôn Anh).
Bảng mặc định cài sẵn (JSON trong DLL) + user ghi đè trong Cài đặt → tab **Ứng dụng**.

### 5.2 Ma trận phải chạy (test tay mỗi release, §12)
Notepad (Win11), WordPad/Word, Excel (ô + thanh công thức), PowerPoint, Outlook (soạn + tìm),
OneNote, Chrome/Edge/Brave/Firefox (ô địa chỉ có autocomplete, form, Google Docs, Sheets),
Electron (VS Code, Slack, Discord, Teams mới, Zalo PC, Messenger, Notion, Obsidian), Telegram
Desktop, Windows Terminal (PowerShell, cmd, WSL bash — giữ autocomplete shell), conhost cũ,
Explorer (đổi tên, ô tìm), Start/Windows Search, Settings, UWP/WinUI (Mail, Sticky Notes),
app chạy quyền Admin, Remote Desktop / AnyDesk (client), JetBrains IDE (Java), Qt app,
game DirectX (nên tự `off`). Kiểm: không nhân đôi chữ, không mất dấu, backspace đúng,
auto-restore đúng, không gạch chân, undo một bước ra từ gốc.

### 5.3 Hook dự phòng (`hookFallback`)
Cho app không hỗ trợ TSF tử tế (một số app Java/Qt cũ, game, RDP client): `VietTelex.exe` bật
`WH_KEYBOARD_LL` **chỉ khi app đó ở foreground**, engine chạy trong process app, xuất bằng
`SendInput` (`KEYEVENTF_UNICODE`, backspace dùng VK_BACK), đánh dấu `dwExtraInfo` để bỏ qua
phím tự sinh, có breaker chống cascade (bài học macOS 1.2.1: synthetic-event cascade treo bàn
phím). Mặc định tắt; user bật theo app. Cửa sổ đích quyền cao hơn VietTelex.exe: xem §10.1.

**Cửa sổ của hook và cửa sổ đang ở trước (#225, từ 2.0.7)** — áp dụng cho hook dự phòng, chế độ
Direct và bản portable. Hook chỉ gửi chữ khi cửa sổ foreground đúng là cửa sổ mà luồng giao diện
đã báo cho nó (`injectionAllowed`). Mỗi lần có `EVENT_SYSTEM_FOREGROUND`, **một** cửa sổ được
đánh giá cho mọi thứ (mô tả ứng dụng, mức quyền, cửa sổ giao cho hook): cửa sổ đang ở trước lúc
xử lý sự kiện; chỉ khi không có cửa sổ nào ở trước (việc kích hoạt còn dang dở) mới lấy cửa sổ
của sự kiện. Trước đây ứng dụng được mô tả theo cửa sổ của sự kiện còn cửa sổ giao cho hook lấy
theo `GetForegroundWindow()`: sau Alt+Tab trên Windows 11 hook gõ trong trình duyệt nhưng mang
mô tả của `explorer.exe`, và khi không có cửa sổ foreground thì hook bị tắt ở một cửa sổ bình
thường. Sau mỗi lần cập nhật 250 ms và 1 giây, ở mỗi phím đầu từ và ở bước kiểm tra trước khi
gửi, hook so cửa sổ thật với cửa sổ của mình; lệch thì phím đó đi qua nguyên vẹn và luồng giao
diện đánh giá lại cửa sổ đang ở trước với đủ các bước của một lần đổi foreground (chế độ theo
app, ô mật khẩu, nhường bàn phím tiếng Việt khác, UIPI); có giới hạn tần suất. Trước đây lệch
là hook bỏ mọi lần sửa chữ cho tới khi người dùng chuyển cửa sổ khác rồi quay lại. Từ đang gõ
dở giữ nguyên như đã gõ, các từ sau gõ bình thường; chữ sửa của một từ gõ ở cửa sổ khác không
bao giờ được gửi sang cửa sổ mới. Nhật ký gỡ lỗi ghi handle cửa sổ (hex), không ghi phím hay
chữ. Chi tiết: windows/README.md.

**Hook trong cửa sổ của chính VietTelex (#225, từ 2.0.7)** — bản portable gõ trong cửa sổ của
mình bằng hook (ô tìm kiếm của Cài đặt, ô gõ thử ở màn hình chào: không có TIP). Trước đây ở
đó không gõ được dấu (`a6n` vẫn là `a6n`): Windows không gọi hook bàn phím mức thấp của một tiến
trình cho phím đi vào cửa sổ của chính tiến trình đó khi tiến trình đang đọc Raw Input từ bàn
phím, mà Raw Input luôn được đăng ký khi hook gõ. Nay khi hook gõ trong cửa sổ của mình thì tắt
Raw Input; Ctrl+Shift ở đó đọc từ hook. Nơi khác và bản cài đặt (TIP gõ trong cửa sổ của
VietTelex, hook đứng ngoài) không đổi; cửa sổ của VietTelex vẫn luôn là Unicode khi bật TCVN3.
Nhật ký gỡ lỗi ghi lý do một phím đi qua mà không được gõ dấu (một dòng cho mỗi lý do và cửa
sổ, không ghi phím).

**Ô nhận phím đúng như đã gõ trong cửa sổ của VietTelex (từ 2.0.8)** — chỉ ô tên chương trình /
trang web ở Cài đặt → Ứng dụng (`notepad.exe`, `zalo.me`) nhận phím nguyên vẹn; bản 2.0.7 biến
`notepad.exe` thành `notepad.ễ`. Cửa sổ tự đánh dấu ô bằng thuộc tính
`VietTelex.AsTyped` (giá trị = mã tiến trình của chính cửa sổ đó; dấu do tiến trình khác đặt
không có nghĩa): TIP xếp ô đó vào loại Literal như ô chỉ đọc, hook của bản portable để phím đi
qua như ở ô mật khẩu. Vẫn gõ tiếng Việt: ô tìm cài đặt, cả hai ô của gõ tắt ("gõ" và "thành" —
ô "gõ" vẫn gõ có dấu như trước, `ddc` ra `đc`), ô gõ thử ở màn hình chào. Các mục còn lại của Cài đặt là công tắc, danh sách chọn và nút (phím tắt chuyển
Việt/Anh là danh sách chọn, không phải ô gõ); hộp chọn tệp là hộp thoại của Windows.

**Ô khác bị huỷ giữa chừng không làm mất từ đang gõ (từ 2.0.8)** — bấm thẳng từ ô "Nội dung" của
gõ tắt sang ô tìm kiếm của Cài đặt rồi gõ `gox tawts` ra `gotát` (bản 2.0.7 cũng vậy): chữ cái
đầu làm trang được dựng lại, ô vừa rời bị huỷ, Windows báo "context bị gỡ" và TIP bỏ từ đang gõ
với **mọi** thông báo như vậy trên luồng. Nay chỉ bỏ từ khi thay đổi nằm ở đúng nơi đang gõ
(context của phím vừa gõ, của ô, của composition, hoặc context mới đè lên tài liệu đang focus);
context của ô khác bị gỡ thì từ giữ nguyên. Lõi: `ime/core/app_policy.h`
`contextChangeConcernsTyping`.

**Đổi bàn phím đi rồi về trong lúc hook đang gõ thay TIP (từ 2.0.8)** — việc "nhường ô cho hook"
có hai bên cùng nhớ: TIP ("tôi đã xin") và hook ("TIP đã xin tôi"). Win+Space sang bàn phím khác
rồi về không sinh ra lần đổi focus nào, nên TIP tự kết thúc lời xin ngay lúc bị tắt (và lần nữa
lúc được bật lại nếu còn sót), **ở cả hai bên**: quên ở phía mình và báo hook thôi
(`handoverEndsWithoutFocusChange`); chỉ báo khi cửa sổ của luồng đó đang ở trước — không ở trước
thì hook đã tự bỏ lúc đổi cửa sổ, thứ nó đang giữ là của cửa sổ khác. Ô được xét lại từ đầu ở từ
kế tiếp như sau một lần đổi focus (các chốt theo focus cũng xoá: `resetFieldLatches`). Bản
2.0.4–2.0.7 chỉ quên ở phía TIP: trong Edge, gõ ở thanh địa chỉ, Win+Space sang ENG rồi về, bấm
vào một ô văn bản của trang ⇒ TIP và hook cùng gõ mọi từ (`tiếng viet đduog…`) cho tới khi đổi
cửa sổ.

### 5.4 Bản cài gõ bằng hook ở mọi ứng dụng (`hookTyping`)

Bản cài có thể gõ như bản portable: hook bàn phím mức thấp của VietTelex.exe nuốt phím, giữ từ
đang gõ trong phiên của mình rồi gửi Backspace + chữ (`KEYEVENTF_UNICODE`) trong một lượt
`SendInput`, ở mọi ứng dụng, không qua TIP. Cùng engine, cài đặt, gõ tắt, chế độ theo app và
phím chuyển Việt/Anh (Ctrl+Shift, bấm biểu tượng khay) như bản portable, vì dùng chính đường
code đó (`app/core/hook_mode.h`; các nhánh `hookTyping()` thay cho `portableMode()` ở những chỗ
quyết định việc gõ, nơi lưu cài đặt không đổi).

- **Vì sao:** ở máy mà dịch vụ nhập văn bản của Windows (TSF) không chạy trong phiên, TIP không
  bao giờ được nạp vào ứng dụng: cài xong, cửa sổ mở được, nhưng `tieengs` vẫn là `tieengs`. Gặp
  lần đầu trên một nhân NT chạy ở user mode (thiếu phần IMM của win32k, không có ctfmon). Bản
  portable 2.0.8 gõ được ở đó; bản cài thì không.
- **Cài đặt:** Cài đặt → Chung → Hỗ trợ → "Gõ bằng hook bàn phím": Tự động (mặc định) / Bật /
  Tắt (registry `hookTyping` = `auto` / `on` / `off`; bản portable không có dòng này).
  - *Tự động:* hook chỉ gõ ở mọi nơi khi TSF không chạy được: VietTelex.exe ở window station
    tương tác, `GetSystemMetrics(SM_IMMENABLED)` bằng 0 **và** cửa sổ của luồng giao diện không
    có cửa sổ IME mặc định (`ImmGetDefaultIMEWnd`). Đo một lần lúc khởi động. Trên Windows có
    TSF chạy bình thường thì không có gì thay đổi: TIP gõ, hook chỉ gõ ở app Direct / hook.
  - *Bật:* như bản portable trên mọi Windows. Hook đứng ngoài ở cửa sổ đang dùng bàn phím tiếng
    Việt (kể cả bàn phím VietTelex đã cài), nên không bao giờ bỏ dấu hai lần; muốn hook gõ thì
    chọn bàn phím tiếng Anh của Windows. Ở chế độ này VietTelex không tự thêm / chọn mình trong
    danh sách bàn phím lúc khởi động.
  - *Tắt:* chỉ TIP, bất kể đo được gì.
- **Xem quyết định:** đầu nhật ký gỡ lỗi có dòng `# input mode:`; `VietTelex.exe --input-mode
  <file>` ghi đúng dòng đó ra file rồi thoát (chỉ đọc).
- **Giới hạn (như bản portable):** không gõ được vào cửa sổ có quyền cao hơn (UIPI: tiến trình
  hook phải chạy quyền ít nhất bằng, xem §10.1) và màn hình bảo mật (UAC, màn hình khoá); game
  và ứng dụng đọc raw input hoặc từ chối phím giả lập thì không nhận; ô mật khẩu Win32 cổ điển
  (`ES_PASSWORD`) được để yên, ô mật khẩu của trình duyệt / UWP thì hook không nhìn thấy; không
  có gạch chân, gợi ý cạnh con trỏ, gợi ý từ (của TIP).

## 6. Bảng mã & đầu ra
- Mặc định **Unicode dựng sẵn (NFC)**. Chuyển mã chỉ ở tầng xuất, engine luôn Unicode. Chưa làm:
  gõ ra Unicode tổ hợp (NFD), gõ ra VNI Windows (chuyển văn bản có sẵn sang VNI Windows: §6.2).

### 6.1 TCVN3 (ABC) — chỉ bản Windows (12/2026)
Cho game và phần mềm cũ vẽ chữ bằng phông `.Vn` (.VnTime, .VnArial…). Cài đặt → Gõ phím → Tuỳ
chọn thêm → **Bảng mã**: Unicode (mặc định) / TCVN3 (ABC). Khoá `outputTcvn3` (bit 35 của
snapshot), áp dụng cho mọi ứng dụng.

- **Bảng** (`ime/core/tcvn3.h`): TCVN 5712:1993 VN3 — 67 chữ thường và 7 chữ hoa Ă Â Ê Ô Ơ Ư Đ
  (0xA1…0xA7). Mỗi chữ tiếng Việt đi ra là ký tự có mã đúng bằng byte đó (U+00A1…U+00FE);
  ASCII giữ nguyên; luôn một đơn vị cho một chữ nên số lần xoá lùi không đổi. **Chữ hoa có
  dấu thanh không có mã**: gửi mã chữ thường, người dùng chọn phông chữ hoa (.VnTimeH) — đúng
  quy ước của bảng mã này. Ví dụ `tiếng Việt` = t i D5 n g · V i D6 t; `ĐƯỜNG` = A7 A6 EA N G.
- **Chỗ chuyển mã**: `TypingSession` tự bọc sink nó nhận bằng `Tcvn3Sink` (`tcvn3_sink.h`) khi
  `SessionOptions::tcvn3` bật — ghi thì mã hoá, đọc thì giải mã — nên TIP (TSF), hook
  (`SendInput`) và bản portable dùng chung một đường. Phiên gõ vẫn làm việc bằng Unicode, và
  chỉ giữ chữ ở dạng "đọc lại được" (chữ hoa có dấu → chữ thường) để mọi phép so với màn hình
  là chính xác; engine vẫn giữ đúng hoa/thường của từ đang gõ.
- **Đọc lại**: kiểm tra chữ vừa gõ, ⌫ quay lại từ vừa gõ, hoàn tác khôi phục tiếng Anh, mang từ
  sang ô khác: chính xác (so sánh ở dạng đã giải mã, hoặc phát lại từ phím). "Sửa dấu từ đã
  gõ" đọc từ trước con trỏ: hoa/thường của chữ có dấu được suy từ các chữ còn lại
  (`resolveCase`: `việt`, `Việt`, `VIỆT`, `ÁO` rõ ràng); không suy được (`Từ`/`TỪ`, `ấn`/`Ấn`)
  thì **không sửa**, phím đó là chữ thường như mọi khi. Chữ Unicode có sẵn trong ô không phải
  mã TCVN3 nên phép sửa tại chỗ bị từ chối, không ghi đè sai.
- **Tạm tắt khi bật TCVN3** (`tcvn3::featuresFor`): gợi ý cạnh con trỏ, gợi ý từ (kèm học từ),
  "Tự sửa từ phía trước" và "Đoán từ trùng theo tần suất" — các phần này tự đọc chữ quanh con
  trỏ như Unicode. Gõ tắt vẫn chạy và phần bung ra cũng được chuyển mã. **Công cụ văn bản
  không chuyển mã** (không biết vùng chọn ở ứng dụng khác đang là bảng mã nào). Màn hình đăng
  nhập luôn Unicode, **cửa sổ của chính VietTelex (Cài đặt) cũng vậy** (`tcvn3::appliesTo`):
  gõ tắt, tên ứng dụng, ô tìm kiếm nhập ở đó phải là Unicode.
- **Cửa sổ ANSI** (`!IsWindowUnicode`): TIP vẫn không gõ ở đó; khi bật TCVN3 nó nhường ô cho
  hook (`ansiWindowGoesToHook`). Windows đổi ký tự gõ vào cửa sổ ANSI theo code page của
  **layout bàn phím** đang dùng, không theo ngôn ngữ nhập (đo trên Windows 11, 12/2026:
  `04090409` và `0409042A` — bàn phím VietTelex, layout US — đều 1252; layout tiếng Việt
  `042A042A` là 1258, sai 12 mã của TCVN3; tiếng Nga 1251). `tcvn3::ansiLanguageOfKeyboard`
  lấy ngôn ngữ của layout từ handle bàn phím, hook gửi, với mỗi byte, đúng ký tự mà code page
  đó giải ra byte ấy (`tcvn3::AnsiMap`) — cửa sổ nhận nguyên byte TCVN3. Không kiểm tra chữ
  dội lại ở các cửa sổ này. Đổi bàn phím đi rồi về (Win+Space) thì TIP xin hook lại từ đầu
  (`handoverAskStands`; từ 2.0.8 lời xin cũ kết thúc ở cả hai bên, xem §5.3).
- **Giới hạn**: game đọc phím thô (DirectInput, `GetAsyncKeyState`) không gõ được bằng bộ gõ
  nào; ứng dụng không có TSF cần chế độ hook theo app (§5.3) hoặc bản portable. Bật TCVN3 thì
  ứng dụng Unicode hiện chữ sai — đây là cài đặt chung, chưa có ngoại lệ theo app.

### 6.2 Chuyển mã clipboard — chỉ bản Windows (12/2026, GitHub #235)
Cho người làm bản vẽ (AutoCAD, Tekla, MicroStation) với phông chữ cũ: đổi văn bản **đang ở
clipboard** giữa **Unicode**, **TCVN3 (ABC)** và **VNI Windows**, cả sáu chiều (cũ ↔ cũ đi qua
Unicode). Bảng mã nguồn mặc định là **Tự nhận** (từ 2.0.6): đoán từ chính văn bản, không chắc thì
không chuyển. Không liên quan tới đường gõ: không TIP nào đọc ba khoá bên dưới, không có gì
chạy theo từng phím.

- **Bộ chuyển** (`ime/core/charset_convert.h`, thuần, test `charset_*`): văn bản bảng mã cũ được
  giữ đúng như Windows giữ — mỗi byte là ký tự U+00xx (Windows-1252). Unicode vào ở dạng dựng
  sẵn hay tổ hợp đều được (chữ + dấu rời được ghép trước), ra luôn dựng sẵn. Ký tự không có trong
  bảng (ASCII, số, dấu câu, xuống dòng, tab, chữ nước khác, emoji) đi qua nguyên vẹn; không bao
  giờ mất ký tự.
  - **TCVN3**: dùng lại đúng bảng của phần gõ (`tcvn3.h`, §6.1), không có bảng thứ hai. Chữ hoa
    có dấu thanh không có mã ⇒ ghi mã chữ thường (phông .VnTimeH hiện thành chữ hoa); chuyển
    ngược thì ra chữ thường: `VIỆT` → `V I D6 T` → `VIệT`. Ă Â Ê Ô Ơ Ư Đ (A1…A7) giữ được.
  - **VNI Windows**: chữ gốc + một ký tự dấu. Dấu của chữ hoa: huyền D8, hỏi DB, ngã D5, sắc D9,
    nặng CF; mũ C2 (+ huyền C0, hỏi C5, ngã C3, sắc C1, nặng C4); trăng CA (+ C8, DA, DC, C9,
    CB); chữ thường = +0x20. Một ký tự: Đ D1/F1, Ơ D4/F4, Ư D6/F6 (rồi thêm dấu thanh), Ì CC/EC,
    Í CD/ED, Ỉ C6/E6, Ĩ D3/F3, Ị D2/F2, Ỵ CE/EE. Nguồn: bảng "VNI Encoding (Windows/Unix)" của
    Wikipedia, đối chiếu từng chữ trong 134 chữ với bảng mã tham chiếu mà trang đó dẫn (bảng
    đầy đủ nằm trong `ime/tests/charset_convert_tests.cpp`). Ỵ/ỵ: bảng tham chiếu ghi cả dạng
    `Y`+CF / `y`+EF — khi đọc nhận cả hai, khi ghi dùng CE/EE.
  - **Chọn nhầm nguồn**: nguồn là bảng mã cũ mà dòng nào có ký tự chỉ Unicode mới có (ă đ ĩ ũ ơ
    ư, khối U+1EA0…U+1EF9, dấu rời) thì dòng đó đã là Unicode ⇒ để nguyên (xét từng dòng, nên văn
    bản lẫn hai loại vẫn chuyển được phần cũ). Dòng Unicode chỉ có chữ như `có`, `bà` thì không
    phân biệt được với bảng mã cũ ⇒ vẫn bị chuyển (ra chữ sai, không mất gì). Nhầm giữa TCVN3
    và VNI: ra chữ sai, đủ ký tự, không treo. (Đây là khi tự chọn nguồn; Tự nhận thì không
    chuyển những trường hợp này.)
- **Tự nhận bảng mã nguồn** (`charset::detectEncoding`, thuần, test `charset_detect_*`). Hợp
  đồng: **không bao giờ trả một bảng mã sai với mức "chắc"**; văn bản không đủ nói lên điều gì
  thì trả "không chắc" và không có gì bị chuyển.
  - *Cách đọc*: cắt văn bản thành từ (dãy chữ ASCII và ký tự U+00A1…U+00FF — chỉ những ký tự
    đó mới có thể là mã cũ). Chỉ xét từ có ít nhất một ký tự U+00A1…U+00FF **và dài từ hai ký
    tự**: từ toàn ASCII giống nhau ở mọi bảng mã; một ký tự đứng riêng thì là ký hiệu cũng
    nhiều như là chữ (`Ø` trong `Ø100`, `×`, `°`). Mỗi từ được đọc ba lần — coi là Unicode, là
    TCVN3, là VNI Windows — và mỗi lần đọc là **đúng** (hợp lệ ở bảng mã đó *và* ra đúng một âm
    tiết tiếng Việt), **sai** (có mã bảng đó không có, dấu VNI không đứng sau nguyên âm nó đặt
    được, hoặc không ra âm tiết), hay **trung tính** (chữ viết tắt toàn hoa có Đ như `QĐ`,
    `HĐND`; với Unicode còn có ký hiệu kỹ thuật `µm`, `°C`, `m²`, `N·m`, `m×n`).
  - *Âm tiết* (`isVietnameseSyllable`) chặt hơn bảng của bộ gõ ở ba điểm, vì chữ đọc nhầm bảng
    mã rất hay "gần đúng": (1) phụ âm đầu + vần + thanh theo đúng bảng của bộ gõ
    (`SyllableValidator`, gọi chỉ-đọc); (2) **dấu thanh đặt đúng chữ** theo chính tả, kiểu cũ
    hay mới (`hòa`/`hoà`, `thủy`/`thuỷ`) — `má` ở VNI đọc như Unicode là `maù`, đủ vần đủ thanh
    nhưng dấu nằm sai chữ; (3) chữ hoa có nghĩa: toàn thường, hoa chữ đầu, hoặc toàn hoa. Đọc
    từ TCVN3 thì bỏ qua hoa/thường của chữ có dấu thanh (`VIệT` là `VIỆT`).
  - *Phán quyết*, theo thứ tự:
    1. **Bảng mã cũ, chắc** khi với bảng đó (và không với bảng cũ kia): số từ sai ≤ ¼ số từ
       đúng; số từ "sai ở bảng này mà đúng ở bảng kia" cũng ≤ ¼; có ít nhất một từ đúng ở bảng
       này mà sai ở bảng kia; và bằng chứng chống Unicode đủ mạnh — **một** từ sai với Unicode
       mà có từ hai chữ Việt trở lên (`®­êng` = đường), hoặc **hai** từ đúng, ít nhất một từ sai
       với Unicode, giữa chúng có hai mã khác nhau và các từ sai với Unicode dài tổng cộng từ
       hai chữ sau chữ đầu (`Tû lÖ` = Tỷ lệ). Một chữ có dấu trong một từ (`ViÖt`, `où`) không
       bao giờ đủ.
    2. Dòng có ký tự chỉ Unicode mới có là Unicode, và không làm bằng chứng cho phần còn lại.
       Phần còn lại đạt (1) ⇒ **văn bản lẫn**: trả bảng mã cũ kèm cờ `mixed`. Không đạt ⇒
       **Unicode, chắc**.
    3. **Unicode, chắc** khi mọi từ xét đều đúng/trung tính với Unicode, có ít nhất một từ
       đúng, và không bảng cũ nào "đọc được cả văn bản mà ra chữ khác" (`bà`, `tôi là`,
       `Bê tông mác 250`; `quý`, `kính` — ở bảng cũ vẫn là chính các ký tự đó).
    4. Còn lại: **không chắc** — văn bản đọc ở bảng cũ cũng xuôi như ở Unicode (`có` = TCVN3
       `cú` = VNI `cĩ`; `chó ý` = TCVN3 `chú ý`; `hoà bình` = VNI `hồ bình`), lẫn cả TCVN3 và
       VNI, tiếng nước khác (`déjà vu`, `Größe`, `señor`), ký hiệu (`Ø100`, `45°`, `±0.00`,
       `2×4`), toàn ASCII, rỗng.
  - *Vì sao không chỉ đếm "âm tiết hợp lệ"* (cách đơn giản hơn): chữ VNI đọc như Unicode và
    chữ Unicode Latin-1 đọc như TCVN3 rất hay ra âm tiết đủ vần đủ thanh (`maù`, `cú`), nên
    chỉ đếm sẽ hoặc nhầm, hoặc phải đòi nhiều từ tới mức nhãn bản vẽ 2–3 từ không bao giờ nhận
    được. Vị trí dấu thanh + hoa/thường + "từ này bảng kia có đọc được không" cho phép nhận
    nhãn ngắn mà vẫn không nhầm.
  - *Đo* (test in ra mỗi lần chạy; 280 cụm từ thật: nhãn bản vẽ, khung tên, tên riêng, tiêu đề
    toàn hoa, số + đơn vị, câu thường — viết bằng Unicode rồi chuyển sang từng bảng mã):

    | Độ dài | Số cụm | TCVN3 nhận chắc | VNI nhận chắc | Unicode nhận chắc |
    |---|---|---|---|---|
    | 1 từ | 58 | 29% | 29% | 86% |
    | 2–3 từ | 92 | 72% | 71% | 92% |
    | từ 4 từ | 130 | 100% | 99% | 100% |

    Nhận **sai: 0** trên cả 840 lượt. Bộ âm (103 mẫu: tiếng Anh, Pháp, Đức, Tây Ban Nha, Bồ
    Đào Nha, Ý, Bắc Âu, ký hiệu bản vẽ và đơn vị, rỗng, khoảng trắng): **0** mẫu bị nhận là
    bảng mã cũ (101 không chắc, 2 là Unicode). Test giữ sàn 97% / 65% / 15% cho bảng cũ.
  - *Giới hạn đã biết*: một từ chỉ có một chữ có dấu (`Việt`, `Việt Nam`, `Cột C1`) không bao
    giờ đủ ⇒ "không chắc", người dùng tự chọn nguồn. Chữ TCVN3 một ký tự (`ë` = ở) không được
    tính. Hai–ba từ tiếng nước khác mà **mọi** từ có dấu tình cờ đều là âm tiết TCVN3 với hai
    mã khác nhau (ví dụ ghép từ Bắc Âu `män gå` = TCVN3 `mọn gồ`) thì bị nhận là TCVN3 —
    không phân biệt được ở độ dài đó mà không bỏ luôn nhãn hai từ như `Tû lÖ`; câu thật có
    thêm từ khác thì không bị.
  - *Cỡ*: tuyến tính, không cấp phát, không bảng dựng lúc chạy, không biến toàn cục có hàm
    dựng. Chỉ xem **262.144 ký tự đầu** (`kDetectMaxUnits`, lùi về ranh giới từ) — đủ để quyết
    định cho cả văn bản; 1 triệu ký tự: dưới 10 ms.
  - *Dùng thế nào* (`convertClipboardText(in, ConvertChoice, …)`): chắc ⇒ chuyển từ bảng mã
    nhận được sang đích, dòng kết quả nêu tên nó. Nhận được đúng bảng mã đích ⇒ không làm gì,
    báo "Văn bản đã là …, không cần chuyển." Không chắc ⇒ không đoán, không ghi, báo "Không
    nhận ra bảng mã nguồn, hãy tự chọn." (toàn ASCII thì vẫn là "Không có chữ nào cần
    chuyển."). **Văn bản lẫn** chỉ được quyết định trên cả văn bản: dòng Unicode + dòng bảng
    cũ, đích là Unicode ⇒ chuyển các dòng cũ (dòng Unicode đã đúng, bộ chuyển vốn để nguyên
    từng dòng như vậy); đích là bảng mã cũ ⇒ "không nhận ra" (không có một nguồn duy nhất
    nào cho ra kết quả đúng cho mọi dòng). Không có chuyển "mỗi dòng một nguồn".
- **Clipboard** (`app/src/convert_clipboard.cpp`; quyết định ở `app/core/convert_logic.h`, test
  `convert_*`): mở clipboard (bận thì thử lại 10 lần × 20 ms), đọc `CF_UNICODETEXT`, chuyển,
  rồi `EmptyClipboard` + ghi lại `CF_UNICODETEXT` — giữ clipboard mở từ lúc đọc tới lúc ghi.
  **Mọi định dạng khác của lần chép đó (RTF, HTML, ảnh…) bị bỏ** vì chúng vẫn mang chữ cũ ⇒
  không giữ định dạng; giao diện và HDSD nói rõ. Không có chữ nào đổi (không có văn bản, toàn
  ASCII, đã là Unicode), clipboard bận, hoặc dài quá 8 triệu ký tự (từ chối, không cắt) ⇒
  **không ghi gì**, clipboard giữ nguyên. Bộ nhớ cho kết quả được cấp trước khi xoá clipboard.
- **Không chuyển kết quả của chính mình lần nữa**: bấm phím tắt (hay nút Chuyển) hai lần thì lần
  hai sẽ coi kết quả lần một là văn bản nguồn — `có` → TCVN3 `cã` → `c·` — mà vẫn báo thành
  công. Nên sau mỗi lần ghi, nhớ lại (`ConvertMemory`, chỉ trong bộ nhớ): số thứ tự clipboard
  ngay sau khi ghi (`GetClipboardSequenceNumber`, Windows tăng ở mọi thay đổi), chiều vừa
  chuyển, độ dài + hash của văn bản đã ghi. Lần sau, đọc số thứ tự khi đang mở clipboard: nếu
  vẫn đúng số đó và đúng văn bản đó thì clipboard chắc chắn đang ở bảng mã **đích** của lần
  trước ⇒ chỉ chuyển khi bảng mã **nguồn** đang chọn chính là bảng mã đó (chuyển ngược lại sau
  khi Đảo chiều, hoặc chuyển tiếp sang bảng mã thứ ba); nguồn khác ⇒ không ghi gì, báo
  "Clipboard đang chứa kết quả vừa chuyển." Chép bất cứ thứ gì (kể cả đúng đoạn đó) là số thứ
  tự đổi ⇒ chuyển như thường. Windows trả 0 (không biết) ⇒ không chặn. Quyết định ở
  `convertClipboardText(in, dir, out, last, sequenceNow)`, test
  `convert_never_converts_its_own_result_again`. Không timer, không luồng, không lắng nghe
  clipboard. **Với Tự nhận** (`convert_auto_never_converts_its_own_result_again`): clipboard
  còn giữ kết quả của mình thì bảng mã của nó **đã biết** (đích của lần trước) ⇒ không đoán
  lại: đích đang chọn vẫn là bảng đó ⇒ không ghi gì, báo "Clipboard đang chứa kết quả vừa
  chuyển."; đích khác ⇒ chuyển từ bảng đó — Unicode → TCVN3, đổi đích sang Unicode, chuyển
  lần nữa là ra lại văn bản gốc, kể cả đoạn ngắn mà nội dung không đủ để nhận (`chú ý` →
  `chó ý` → `chú ý`). Lần chuyển được nhớ với nguồn là bảng mã đã nhận. *Không làm* (khi tự
  chọn nguồn): nghi ngờ lựa chọn của người dùng từ nội dung — nguồn chọn tay luôn được làm
  đúng như chọn.
- **Giao diện**: Cài đặt → Gợi ý & công cụ → nhóm **Chuyển mã** (dưới Công cụ văn bản; có cả ở
  bản portable): Bảng mã nguồn (**Tự nhận** — mặc định — rồi Unicode, TCVN3 (ABC), VNI Windows;
  khi đang Tự nhận có dòng chú thích "Nhận Unicode, TCVN3 hay VNI Windows từ chính văn bản.
  Không chắc thì không chuyển."), Bảng mã đích (dòng chú thích theo chiều đang chọn: chữ hoa của
  TCVN3, phông VNI, hoặc Unicode — luôn nói về kết quả), Đảo chiều, **Chuyển văn bản trong clipboard** (dòng chú thích là kết quả
  lần vừa chạy: "Đã chuyển N ký tự." — N = số chữ tiếng Việt đã đổi mã, tách hàng nghìn theo
  ngôn ngữ (200.000 / 200,000), "Clipboard không có văn bản.", "Văn bản đã là Unicode, không
  cần chuyển."…; với Tự nhận: "Đã nhận TCVN3 (ABC), chuyển N ký tự.", "Văn bản đã là VNI
  Windows, không cần chuyển.", "Không nhận ra bảng mã nguồn, hãy tự chọn."), Phím tắt chuyển
  mã. Hai ô chọn không
  bao giờ cùng một bảng mã: chọn bảng mã của ô kia thì hai ô đổi chỗ. **Khi nguồn là Tự nhận**
  (`ConvertChoice`, test `convert_auto_pickers`, `convert_auto_settings_rows`): ô đích chọn
  được cả ba bảng mã và chỉ đổi đích; **dòng Đảo chiều không hiện** (không có hai bảng mã để
  đổi chỗ; tìm "đảo chiều" thì dẫn tới ô Bảng mã nguồn); đổi nguồn từ Tự nhận sang một bảng mã
  thì đích giữ nguyên, trừ khi chọn đúng bảng mã đang là đích — khi đó đích về Unicode (nguồn
  Unicode thì đích về TCVN3); đổi từ một bảng mã về Tự nhận thì đích giữ nguyên. Tìm được bằng
  "chuyển mã", "convert", "clipboard", "vni windows", "autocad", "tự nhận", "auto-detect".
- **Menu khay**: mục **Chuyển mã clipboard: Tự nhận → TCVN3 (ABC)** (cùng điều kiện với Công cụ
  văn bản: `textToolsInMenu`) chạy luôn chiều đang chọn — việc lặp lại là chép → chuyển → dán,
  còn Cài đặt đã có ngay trong menu đó.
- **Phím tắt** (`convertHotkey`: `off` mặc định, `ctrl-alt-m`, `ctrl-alt-f9`; `RegisterHotKey`
  id 0x5656). Tắt = không đăng ký gì: không hook, không timer, không luồng. Không có lựa chọn
  nào chứa Shift (phím bị `RegisterHotKey` nuốt nên TIP sẽ thấy Ctrl+Shift bấm rồi nhả "sạch"
  = phím chuyển Việt/Anh) hay Win, và không trùng phím tắt Thêm dấu / Chế độ game (test
  `convert_hotkey_choices`). Sau khi chạy bằng phím tắt hoặc menu khay, kết quả hiện ở ô báo
  nhỏ sẵn có (`switch_toast.h`, không lấy focus), hiện 2 giây (`kConvertToastMs`; ô báo V/E vẫn
  1 giây); không hiện khi đang chơi game toàn
  màn hình độc quyền.
- **Khoá** (chỉ registry / `settings.ini`, không nằm trong snapshot): `convertSource`
  (`auto` | `unicode` | `tcvn3` | `vni`), `convertTo` (`unicode` | `tcvn3` | `vni`); mặc định
  Tự nhận → TCVN3; giá trị hỏng, hoặc hai bảng mã trùng nhau ⇒ mặc định. `convertHotkey`.
  **Chuyển từ 2.0.5**: bản đó ghi `convertFrom=unicode` cho mọi người ở mỗi lần lưu cài đặt,
  nên giá trị ấy không nói lên là người dùng đã chọn — vì vậy nguồn được lưu dưới tên mới
  `convertSource`. Chưa có `convertSource` thì đọc `convertFrom` một lần
  (`migratedConvertSource`): `tcvn3` / `vni` (chỉ có thể do người dùng chọn) ⇒ giữ nguyên;
  `unicode` hay không có ⇒ Tự nhận. Ai đã cố ý để nguồn Unicode ở 2.0.5 cũng thành Tự nhận —
  với văn bản Unicode kết quả như cũ; khác biệt duy nhất là văn bản Unicode ngắn, mơ hồ
  (`có`) nay báo "không nhận ra" thay vì chuyển, chọn lại Unicode một lần là xong. `convertFrom`
  cũ không bị sửa hay xoá (hạ về 2.0.5 vẫn chạy như trước).

## 7. Tính năng (parity macOS 1.7.12, cùng mặc định)

| Nhóm | Tuỳ chọn (key) | Mặc định |
|---|---|---|
| Kiểu gõ | Telex / VNI (`vniMode`) | Telex |
| | Telex đơn giản — w đứng lẻ giữ w (`simpleTelex`) | tắt |
| | Bỏ dấu tự do (`freeMarking`) | bật |
| | Gõ nhanh cc→ch, nn→ng… (`quickTelex`) | tắt |
| | Bỏ dấu kiểu mới hoà/thuý (`modernOrthography`) | tắt |
| | `[` `]` → ơ ư (`bracketVowels`) | tắt |
| Chính tả | Tự khôi phục từ tiếng Anh (`autoRestore`) | bật |
| | Kiểm tra chính tả khi gõ (`liveSpellCheck`) | bật |
| | Quyết định theo ngữ cảnh (`contextualEnglish`) | bật |
| | Tự sửa từ phía trước, thử nghiệm (`retroactiveEnglish`; chỉ hiện khi `contextualEnglish` bật) | tắt |
| | Đoán từ trùng theo tần suất, thử nghiệm (`englishByFrequency`; chỉ hiện khi `contextualEnglish` bật; phép lật lại tự áp cả ở chế độ mời và trước Enter) | tắt |
| | Ưu tiên tiếng Việt khi trùng (`collisionPrefersVietnamese`) | bật |
| | Chính tả teencode (`teencode`) | tắt |
| | Gõ lại dấu cho từ trước con trỏ (`reEditWord`) | bật |
| Gõ tắt | Bảng gõ tắt (`shortcuts`), nhập/xuất file như macOS | rỗng |
| Chuyển | Phím tắt chuyển (`switchHotkey`), nhớ theo app | Ctrl+Shift |
| | Bắt đầu bằng tiếng Anh trong app mới (`startEnglish`; hồ sơ onboarding `en`) | tắt |
| Giao diện | Icon khay (`menuIcon`), ngôn ngữ UI vi/en (`uiLanguage`) | Vᴛ, vi |
| Hệ thống | Tự kiểm tra cập nhật (`autoUpdateCheck`), Debug log (`debugLogging`) | tắt / tắt |

Mặc định lấy từ `App/Sources/AppState.swift` (1.7.12); nếu macOS đổi mặc định thì Windows đổi theo.
Từ 05/11/2026 (docs/ONBOARDING-SPEC.md §4) Cài đặt gom `autoRestore`, `collisionPrefersVietnamese`,
`contextualEnglish`, `retroactiveEnglish`, `englishByFrequency`, `switchHotkey`, `startEnglish` vào
nhóm "Gõ lẫn tiếng Anh" (phần Nâng cao) và "Chuyển Việt/Anh" của trang Gõ phím (key không đổi; xem docs/SETTINGS-CLEANUP-SPEC.md).

## 8. App `VietTelex.exe`
- Win32 thuần + Common Controls v6, dark mode theo hệ thống (`DwmSetWindowAttribute`,
  `SetPreferredAppMode`), DPI-aware per-monitor v2. **Không** WinUI/WPF/.NET (runtime nặng).
  Tự khởi động (Run key HKCU) để giữ khay; tắt app vẫn gõ được (TIP độc lập).
- Cửa sổ Cài đặt, các tab giống macOS: **Kiểu gõ · Chính tả · Gõ tắt · Ứng dụng · Giới thiệu**
  (log gỡ lỗi: Giới thiệu → Chẩn đoán; chế độ in-place/hook theo app: tab Ứng dụng).
- Một instance (named mutex); lần mở thứ hai → đưa cửa sổ lên (nhường, không kill — như macOS
  `SingleInstance` "yield not kill").
- Menu khay (#225, từ 2.0.7): thứ tự là Công cụ văn bản + Chuyển mã (nếu bật) · Chế độ game,
  Khởi động cùng Windows (portable), **Ẩn biểu tượng khay** · Cài đặt, Kiểm tra cập nhật, Giới
  thiệu · **Thoát VietTelex** đứng riêng dưới vạch ngăn cuối (`app_feel.h trayMenuLayout`) — "Ẩn
  biểu tượng khay" không còn nằm sát "Thoát". Ẩn từ menu xong, ô báo nổi hiện 6 giây: "Đã ẩn biểu
  tượng khay. Hiện lại: mở VietTelex lần nữa, trang Chung." (mở VietTelex khi nó đang chạy luôn
  mở Cài đặt, cả bản cài lẫn portable; công tắc nằm ở trang Chung).

### 8.1 Trợ năng của cửa sổ Cài đặt (12/2026)

Cửa sổ tự vẽ (GDI/GDI+), nên Windows không biết gì về nó nếu không được báo. Quy ước:

- **Trình đọc màn hình (UI Automation).** Mọi thứ người dùng thao tác được là một cửa sổ con có
  tiêu điểm bàn phím và trả lời `WM_GETOBJECT` bằng một provider nhỏ (`app/src/settings_uia.cpp`):
  tên, loại, trạng thái, và hành động. Bảng ánh xạ nằm ở `app/core/settings_a11y.h` (thuần, có
  test):

  | Thứ trên màn hình | Loại UIA | Trạng thái / hành động |
  |---|---|---|
  | Mục trong danh sách trang | TabItem | SelectionItem (đang chọn, vị trí n/5) |
  | Công tắc | Button "công tắc" | Toggle (bật/tắt) |
  | Nút trong thẻ, nút dưới bảng | Button | Invoke |
  | Thẻ mở rộng ("Nâng cao"…) | Button | ExpandCollapse + Invoke |
  | Dòng hồ sơ, ô chọn biểu tượng | RadioButton | SelectionItem |
  | Liên kết | Hyperlink | Invoke |
  | Ô chọn, ô nhập, bảng | (provider có sẵn của Windows) | chỉ thêm tên + mô tả (direct annotation) |
  | Tiêu đề trang, tiêu đề nhóm, chữ giải thích | Text (heading cấp 1/2) | — |

  Tên bắt đầu bằng chữ vẽ trên nút rồi tới tên thẻ ("Chọn, Chủ yếu tiếng Việt") — không bao giờ
  chỉ là "Chọn". Chú thích của thẻ là HelpText. Chữ tự vẽ không gắn với nút nào (tiêu đề, ghi
  chú) được một cửa sổ con lớp `VietTelexText` đặt đúng chỗ, vùng cửa sổ rỗng (không vẽ, không
  nhận chuột). Thêm một `PageControl` mới mà không khai trong `elementOf()` thì test
  `a11y_every_row_of_every_page_has_an_element` đỏ.
  `uiautomationcore.dll` / `oleacc.dll` chỉ nạp khi có trình trợ năng hỏi (không tốn RAM lúc
  thường).
- **Chủ đề tương phản** (`SPI_GETHIGHCONTRAST`): chỉ vẽ bằng màu hệ thống theo đúng cặp —
  `COLOR_WINDOW`/`COLOR_WINDOWTEXT` (nền, chữ, viền thẻ), `COLOR_HIGHLIGHT`/`COLOR_HIGHLIGHTTEXT`
  (đang bật, đang chọn, nút chính), `COLOR_BTNFACE`/`COLOR_BTNTEXT` (nút), `COLOR_HOTLIGHT` (liên
  kết), `COLOR_GRAYTEXT` (vô hiệu) — `app/core/settings_look.h highContrastColors`. Vẽ lại khi
  nhận `WM_SYSCOLORCHANGE` / `WM_THEMECHANGED` / `WM_SETTINGCHANGE(SPI_SETHIGHCONTRAST)`. Trạng
  thái công tắc luôn có chữ "Bật"/"Tắt" bên cạnh, không chỉ dựa vào màu.
- **Bàn phím.** Tab đi qua: trang đang chọn trong danh sách trang → các nút của trang. Mũi tên
  lên/xuống trong danh sách trang đổi trang; mũi tên trên nút/công tắc sang nút kế. Space và
  Enter bấm mọi nút, công tắc, thẻ mở rộng, liên kết. Ctrl+Tab đổi trang. Viền tiêu điểm 2 px
  màu chữ, hiện từ lúc dùng bàn phím (bấm chuột không hiện — quy ước của Windows).
- **Màn hình nhỏ.** Cửa sổ luôn nằm trọn trong vùng làm việc của màn hình gần nhất
  (`settings_look.h fitToWorkArea`): cao/rộng hơn thì co lại (trang cuộn), lệch ra ngoài thì kéo
  vào; áp dụng lúc mở, khi đổi DPI, đổi độ phân giải, đổi thanh tác vụ.
- Chưa kiểm với NVDA / JAWS (chỉ Narrator và cây UIA); MSAA thuần (`OBJID_CLIENT`) vẫn là mặc
  định của Windows.
- Cập nhật: đọc `https://viettelex.com/stable.json` (cùng định dạng `docs/stable.json`, thêm
  trường `windows`), tải MSI đã ký, kiểm tra chữ ký Authenticode trước khi chạy.

## 9. Settings & dữ liệu
- `HKCU\Software\VietTelex` (DWORD/String; gõ tắt = REG_BINARY JSON). TIP đọc một lần khi kích
  hoạt + khi app phát sự kiện đổi (`RegNotifyChangeKeyValue` trên luồng riêng của TIP, không poll).
- Process AppContainer không đọc được HKCU thường → app ghi thêm bản sao **read-only** vào
  file `%LOCALAPPDATA%\VietTelex\settings.bin` có ACL cho `ALL APPLICATION PACKAGES`; TIP trong
  AppContainer đọc file đó (memory-mapped). Không bao giờ ghi từ TIP trong AppContainer.
- Không lưu nội dung gõ. Debug log (chỉ khi bật) **không ghi ký tự** ở bản Release.

## 10. Bảo mật & tin cậy
- Ký Authenticode (Azure Trusted Signing hoặc EV cert) cho DLL, EXE, MSI — không ký thì
  SmartScreen chặn và Defender dễ gắn cờ hook.
- TIP không mở mạng, không ghi file ngoài thư mục của mình, không tạo thread ở `DllMain`.
- Secure desktop (UAC, lock screen): chỉ Telex cơ bản, không đọc dữ liệu người dùng.

### 10.1 Ứng dụng chạy quyền quản trị (#225, 12/2026)
TIP chạy ngay trong ứng dụng nên gõ được ở mọi mức quyền. Chỉ đường **hook dự phòng** (§5.3)
bị Windows chặn (UIPI) khi cửa sổ đích có mức quyền cao hơn `VietTelex.exe`: ô đó quay về
composition, và vài ứng dụng (Java Swing tự viết lại văn bản…) lặp chữ ở composition. Mặc định
VietTelex **không** xin thêm quyền gì. Cài đặt → Chung → Khởi động có
một công tắc, **tắt mặc định**: “Chạy với quyền Administrator”. Logic thuần ở
`app/core/raise.{h,cpp}` (test `app/tests/raise_tests.cpp`), Win32 ở `app/src/raise_win.cpp`,
`app/src/schtasks_run.cpp`.

Một tác vụ Task Scheduler cho từng người dùng, tên `VietTelex elevated start (<SID>)`,
`RunLevel=HighestAvailable`, không có trigger tự chạy; tạo một lần (một hộp UAC) bằng
`VietTelex.exe --admin-task-install`. Mỗi lần khởi động, `VietTelex.exe` thường gọi
`schtasks /run` (không hộp UAC) rồi thoát khi bản elevated báo đã lên **trong đúng phiên đăng
nhập này** (event `Local\VietTelex.Raised`); không có tín hiệu trong 6 giây (file bị dời, tác
vụ bị xoá, hoặc cùng một người dùng đăng nhập hai phiên — console và Remote Desktop — và tác vụ
chạy ở phiên kia) thì chạy bình thường và báo. Cửa sổ Cài đặt cũng chỉ nhường chỗ khi nhận được
tín hiệu đó. Tác vụ bị xoá khi: tắt công tắc, `--cleanup-user` (gỡ sạch), gỡ MSI (helper chạy
quyền SYSTEM xoá tác vụ của **mọi** người dùng); ngoài ra nó tự hết hạn và tự xoá sau 90 ngày
không được gia hạn (bản elevated gia hạn mỗi lần khởi động) — thư mục portable bị xoá tay cũng
không để lại tác vụ mồ côi mãi. Dùng được cho cả bản cài đặt lẫn bản portable. Cạnh công tắc
ghi rõ: chỉ bật khi cần, vì chương trình đọc mọi phím chạy quyền cao nhất là rủi ro bảo mật lớn
hơn và phần mềm diệt virus có thể khắt khe hơn. Tài khoản không thuộc nhóm Administrators: bấm
sẽ báo không dùng được.

Ràng buộc: **tắt = không tốn gì** (lúc khởi động chỉ đọc một cờ registry; không tiến trình phụ,
không việc gì thêm trên mỗi phím; token chỉ được đọc khi công tắc bật). Bản đã nâng quyền mở
liên kết / trang Cài đặt Windows qua `explorer.exe` để trình duyệt không thừa hưởng quyền; cho
phép `WM_CLOSE` từ tiến trình quyền thấp hơn để bộ cài vẫn đóng được nó. Thông báo “ứng dụng
này chạy quyền quản trị” chỉ tới công tắc này. Nâng cấp qua mọi kênh (MSI trực tiếp, winget,
Chocolatey, Microsoft Store — đều chạy cùng MSI) giữ nguyên lựa chọn: đường dẫn không đổi nên
tác vụ vẫn đúng.

Trạng thái thật (sau 2.0.1). Mỗi người dùng một tác vụ, `MultipleInstancesPolicy=IgnoreNew`:
khi cùng một tài khoản đăng nhập hai phiên (console + Remote Desktop) và bản elevated đang chạy
ở phiên kia thì phiên này **chạy quyền thường** — không cố nâng quyền từng phiên (`schtasks /run`
không chọn được phiên; muốn chọn phải gọi `IRegisteredTask::RunEx` với `TASK_RUN_USE_SESSION_ID`
và cho tác vụ chạy song song — chưa làm). Thay vào đó nói thật (`raise.h` `raiseGap`,
`raiseOffNote`, `runsInOtherSession`; danh sách tiến trình chỉ được đọc khi công tắc bật mà tiến
trình này chưa elevated, hoặc lúc tắt công tắc). Lời báo không khẳng định bản ở phiên kia đang
elevated: bật công tắc từ phiên thứ hai thì Windows chạy tác vụ ở phiên thứ nhất, bản vừa lên
gặp bản thường đang chạy ở đó và tự thoát — không phiên nào elevated (đã thấy khi thử sống).
Điều luôn đúng và được nói ra: tài khoản đăng nhập hai phiên, quyền Administrator chỉ chạy ở
một phiên, đăng xuất phiên kia là hết:
- Cài đặt: công tắc bật nhưng tiến trình này chạy quyền thường thì dòng mô tả dưới công tắc (cũng
  là help text cho trình đọc màn hình) mở đầu bằng “Đang bật, nhưng VietTelex trong phiên này
  đang chạy quyền thường.” kèm lý do / cách xử lý.
- Tắt công tắc luôn có hộp xác nhận, lời theo đúng trường hợp (bản elevated giữ quyền tới khi
  thoát; bản thường; bản thường khi phiên kia còn bản elevated). Nhãn “Bật/Tắt” cạnh công tắc
  được vẽ lại trước khi hộp thoại mở.
- Bật công tắc từ Cài đặt: bản elevated vừa lên mở lại Cài đặt đúng mục này (dấu
  `Local\VietTelex.RaisedFromSettings` do bản cũ giữ tới khi thoát; `raiseReopensSettings`).

Thông báo (bong bóng khay, Windows 10/11 hiện thành banner): API nhận tối đa 63 ký tự tiêu đề /
255 ký tự nội dung, nhưng banner Windows 11 chỉ hiện **một dòng tiêu đề + bốn dòng nội dung**
(đo trên 26200, 100 %: bản 2.0.1 bị cắt sau 163 ký tự, giữa tên công tắc). Quy ước: tiêu đề nói
chuyện gì (≤ 34 ký tự; dài hơn thì xuống dòng thứ hai), nội dung mở đầu bằng việc cần làm (≤ 120 ký tự kể cả tên ứng dụng, tên
dài cắt còn 24 ký tự) — `raise.h` `kBalloon*Budget`, `balloonText`; test
`balloon_notices_fit_the_windows_banner` giữ mọi chuỗi thông báo trong giới hạn ở cả hai ngôn
ngữ. Bấm vào thông báo mở Cài đặt → Chung đúng công tắc này (`NIN_BALLOONUSERCLICK`). Thông báo
không lưu lại trong trung tâm thông báo (bong bóng `Shell_NotifyIcon` — muốn lưu phải chuyển
sang toast có AppUserModelID; chưa làm).

Đã cân nhắc và không đưa vào: quyền uiAccess của Windows (gửi phím tới cửa sổ quyền cao mà
không chạy quyền Administrator). Lý do: chỉ giữ một công tắc; uiAccess cần file đã ký số cài
trong Program Files nên bản portable không dùng được.

### 10.2 Khởi động cùng Windows (sau 2.0.2)
Cài đặt → Chung → Khởi động, cả bản cài lẫn portable (portable còn có mục cùng tên ở menu khay).
Logic thuần `app/core/startup.h`, Win32 `tip_control.cpp startupNow` / `setStartupByUser`.
- **Đọc trạng thái thật, không giữ bản riêng:** giá trị Run trỏ đúng bản này **và** không bị tắt trong
  danh sách của Windows (`Explorer\StartupApproved\Run`, Cài đặt Windows → Ứng dụng → Khởi động, Task
  Manager). Đọc khi dựng trang và khi cửa sổ được chọn lại.
- **Chỉ cú bấm của người dùng mới ghi:** bật = ghi Run + xoá dấu “đã tắt” của Windows; tắt = xoá Run.
  Cài bản mới đè lên không bật lại thứ đã tắt (`planUserSetup`) và không đụng dấu của Windows.
- **Tắt thì sao:** bản cài vẫn gõ được (TIP); biểu tượng khay, hook dự phòng, cập nhật và quyền
  Administrator chờ tới khi mở VietTelex. Dòng này hiện dưới công tắc khi nó tắt.
- **Với “Chạy với quyền Administrator”:** hai công tắc độc lập. Tác vụ nâng quyền không có trigger, áp
  dụng mỗi lần `VietTelex.exe` chạy — cùng Windows hoặc do người dùng mở — nên tắt tự khởi động
  **không** xoá tác vụ và không đổi công tắc kia. Dòng Administrator chỉ ẩn khi **cả hai** đều tắt; đang
  bật thì luôn hiện, và luôn hiện khi có thứ dẫn tới (thông báo, ô tìm kiếm, vừa bấm nó).

## 11. Cài đặt & phân phối
- **MSI per-machine** (WiX v4): cài 3 kiến trúc DLL, `regsvr32`-equivalent qua custom action
  (`ITfInputProcessorProfileMgr::RegisterProfile`), thêm VietTelex vào danh sách bàn phím của
  user hiện tại (`InstallLayoutOrTip`), gỡ sạch khi uninstall (unregister + xoá HKCU tuỳ chọn).
- **Gỡ cài đặt trả danh sách ngôn ngữ về như trước khi VietTelex thêm bàn phím (từ 2.0.8).** Bàn
  phím VietTelex luôn rời danh sách. Ngôn ngữ `vi` chỉ bị gỡ khi chính VietTelex đã thêm nó (ghi
  nhận lúc thêm bàn phím: `HKCU\Software\VietTelex\viLanguageAddedByUs`) **và** không còn bàn phím
  nào khác bên dưới **và** nó không phải ngôn ngữ đứng đầu danh sách. Ngôn ngữ tiếng Việt người
  dùng có từ trước hoặc tự thêm thì luôn giữ; nếu VietTelex là bàn phím duy nhất của nó thì bàn
  phím tiếng Việt của Windows được đặt vào thay. Không có ghi nhận (bàn phím do bản ≤ 2.0.7 thêm)
  = coi là ngôn ngữ của người dùng; ngôn ngữ **đã có sẵn trong danh sách lúc ghi nhận** (nâng cấp
  từ 2.0.7, cài lại) cũng vậy, dù bên dưới chỉ có bàn phím VietTelex — không ai biết ai đã thêm
  nó. **Nói gọn cho người dùng:** ai đã cài VietTelex từ bản 2.0.7 trở về trước thì sau khi gỡ,
  "Tiếng Việt" vẫn còn trong danh sách ngôn ngữ của Windows, kèm bàn phím tiếng Việt của Windows.
  Muốn bỏ: Cài đặt Windows → Thời gian & ngôn ngữ → Ngôn ngữ & khu vực → Tiếng Việt → Gỡ bỏ. Dùng lời gọi của Windows trước (`InstallLayoutOrTip`, chạy
  khi TIP còn đăng ký: `CleanupUser` đứng trước `RemoveRegistryValues` trong MSI), chỉ sửa
  registry phần Windows để sót; kèm xoá các mục CTF theo người dùng còn trỏ VietTelex và
  `InputMethodOverride` nếu đang trỏ VietTelex. Chỉ người dùng chạy gỡ cài đặt được dọn; người
  dùng khác của máy và lượt gỡ bằng tài khoản SYSTEM là giới hạn đã biết. Lõi:
  `app/core/language_cleanup.h`; chi tiết và mã thoát của `--cleanup-user`: windows/README.md
  ("Uninstall and the language list"). Phần sửa registry chưa kiểm trên Windows thật.
- **Thứ tự bàn phím lúc đăng nhập được trả lại (từ 2.0.8).** Đặt VietTelex làm mặc định đẩy mục
  tiếng Việt lên đầu `HKCU\Keyboard Layout\Preload`. Thứ tự trước lần thêm bàn phím đầu tiên được
  ghi lại (`preloadBeforeUs`); lúc gỡ, nếu mặc định đang là VietTelex, các mục đã ghi trở về đúng
  thứ tự cũ, mục người dùng thêm sau giữ nguyên chỗ, không thêm bớt mục nào. Không có ghi nhận
  (bàn phím do bản ≤ 2.0.7 thêm): mục tiếng Việt lùi ra sau các mục khác — theo thứ tự danh sách
  ngôn ngữ — trừ khi tiếng Việt là ngôn ngữ đứng đầu, để lần đăng nhập sau không mở đầu bằng bàn
  phím tiếng Việt của Windows.
- **Bàn phím "VIE Vietnamese" của Windows tự xuất hiện trong phiên (đã đo, 2.0.8).** Không phải do
  gỡ hay nâng cấp: mỗi lần **hộp xin quyền (UAC) hiện ra trong lúc VietTelex đang là bàn phím của
  phiên**, Windows nạp bàn phím tiếng Việt của chính nó (HKL `042A042A`) vào phiên cho tới khi
  đăng xuất — hộp đó chạy ở màn hình bảo mật dưới tài khoản khác, tài khoản ấy không có VietTelex.
  Cài, nâng cấp, gỡ đều mở đầu bằng một hộp như vậy. Quy tắc: bàn phím tiếng Việt đang nạp mà
  **không bàn phím nào trong danh sách của người dùng đứng sau** thì bị gỡ khỏi phiên; cửa sổ
  đang ở trên nó được chuyển sang bàn phím khác trước (VietTelex khi còn cài, bàn phím dùng trước
  VietTelex khi gỡ). Hộp đó nạp bàn phím này cả khi bàn phím tiếng Anh đang ở phía trước, và
  Windows làm y như vậy với bàn phím Telex của chính nó trên máy không cài VietTelex.
  **Danh sách có thêm bàn phím tiếng Việt khác:** chỉ xét bàn phím `042A042A` của Windows, và chỉ
  gỡ khi không bàn phím nào trong danh sách đứng trên nó — mục `042A:0000042A` đứng trên nó; một
  text service đứng trên layout thay thế của nó (Windows báo qua `EnumProfiles`; `04090409` là
  cùng handle `0409042A` với VietTelex), không có layout thay thế thì đứng trên chính `042A042A`.
  Không biết một bàn phím đứng trên gì thì không đụng tới, như trước. **Đo trên bản 2.0.8 (máy ảo, bản
  không ký 2.0.81): trường hợp này CHƯA sửa được** — trên máy có thêm bàn phím Telex của Windows,
  quy tắc rơi vào nhánh "không đụng tới" (Windows không báo layout thay thế dùng được cho bàn phím
  đó), nên sau hộp xin quyền cửa sổ vẫn gõ trên bàn phím Vietnamese thường (`rô tieengs ăâ`) trong
  khi khay và Win+Space báo VietTelex; chọn lại VietTelex bằng Win+Space thì gõ lại được. Cửa sổ đang ở trên bàn phím
  bị gỡ chỉ được đưa về VietTelex khi VietTelex là bàn phím ở phía trước ngay trước lúc màn hình
  chuyển sang hộp xin quyền; không thì chỉ gỡ, Windows tự chọn bàn phím cho cửa sổ đó (người
  dùng có thể đang dùng bàn phím tiếng Việt kia).
  Chạy lúc gỡ (trước và sau khi bỏ bàn phím), cuối mỗi lần cài/nâng cấp, mỗi lần VietTelex khởi
  động, và 0,4 giây sau khi màn hình chính quay lại từ hộp xin quyền / màn hình khoá (không nằm
  trên đường gõ). Không làm được: ép cửa sổ khác đổi bàn phím — chỉ gửi yêu cầu; cửa sổ chạy quyền
  quản trị không nhận yêu cầu, Windows tự chuyển nó khi bàn phím kia bị gỡ.
- **Phím tắt bấm ngay sau một từ không bị mất (từ 2.0.8).** Ở app IMM (Notepad cũ, cửa sổ Cài đặt
  của VietTelex) từ đầu tiên sau khi đổi ô do TIP gõ; phím tắt kết thúc từ đó (Ctrl+A, Ctrl+S,
  Shift+Tab, Shift+mũi tên…) bị app nuốt nên TIP chốt từ rồi gõ lại phím. Phím gõ lại xếp cuối
  hàng đợi phím: nếu Ctrl đã nhả trước đó (bấm nhanh, hoặc phần mềm gửi phím) nó quay lại thành
  một phím chữ thường. Ở app IMM, TIP không nhận ra đó là phím của chính mình lúc được hỏi lần
  đầu nên nhận nó như chữ mở đầu một từ, rồi lại nhận ra ở bước sau và thả ra — app loại IMM bỏ
  luôn phím đó: phím tắt không chạy và cũng không ra chữ nào (khi hook đã tiếp quản ô đó thì ra
  chữ "a"). Nay TIP ghi nhớ phím mình vừa gõ lại và không bao giờ nhận nó; phím bổ trợ nào được
  giữ lúc bấm mà đã nhả thì được bấm kèm quanh phím gõ lại; phím còn đang giữ thì không đụng
  tới; không bao giờ bấm hộ phím Win.
- **Cài đè lúc VietTelex đang chạy thì chạy lại (từ 2.0.8).** Bộ cài phải đóng VietTelex để thay
  file; trước đây chỉ lượt cài có giao diện đầy đủ mới mở lại (kèm Cài đặt), còn `msiexec /passive`,
  `/qn`, winget để VietTelex tắt tới lần đăng nhập sau. Nay lượt cài nào đã đóng VietTelex đang
  chạy thì cuối lượt chạy lại ở nền (không mở cửa sổ). Gỡ cài đặt, máy chưa chạy VietTelex, cài
  bằng tài khoản SYSTEM: không mở.
- TIP còn nạp trong ứng dụng sau khi gỡ không tạo lại `%LOCALAPPDATA%\VietTelex\debug.log`: chỉ
  VietTelex.exe tạo thư mục đó; mất `settings.bin` thì tiến trình đó ngừng ghi nhật ký.
- Kênh: GitHub Releases (cùng repo), **winget** (`ptrinh.VietTelex`), Microsoft Store
  (MSIX có khai báo TSF — giai đoạn sau, tuỳ §14).
- Yêu cầu: Windows 10 1903+ và Windows 11, x64 + ARM64 (kèm DLL x86 cho app 32-bit).

## 12. Kiểm thử
- **Unit/golden**: engine C++ khớp 100% golden; test chuyển mã (NFC/NFD/TCVN3/VNI).
- **TIP tự động**: host test dùng `ITfThreadMgr` + text store giả (ITextStoreACP) để chạy
  chuỗi phím và so văn bản cuối với golden; chạy trên CI `windows-latest` (x64) + ARM64 runner.
- **UI Automation smoke**: script mở Notepad/Edge/Windows Terminal, gõ bằng `SendInput`, đọc lại
  qua UIA — chạy trước mỗi release.
- **Ma trận tay** §5.2 + máy thật: Win10 22H2, Win11 24H2/25H2, một máy ARM64 (Snapdragon X).
- **Đo**: ns/phím (engine), ms/phím p50/p99 (TIP, ETW), thời gian nạp DLL, RAM thêm mỗi process.

## 13. Milestones

| M | Nội dung | Ước lượng |
|---|---|---|
| W0 | Repo/CMake, engine C++ 100% golden, CI | 3–4 ngày |
| W1 | TIP tối thiểu: đăng ký, composition không gạch chân, Việt/Anh, Notepad/Word | 3 ngày |
| W2 | Input scope, per-app state, reEditWord, in-place mode, Terminal/Chrome/Electron | 4 ngày |
| W3 | App tray + Cài đặt đủ tab, settings AppContainer, gõ tắt, bảng mã | 4 ngày |
| W4 | Hook dự phòng, secure mode, ARM64/x86, ma trận §5.2 | 4 ngày |
| W5 | MSI ký số, winget, updater, docs, beta với tester | ~1 tuần |

## 14. Quyết định còn mở
1. **C++ hay Rust** cho engine + TIP. Spec chọn C++ (nhỏ, COM tự nhiên). Rust chỉ đáng nếu muốn
   dần dùng một engine Rust chung cho cả macOS/iOS/Android.
2. **Phím tắt chuyển mặc định**: Ctrl+Shift (quen với người dùng các bộ gõ khác) hay để Win+Space của hệ
   thống làm chính.
3. **Bảng mã cũ** (TCVN3, VNI Windows): đưa vào bản đầu hay để sau.
4. **Microsoft Store (MSIX)** ngay từ đầu hay chỉ MSI + winget.
5. **Chứng chỉ ký**: Azure Trusted Signing (rẻ, cần tổ chức/xác minh) hay EV cert.

## Quyết định đã chốt (26/09/2026)
1. Engine + TSF viết bằng **C++**.
2. Phím chuyển Việt/Anh: **cho người dùng chọn** trong Cài đặt (Ctrl+Shift quen thuộc hoặc Win+Space của hệ thống).
3. Bảng mã cũ (TCVN3, VNI Windows): **không làm** — chỉ Unicode. *(12/2026: gõ ra TCVN3 — §6.1; chuyển mã clipboard Unicode ↔ TCVN3 / VNI Windows — §6.2.)*
4. **Microsoft Store: có** ngay từ đầu (song song MSI + winget).
5. Ký số: **Azure Trusted Signing**.
6. **ARM64 hỗ trợ ngay từ v1**: bản MSI ARM64 cài `VietTelexTIP.dll` dạng ARM64X pure forwarder (đăng ký COM) chuyển tiếp sang `VietTelexTIP_arm64.dll` (app ARM64 gốc) và `VietTelexTIP_x64.dll` (app x64 giả lập); build tự động bằng `link /MACHINE:ARM64X` trong CMake, không relink tay.
7. **Microsoft Store qua đường "MSI or EXE app"** của Partner Center (không dùng MSIX): MSI đã ký, URL tải HTTPS có phiên bản và bất biến, cài im lặng `/qn`; checklist tại `windows/installer/STORE.md`. MSIX chỉ còn là template tuỳ chọn cho app đồng hành.
8. **Chế độ mặc định: sửa trực tiếp (in-place)** cho mọi ứng dụng (từ 1.0.9, sau khi thử trên Windows thật): sửa đoạn chữ trước con trỏ có đối chiếu; composition không gạch chân là lựa chọn theo từng app trong tab Ứng dụng. Ô mật khẩu/PIN/số vẫn gõ thẳng. Nếu một ô không đọc/đối chiếu được chữ quanh con trỏ thì ô đó tự chuyển sang composition (có ghi log). Vùng chọn phía sau con trỏ (gợi ý autocomplete của thanh địa chỉ Chrome/Edge) là của ứng dụng: chỉ sửa chữ trước con trỏ, không xoá gợi ý. Lựa chọn composition đã đặt trước đó được giữ nguyên. (Ghi chú này thay cho mục "Chế độ mặc định: composition" ở §4.2.)
9. **Thanh địa chỉ Chromium (Edge/Chrome/Brave/Cốc Cốc…) gõ bằng composition** (10/2026, báo lỗi Edge "theêz"): omnibox gốc (views::Textfield) chọn gợi ý inline autocomplete theo chiều NGƯỢC, và TSFTextStore đổi SetText in-place thành `ExtendSelectionAndDelete(n,0)` + `InsertText` → phần xoá rơi vào trong gợi ý, chữ cũ còn lại. Ô có input scope `IS_URL` trong các exe này dùng composition ngay từ chữ đầu (không gạch chân; omnibox tự đưa gợi ý ra ngoài văn bản khi IME đang soạn). Thêm lưới an toàn chung: app nào "nuốt" phần xoá của một lần thay in-place (màn hình = từ cũ + chữ chèn) thì ô đó chuyển composition — không bao giờ chuyển sang hook (backspace-retype đua với autocomplete). **Cập nhật #173 (11/2026):** chính thanh địa chỉ vẫn vẽ gạch chân dưới mọi composition, nên ô đó giao cho hook (Direct): mỗi lần thay = U+202F (huỷ gợi ý) + Backspace × (N + 1) + chữ, trong một lô SendInput (như macOS `.emptyReset`); xoá thuần và ⌫ của người dùng không dùng U+202F. Composition chỉ còn là đường lui (không có VietTelex.exe, UIPI, NoDirect do SendInput bị từ chối, hook không ack trong 500 ms). Ô này KHÔNG được kiểm tra lại sau khi sửa: không gọi UI Automation vào trình duyệt (có thể bật chế độ trợ năng cho cả trình duyệt, tốn CPU/RAM), coi như ô không đọc được — hook vẫn gõ. **Bản portable và quy tắc hook theo ứng dụng (#225, 12/2026):** không có TIP báo loại ô nên trước đây hook xoá thường, gợi ý đang bôi làm lặp chữ (VNI `tuoi6` ra `tuoôi`). Nay hook ĐOÁN thanh địa chỉ từ thao tác của người dùng, chỉ dùng thông tin của trình quản lý cửa sổ (không UI Automation / MSAA): bấm chuột lên phần giao diện riêng của trình duyệt (ngoài các cửa sổ con `Chrome_RenderWidgetHostHWND`) khi con trỏ chuột là dạng chữ I, hoặc Ctrl+L / Alt+D / Ctrl+T (tab mới mở ra với con trỏ ở thanh địa chỉ) trong cửa sổ có thanh công cụ (≥ 44 DIP phía trên nội dung web); Enter, Tab, Esc, phím tắt khác, phím chức năng, bấm chuột chỗ khác, đổi cửa sổ thì thôi đoán. Đang đoán là thanh địa chỉ thì gõ y như ô do TIP bàn giao. Đoán sót (mở tab mới bằng nút “+”, cửa sổ trình duyệt vừa mở, F6, màn hình cảm ứng, quay lại bằng Alt+Tab) = hành vi cũ — các đường này không để lại dấu hiệu nào hook được phép dùng; ô trong trang web không đổi cách gõ. Chi tiết: `windows/README.md`, `app/core/omnibox_guess.h`.
10. **Ctrl+Shift khi đang ở bàn phím khác** (10/2026): phím chuyển nằm trong TIP nên vô tác dụng khi cửa sổ đang dùng ENG. VietTelex.exe theo dõi hợp âm khi phím chuyển là Ctrl+Shift — từ 12/2026 qua Raw Input (Windows gửi phím sau, không chờ VietTelex; `app/core/chord_watch.h`), không còn giữ hook bàn phím thường trực: hook chỉ cài khi đang gõ bằng hook (giá trị registry `chordWatch` = `hook` trả về cách cũ); hợp âm hoàn tất mà cửa sổ trước mặt không có TIP (không có `VietTelex.Lang`, layout ≠ vi-VN) → lưu Việt cho app và gửi `WM_INPUTLANGCHANGEREQUEST` (HKL vi-VN) cho cửa sổ đang focus. Kèm thẻ "Bộ gõ mặc định của Windows" ở trang Kiểu gõ (chỉ khi người dùng bấm): `SetDefaultLayoutOrTip("0x042A:{CLSID}{PROFILE}")` để app mới mở ra bằng VietTelex.
11. **Ô web trong Chromium/Electron/WebView2 = kho chữ bất đồng bộ** (10/2026, báo lỗi Messenger/Facebook "ại chương tình ọc AI ừ óp 1" — mất chữ): TSFTextStore chỉ cập nhật bộ đệm khi renderer báo lại, nên chữ TIP đọc có thể trễ vài phím (thậm chí cũ hơn lần sửa của chính mình), còn lệnh sửa in-place lại áp vào con trỏ THẬT của trang. Context transitory đọc được (Chromium & co) được đánh dấu `asyncStore`: thấy bộ đệm lệch thì không sửa theo nó (phím đi thẳng vào trang, ô đó chuyển composition từ từ sau), phím chỉ nối thêm chữ vẫn giữ từ; báo trễ trong OnEndEdit không xoá từ; không bật sửa lại từ cũ (re-edit) ở đó; và không bao giờ giao ô web cho hook Direct (backspace-retype mù vào editor web là lớp lỗi mất chữ của các bộ gõ dùng hook). Phiên edit async (kết thúc/flush composition) chỉ tác động lên đúng composition đã yêu cầu. Mô hình kiểm thử: `windows/ime/tests/chromium_store.h`. **Chốt theo app (11/2026, #139 Canva trong Brave, "OOngs" ra "OOngs"/"Ôngs")**: editor web hay focus lại ô nhập (OnSetFocus → resetContext) nên trước đây mỗi lần focus lại trả thêm một từ mất dấu; nay khi kho chữ async của app đã trễ một lần, mọi ô web sau đó trong app gõ composition ngay từ chữ đầu (chốt giữ qua resetContext, không áp cho kho đồng bộ). **Nhớ qua các lần chạy (12/2026, sửa luật theo #225):** chốt trong tiến trình vẫn như trên; việc NHỚ theo ứng dụng (`HKCU\Software\VietTelex\WebStoreLag\<exe>`, bản ghi `REG_QWORD`, `ime/core/lag_memory.h`) cần **3 lần phát hiện** (các lần cách nhau dưới 1 giờ tính một; mỗi lần trong vòng 30 ngày kể từ lần trước), **hết hạn sau 30 ngày** kể từ lần cuối (còn trễ thì một lần phát hiện trong 30 ngày kế tiếp là nhớ lại). Trước đó một lần phát hiện là nhớ vĩnh viễn, mà một cú bấm chuột dời con trỏ khi đang gõ dở rồi gõ tiếp trong 500 ms cũng bị coi là trễ. Nay TIP nhận ra nút chuột vừa được bấm giữa hai phím (`PointerWatch`): từ đang gõ bị bỏ, không chốt, không tính lần. Giá trị kiểu cũ (`REG_DWORD` 1) không còn được đọc và VietTelex.exe xoá khi khởi động.
