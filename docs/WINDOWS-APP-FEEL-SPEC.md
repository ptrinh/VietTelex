# Spec: Windows — cài xong là gõ được, dùng như một app

Trạng thái: đã duyệt 06/11/2026. Liên quan `docs/ONBOARDING-SPEC.md`, `docs/WINDOWS-SPEC.md`.

## Vì sao

Phản hồi người dùng (06/11/2026): cài xong không biết phải chọn bàn phím nào trong danh sách
Win+Space; nhầm bàn phím "Vietnamese Telex" có sẵn của Windows với VietTelex; khay không có biểu
tượng nên không biết VietTelex có đang chạy không. Người dùng Windows quen mô hình **app**: chạy file
cài → khay có biểu tượng V/E → Ctrl+Shift đổi Việt/Anh, không bao giờ mở danh sách bàn phím.

Hướng: **giữ lõi TSF** (không gạch chân, gõ đúng trong trình duyệt/Word…), làm **lớp ngoài giống app**.
Không đổi mặc định sang hook bàn phím toàn hệ thống (vẫn là chế độ Dự phòng theo app).

## Yêu cầu

1. **Cài xong là gõ được.** Lần chạy đầu (sau MSI, và mỗi khi app khởi động mà VietTelex chưa có):
   thêm VietTelex vào danh sách bàn phím của người dùng, đặt làm bàn phím **mặc định** và **chọn ngay**
   cho phiên hiện tại. Không cần Win+Space. Không xoá bàn phím nào của người dùng.
2. **Khay luôn có biểu tượng** (mặc định BẬT cho người mới; người cũ giữ lựa chọn đã lưu):
   - Chữ **V** (tiếng Việt) / **E** (tiếng Anh) theo app đang dùng.
   - Bấm trái = đổi Việt/Anh. Bấm phải = menu (Cài đặt, Công cụ văn bản, Thoát…).
   - Ctrl+Shift vẫn là phím chuyển mặc định (không đổi).
3. **Khi bàn phím đang chọn không phải VietTelex** (người dùng lỡ Win+Space sang bàn phím khác):
   biểu tượng khay chuyển trạng thái "VietTelex đang tắt" (mờ/gạch); bấm trái = chọn lại VietTelex.
   Tooltip nói rõ. Không bật thông báo dồn dập (tối đa một lần mỗi phiên, hoặc không cần).
4. **Màn chào tối giản:** một trang "Đã sẵn sàng — gõ thử ở đây" (ô gõ thử đi qua VietTelex) + một
   dòng "Đổi Việt/Anh: Ctrl+Shift hoặc bấm biểu tượng V/E ở khay". Câu hỏi hồ sơ gõ lẫn tiếng Anh và
   các lựa chọn khác dùng mặc định, chỉnh sau trong Cài đặt (bỏ khỏi luồng chào, giữ trong Cài đặt).
   Chỉ khi phát hiện bộ gõ tiếng Việt khác đang chạy / bàn phím "Vietnamese Telex" của Windows trong
   danh sách thì hiện thêm một dòng + nút **Xử lý** (dùng hộp xử lý xung đột đã có). Gợi ý gỡ bàn
   phím trùng tên "Vietnamese Telex" khỏi danh sách (chỉ gỡ khỏi danh sách, thêm lại được).
5. **Thoát từ khay** (Thoát VietTelex): chọn lại bàn phím trước đó/tiếng Anh cho phiên hiện tại —
   "tắt app là tắt bộ gõ". Mở lại app = bật lại (mục 1).
6. **Tài liệu:** HDSD Windows (`docs/hdsd/index.html`, `docs/en/guide/index.html`) viết lại theo mô
   hình app: "Cài trong 3 bước" (tải → chạy file cài → thấy V ở khay, gõ thử), khung "Không gõ được?",
   nhấn rõ "VietTelex, không phải Vietnamese Telex của Windows". Bỏ mọi chỗ nhắc tên bộ gõ khác — mô tả
   bằng hành vi ("bấm rồi nhả", "gõ trực tiếp, không gạch chân"). Trang tải: một nút Windows tự chọn
   x64/arm64 theo máy (fallback hiện cả hai).

## Không đổi

Key cài đặt, giá trị đã lưu của người cũ, engine, chế độ gõ theo app. Người cũ (đã có cài đặt):
không ép bật khay, không hiện lại màn chào.

## Kiểm thử

Logic quyết định thuần (core, test chạy trên host): khi nào thêm/đặt mặc định/chọn VietTelex; trạng thái
khay (V / E / tắt) theo (bàn phím đang chọn, Việt/Anh); mặc định khay cho người mới vs người cũ; luồng
màn chào (khi nào hiện dòng Xử lý). Phần gọi Win32/TSF giữ mỏng, ghi rõ chưa thử trên máy thật.

## Bản portable (duyệt 06/11/2026)

Lựa chọn phụ cho máy không có quyền cài / muốn thử nhanh. Bản cài (TSF) vẫn là bản chính.

- **Gói:** `VietTelex-<ver>-portable-{x64,arm64}.zip` (exe đã ký) — giải nén, chạy `VietTelex.exe`.
  Không cần quyền quản trị, không ghi HKLM, không đăng ký COM/TSF.
- **Cách gõ:** hook bàn phím toàn hệ thống (đường "Dự phòng" đã có, `hook_fallback.cpp`) cho MỌI app.
  Ô mật khẩu / terminal / per-app "Luôn tiếng Anh" giữ nguyên quy tắc. App chạy quyền quản trị: không
  gõ được (UIPI) — báo rõ trong tooltip/HDSD.
- **Nhận diện chế độ:** có file `portable.ini` (hoặc `VietTelex.portable`) cạnh exe ⇒ chế độ portable.
  Cài đặt lưu cạnh exe (`settings.ini`/json); fallback `%APPDATA%\VietTelex` nếu thư mục chỉ đọc.
  Không bao giờ đụng TSF/registry hệ thống; không tự khởi động cùng Windows trừ khi người dùng bật
  (HKCU Run, trỏ đúng đường dẫn exe hiện tại).
- **Gặp bản cài sẵn:** nếu VietTelex (TSF) đã cài và đang chọn, bản portable không chạy hook song
  song (tránh bỏ dấu hai lần) — báo và thoát hoặc nhường.
- **Cập nhật:** không tự cập nhật; "Kiểm tra cập nhật" mở trang tải zip mới.
- **Khay + Ctrl+Shift + màn chào:** giống bản cài (mục 2–5), bỏ phần chọn bàn phím Windows.
- **Phát hành:** `release.sh` đóng thêm 2 zip (exe ký + `portable.ini` + README ngắn) + SHA256SUMS;
  trang tải: dòng "Không cài được? Dùng bản portable". HDSD: mục portable + đánh đổi (trình duyệt/
  Word kém hơn bản cài, app quyền quản trị, một số game).
- **Test:** logic thuần (nhận diện chế độ, đường dẫn cài đặt, quyết định nhường bản cài) trên host.
- **Cài đặt chỉ hiện thứ có tác dụng (issue #153):** bản portable không có TIP ⇒ ẩn các mục chỉ TIP
  làm được: cả nhóm "Gợi ý cạnh con trỏ" (kết quả phép tính, số tiền, sửa lỗi gõ sai, thêm dấu cho câu,
  ngày giờ, lọc từ nhạy cảm, học từ bạn gõ, xoá từ đã học, link "Gợi ý chữ khi gõ" của Windows) thay
  bằng một dòng "Bản portable không có gợi ý từ — dùng bản cài để có gợi ý."; "Tự sửa từ phía trước",
  "Đoán từ trùng theo tần suất" (cần đọc lại văn bản), "Gạch đỏ âm tiết sai chính tả" (chỉ có khi gõ
  composition). Chỉ ẩn, không đổi giá trị (`settings_pages.h hiddenInPortable`).
- **⌫ sửa từ vừa gõ (issue #153):** hook không đọc được văn bản nên tự ghi lại 3 từ cuối nó gõ + các
  dấu ngăn cách gõ sau chúng (cách `. , ; : ! ?`); ⌫ xoá dấu ngăn cách cuối ⇒ từ quay lại engine, gõ
  tiếp sửa được dấu ("toan␣ ⌫ s" → "toán"), ⌫ tiếp đi lùi sang từ trước. Bất cứ gì không chắc (bấm
  chuột, phím mũi tên/Home/End/Delete, Enter/Tab/Esc, tổ hợp Ctrl/Alt/Win, Alt/Win đơn, đổi cửa sổ,
  phím giả lập của app khác, chế độ tiếng Anh, đổi cài đặt) ⇒ quên hết. Theo công tắc "Sửa dấu từ đã
  gõ" (`app/core/hook_reopen.h`).
- **Bộ nhớ (issue #153, 06/11/2026):** dữ liệu ngôn ngữ (vnlexicon/enlexicon/vnlm, đọc tại chỗ từ
  RCDATA) chỉ nạp ở việc đầu tiên cần nó (Thêm dấu, gợi ý từ TIP) — không còn nạp lúc khởi động;
  bản portable không có TIP nên chỉ nạp khi dùng Thêm dấu. Chỉ mục gọn: 4 byte/từ tiếng Anh, 4 byte/dạng
  (heap ~87 KB thay ~362 KB). GDI+ chỉ chạy khi cửa sổ Cài đặt mở; gdiplus/dwmapi/msi/comdlg32/winhttp/
  wintrust/crypt32 nạp trễ (delay-load). Không cửa sổ nào mở + người dùng ngừng gõ ≥ 2 s ⇒ trả working
  set cho Windows (`core/idle_trim.h`). Đo heap trên host: `ctest -R memory_report -V`. Working set
  thật trên Windows: chưa đo.

## Trạng thái triển khai (06/11/2026)

Đã làm toàn bộ mục 1–6 + bản portable. Quyết định nằm trong lõi thuần, test trên host
(`windows/app/tests/app_feel_tests.cpp`, `portable_zip_test.sh`); phần Win32/TSF giữ mỏng.

| Mục | Lõi (test host) | Win32 |
|---|---|---|
| 1. Cài xong là gõ được | `app_feel.h planKeyboardAtStart`: thiếu trong danh sách / lần đầu ⇒ thêm + mặc định + chọn; sau "Thoát" ⇒ chọn lại; người cũ đã có VietTelex ⇒ không đụng | `main.cpp ensureKeyboardAtStart`, `tip_control.cpp` (`vietTelexInUserList`, `selectVietTelexForSession` = `ActivateProfile(TF_IPPMF_FORSESSION)`); từ 2.0.8 màn chào tự chọn VietTelex khi đã ở trước (`input_switch.h welcomeSelectStep`, xem "Bổ sung sau bản cài 2.0.7") |
| 2. Khay mặc định bật cho người mới, chữ V/E, bấm trái đổi Việt/Anh | `isNewUser` / `applyNewUserDefaults`; `trayClickAction` | `main.cpp trayLeftClick` (bấm đúp = Cài đặt); menu thêm "Thoát VietTelex", thứ tự theo `trayMenuLayout` (#225: "Ẩn biểu tượng khay" không nằm sát "Thoát"; ẩn xong có ô báo cách hiện lại) |
| 3. Trạng thái "đang tắt" | `trayStateFor` (V / E / Off) | biểu tượng mờ (`CreateDimmedIcon`), tooltip; bấm trái = chọn lại VietTelex. Không thông báo |
| 4. Màn chào một trang | `welcomeResolveRow` (chỉ bộ gõ khác đang chạy / "Vietnamese Telex" của Windows) | `welcome.cpp` viết lại; "Xử lý…" mở hộp xung đột sẵn có. Hồ sơ gõ không còn trong luồng chào (người mới = mặc định, chỉnh trong Cài đặt) |
| 5. Thoát từ khay | `pickExitLayout` (bàn phím trước đó ⇒ US ⇒ không phải tiếng Việt) | `quitFromTray`: chọn lại cho phiên + cờ `reselectOnStart` |
| 6. Tài liệu + trang tải | test: HDSD/trang tải không nêu tên bộ gõ khác | `docs/hdsd`, `docs/en/guide`, trang tải: một nút tự chọn x64/ARM64 (`userAgentData`), không chắc ⇒ hiện cả hai; khối "Không cài được? Dùng bản portable" (link zip lấy từ `stable.json` `windows.portable_x64/arm64`, chưa có ⇒ trang Releases) |
| Portable | `portable.h`: marker, đường dẫn `settings.ini`, `KeyValueFile`, nhường bản cài (`yields`), `hookPlan`, ô mật khẩu Win32, autostart | `settings_store.cpp` (kho `settings.ini`, không snapshot), `foreground.cpp`, `hook_fallback.cpp publishForegroundPortable`, mutex/lớp cửa sổ riêng, Ctrl+Shift tự đổi, "Khởi động cùng Windows" trong menu khay, cập nhật = mở trang tải; `scripts/make-portable.sh` + `release.sh` (zip từ exe đã ký, kiểm exe trong zip = exe đã ký, SHA256SUMS) |

**Bổ sung sau báo lỗi 1.3.14** (Windows 10: cài xong vẫn phải tự gỡ bàn phím tiếng Việt có sẵn của
Windows và tự đặt "Override for default input method" = VietTelex):
- Đặt mặc định = `SetDefaultLayoutOrTip` **và** kiểm tra `HKCU\Control Panel\International\User
  Profile\InputMethodOverride`; chưa phải VietTelex ⇒ chạy `Set-WinDefaultInputMethodOverride -InputTip
  "042A:{CLSID}{PROFILE}"` (cmdlet có tài liệu, theo người dùng, không cần quyền quản trị) rồi đọc lại.
  Lõi: `input_switch.h overrideState / setOverrideArgs`; thẻ Kiểu gõ cũng hiện khi override đang trỏ bàn
  phím khác (kể cả bàn phím tiếng Việt của Windows — ngôn ngữ mặc định vẫn là vi-VN).
- Màn chào: bàn phím tiếng Việt có sẵn của Windows có dòng riêng với **một nút "Gỡ"** — gỡ mọi bàn phím
  đó khỏi danh sách của người dùng (`app_feel.h builtInKeyboardRemovals`), đặt VietTelex mặc định và
  chọn ngay. Hộp xung đột gộp thành một nút cho mọi bàn phím đó. Phần mềm bên thứ ba không bao giờ bị
  đụng tới; bộ gõ khác đang chạy vẫn là dòng "Xử lý…".

**Bổ sung sau bản cài 2.0.7** (Windows 11, máy chỉ có bàn phím en-US: cài xong mở từ Start, màn
chào hiện "Đã sẵn sàng" nhưng thanh tác vụ vẫn ENG, ô gõ thử nhận `tieengs vieetj` nguyên vẹn cho
tới khi Win+Space):
- Cờ của `ActivateProfile` sai: header mingw-w64 không có `TF_IPPMF_*`, giá trị dự phòng tự viết
  cho `TF_IPPMF_FORSESSION` là `0x00000001` — đó là `TF_IPPMF_ENABLEPROFILE`. Lời gọi "chọn cho
  phiên" vì vậy chưa bao giờ xin cho phiên. Nay lấy giá trị của Windows SDK từ
  `input_switch.h` (`kIppmfForSession = 0x20000000`, `sessionSelectFlags`), có test; "Thoát" trả
  bàn phím cũ (`activateLayoutForSession`) dùng chung cờ nên cũng được sửa.
- Kể cả với cờ đúng: khi ngôn ngữ nhập hiện tại khác (máy đang ENG), `ActivateProfile` với
  `TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE` chỉ **đánh dấu** bộ gõ để dùng khi chuyển sang ngôn ngữ
  đó, vẫn trả S_OK (nhật ký ghi "selected"); và lúc đó chưa có cửa sổ nào của VietTelex.
  `SetDefaultLayoutOrTip` chỉ áp dụng cho luồng tạo sau.
- Sửa: màn chào, khi đã ở trước, tự làm trên luồng của mình: đánh dấu bộ gõ, gửi yêu cầu đổi sang
  ngôn ngữ nhập tiếng Việt cho ô gõ thử (`WM_INPUTLANGCHANGEREQUEST`, như nút ngôn ngữ ở thanh
  tác vụ), rồi **kiểm tra** TIP đã chạy trong cửa sổ (thuộc tính `VietTelex.Lang`). Tối đa 3 lần,
  cách nhau 350 ms (`welcomeSelectStep`). Windows không theo ⇒ màn chào nói rõ "Bàn phím đang dùng
  chưa phải VietTelex" kèm nút **Chọn VietTelex** và nhắc Win+Space; khi người dùng tự chọn được
  thì dòng đó đổi thành "Đã chọn VietTelex". Không đổi gì thêm ở bàn phím mặc định của người dùng
  ngoài mục 1. Với thiết lập mặc định của Windows (một bộ gõ cho mọi cửa sổ) yêu cầu này đổi bàn
  phím của cả phiên — đúng mục 1; khi bật "bộ gõ riêng cho từng cửa sổ" thì chỉ cửa sổ màn chào đổi.
- Chưa kiểm trên Windows thật: yêu cầu đổi ngôn ngữ có chuyển được luồng của màn chào sang
  VietTelex hay không; khởi động nền (không có cửa sổ) chỉ có phần sửa cờ.

**Chưa chạy trên Windows thật** (chỉ ctest host + biên dịch chéo llvm-mingw x86/x64/ARM64, TIP
498 KB < 520 KB): chọn bàn phím cho phiên/cửa sổ (`ActivateProfile`, `WM_INPUTLANGCHANGEREQUEST`)
và Thoát trả bàn phím cũ; bấm trái khay đổi Việt/Anh (TIP đọc lại trạng thái khi app lấy lại focus);
biểu tượng mờ; màn chào mới; toàn bộ bản portable (hook mọi app, gõ trong cửa sổ của chính nó,
`settings.ini` cạnh exe / `%APPDATA%`, nhường bản cài, autostart). Ô mật khẩu của trình duyệt/UWP
không thấy được từ hook — bản portable chỉ nhận ra ô mật khẩu Win32 (ghi trong HDSD). Đổi phím
chuyển sang Alt+Z không có tác dụng ở bản portable (chỉ Ctrl+Shift và bấm khay).

**Bổ sung 2.0.8 (vòng thử trên máy ảo, bản cài đặt):**
- **"VIE Vietnamese" tự hiện cạnh VietTelex.** Đã đo: mỗi hộp xin quyền (UAC) hiện ra trong lúc
  VietTelex đang là bàn phím của phiên làm Windows nạp bàn phím tiếng Việt của chính nó vào phiên
  (tới khi đăng xuất). VietTelex gỡ nó khỏi phiên khi danh sách của người dùng không có bàn phím
  tiếng Việt nào khác: lúc khởi động, cuối lượt cài/nâng cấp, sau khi màn hình quay lại từ hộp xin
  quyền, và lúc gỡ cài đặt (cửa sổ đang ở trên nó được chuyển về VietTelex, lúc gỡ thì về bàn phím
  dùng trước đó). Lõi: `language_cleanup.h planSessionRepair`; Win32: `repairSessionLayouts`.
  Máy có thêm bàn phím tiếng Việt khác trong danh sách (ví dụ bàn phím Telex của Windows): vẫn gỡ
  bàn phím `042A042A` khi không bàn phím nào trong danh sách đứng trên nó — xét theo danh sách
  của người dùng, theo những gì một lần đăng nhập nạp (`Preload` qua `Substitutes`) và theo
  chính phiên làm việc (`judgeWindowsLayout`); cửa sổ chỉ được đưa về VietTelex khi VietTelex
  đang ở phía trước ngay trước hộp xin quyền (và được kiểm tra là TIP đã hoạt động lại), không
  thì để Windows tự chọn (`strayWindowsAreSent`, `FrontBeforeSwitch`).
- **Phím tắt ngay sau một từ không bị mất.** Ở app IMM (Notepad cũ, cửa sổ Cài đặt của VietTelex),
  Ctrl+A / Shift+Tab… bấm ngay sau từ đầu tiên phải được TIP gõ lại; phím gõ lại tới sau lúc nhả
  Ctrl, quay lại thành phím chữ, bị chính TIP nhận rồi thả nên app bỏ mất (không chạy phím tắt,
  không ra chữ). Nay TIP nhớ phím mình gõ lại và không nhận nó (`tip_caches.h RetypeEcho`), và
  phím bổ trợ đã nhả được bấm kèm quanh phím gõ lại (`keymap.h retypeModifiers`).
- **Nâng cấp không làm tắt VietTelex.** Lượt cài nào đã đóng VietTelex đang chạy thì cuối lượt chạy
  lại ở nền, kể cả `msiexec /passive`, `/qn`, winget (`setup_helper_logic.h startsAppAfterInstall`).
- **Gỡ cài đặt trả thứ tự bàn phím lúc đăng nhập** về như trước khi cài (`preloadOrderRestored`).
