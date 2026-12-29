# Spike: gõ "không gạch chân" ở Chromium/Electron trên Wayland — không root (08/10/2026)

> Trạng thái: SPIKE + prototype sau cờ thử nghiệm (mặc định TẮT). Chưa chạy trên desktop thật.
> Phạm vi: Chromium/Electron (mọi trình duyệt Chromium, VS Code, Slack, Discord, PWA…) trên
> GNOME Wayland (IBus) và KDE Plasma Wayland (Fcitx5). Nguyên tắc §1 LINUX-SPEC giữ nguyên:
> không root, không uinput, không nhóm `input`, không capability.

## 0. Tóm tắt — khuyến nghị

**Làm theo hướng "BackSpace do chính bộ gõ forward" (`no_underline = "forward-keys"`)**, không
cần extension, không cần portal, không cần quyền gì thêm:

- Sửa dấu trong Chromium bằng **phím BackSpace thật** (ForwardKeyEvent của IBus / `forwardKey`
  của Fcitx5) rồi `commit` chữ mới — thay cho `delete_surrounding_text`.
- Lý do khả thi (đọc mã nguồn, §3): **mutter ≥ 3.38** đưa phím forward của IM và commit của IM
  vào **cùng một hàng đợi sự kiện Clutter** theo đúng thứ tự IM gửi (MR !1286), và flush
  `text_input.done` trước khi một phím đi qua; **KWin** xử lý `keysym`/`key`/`commit_string` của
  `zwp_input_method_context_v1` đồng bộ theo thứ tự request. **Chromium** (ozone/wayland) xử lý
  `wl_keyboard.key` và `text_input.done` đồng bộ trên cùng một thread (đọc mã); phía renderer
  (cả hai đi qua `WidgetInputHandler`) giả định giữ thứ tự — chưa đọc/đo ⇒ trang web thấy
  `keydown BackSpace` rồi mới thấy chữ mới, như khi người dùng gõ tay — thứ mà Draft.js/Lexical
  (Messenger) theo dõi được.
- Tại sao `delete_surrounding_text` hỏng ở Messenger dù gửi "nguyên tử": Blink
  `ExtendSelectionAndDelete → DeleteSelection` phát `beforeinput(deleteContentBackward)` nhưng
  **bỏ qua kết quả** (không tôn trọng `preventDefault`) rồi vẫn xoá DOM ⇒ editor tự quản model
  (Draft.js/Lexical) xoá thêm một lần nữa / lệch model → "⌫ xoá 2 lần", lặp chữ. Gom
  delete+commit vào một `done` (phương án 4) không chữa được điều đó.
- Không cần echo kiểu bộ gõ A (uinput, §2): phím IM forward **không quay lại IM** (mutter bỏ qua phím mang cờ
  `CLUTTER_EVENT_FLAG_INPUT_METHOD`; KWin đưa thẳng vào seat), và thứ tự đã do compositor bảo
  đảm. Thay vào đó Session **xác nhận kết quả** bằng surrounding text của Chromium ở các phím
  sau (§6.2), sai/không xác nhận được trong 1 s ⇒ quay về preedit cho ô đó.
- Phần còn phải kiểm trên máy thật (§7): Chrome/Electron phải chạy IME Wayland gốc
  (`--enable-wayland-ime --wayland-text-input-version=3`), KHÔNG qua module GTK4
  (`--gtk-version=4`), vì khi đó commit đi trên kết nối Wayland khác của GTK ⇒ mất thứ tự.
- Các phương án khác: GNOME Shell extension (không cần — chỉ dự phòng), libei/portal (thừa
  quyền, có icon "đang điều khiển từ xa", phải chờ echo kiểu bộ gõ A), KWin `fake_input` (không
  cần trên KDE, toàn quyền giả lập input) → **không làm**.

| Desktop | Khuyến nghị | Ghi chú |
|---|---|---|
| GNOME Wayland (IBus, Ubuntu 22.04/24.04/26.04) | **forward-keys** (prototype) | cần app id thật (GnomeAppMonitor), surrounding đã chứng minh; GNOME 45 có lỗi thứ tự commit→phím (đã sửa ở 46) — không ảnh hưởng chuỗi BS→commit. **GNOME 50: tắt** — mutter 50 bỏ phím forward (§5.2) |
| KDE Plasma Wayland (Fcitx5 frontend `wayland`) | **forward-keys** (prototype) | cần Fcitx5 biết app id (`program`, chưa kiểm trên KWin); KWin master bỏ text-input-v1 (27/02/2026) ⇒ Chromium dùng v3 |
| X11 (mọi desktop) | giữ preedit; **thử nghiệm** sửa bằng phím bơm qua X server khi app chạy module fcitx5-gtk ở chế độ đồng bộ (§5.3, 18/12/2026) | chế độ mặc định của module (bất đồng bộ) đảo thứ tự phím và commit ⇒ preedit. Cần app được mở với `FCITX_ENABLE_SYNC_MODE=1` + `no_underline = "forward-keys"` (hoặc `"forward-keys-x11-sync"` cho Chrome) |
| wlroots (Sway, Hyprland; Fcitx5 `wayland_v2`) | giữ preedit | forward = `zwp_virtual_keyboard_v1`, commit = `input_method_v2` — hai object, thứ tự chưa kiểm |
| Fcitx5 trên GNOME Wayland (frontend `ibus`, vd. Zorin OS) | **forward-keys** (prototype, 09/10/2026) | chỉ ngữ cảnh của chính gnome-shell (host `FcitxGnomeWayland`, §5.1): `program` = `gnome-shell` (hoặc id app `*.desktop` / `window:N` của ngữ cảnh ảo Fcitx5 mới) **và** phiên GNOME Wayland; client IBus khác qua cùng frontend (X11/XWayland, `GTK_IM_MODULE=ibus`) vẫn `FcitxIBus` ⇒ preedit. App id: GnomeAppMonitor như IBus. GNOME 45 / 50: như dòng IBus |

## 1. Bài toán

- Chromium/Electron (và mọi app GNOME Wayland qua text-input-v3) luôn tự vẽ gạch chân preedit
  (LINUX-SPEC §3.1 bảng "Ai tôn trọng không gạch chân"). Muốn không gạch chân phải commit từng
  phím và sửa dấu trên chữ đã commit.
- Đường chuẩn để sửa là `delete_surrounding_text` + `commit`. Ở Chromium nó không tin được:
  - Chromium v3 `ZwpTextInputV3Impl::OnDone` áp delete trước rồi commit (một `done`), dựa trên
    `delete_around_range` của surrounding *đã gửi* (`TODO(crbug.com/40113488)`);
    `WaylandInputMethodContext::OnDeleteSurroundingText` còn ghi "data sent from delete
    surrounding text from exo is broken" (`TODO(crbug.com/40189286)`).
  - `InputMethodAuraLinux::OnDeleteSurroundingText` → `TextInputClient::ExtendSelectionAndDelete`
    → Blink `InputMethodController::ExtendSelectionAndDelete`: đặt selection rồi
    `DeleteSelection()` — phát `beforeinput` nhưng **không kiểm tra** nó bị huỷ hay chưa, sau đó
    `TypingCommand::DeleteSelection` vẫn chạy. Editor tự xử lý `beforeinput` (Draft.js, Lexical
    của Messenger) xoá một lần trong model, DOM bị xoá thêm lần nữa ⇒ đúng triệu chứng 1.0.6
    ("lặp chữ, ⌫ xoá 2 lần trên Messenger web"). VietTelex 1.0.7 đã thêm verify-before-delete
    và ép preedit cho cả họ Chromium.
- Phím BackSpace thật đi đường `keydown` → editor `preventDefault`/tự xoá → Blink tôn trọng.
  Đó là lý do hai bộ gõ tiếng Việt khác — gọi là bộ gõ A (uinput, Fcitx5) và bộ gõ B
  (ForwardKeyEvent, IBus) — "chạy được" ở web.

## 2. Bộ gõ A (uinput) làm thế nào (và vì sao không theo)

Đọc mã nguồn của bộ gõ A (nhánh main, 10/2026):

- Unit systemd server theo user: `User=<proxy>`, `Group=input`,
  `AmbientCapabilities=CAP_SYS_NICE CAP_SYS_PTRACE`; một luật udev chạy
  `setfacl -m u:<proxy>:rw /dev/uinput`. Addon gửi yêu cầu qua socket `SOCK_SEQPACKET` để server
  bắn BackSpace qua thiết bị uinput.
- Hàm thay chữ của addon: gửi `n + 1` BackSpace (thêm 1 nếu đoán có autofill), ngủ
  `pre_delay`/`post_delay` (2–8 ms × n). Phím uinput đi vòng **kernel → compositor → IM** nên IM
  thấy lại chúng ("echo"): addon cho n phím đầu đi qua app, nuốt phím cuối và
  commit trong lúc xử lý nó (còn `sleep_for(2ms)` × 3 chờ surrounding);
  phím người dùng gõ trong lúc chờ bị đệm rồi phát lại; một danh sách app
  (Chrome, Cốc Cốc…) cần "ACK workaround".
- Mô hình bảo mật: một tiến trình chạy nền có quyền ghi `/dev/uinput` (giả lập bất kỳ phím nào
  cho mọi phiên, kể cả màn hình khoá) + `CAP_SYS_PTRACE`. VietTelex từ chối (§1 LINUX-SPEC).
  Ngoài ra echo qua kernel là kênh *khác* với commit của IM ⇒ phải ngủ/chờ, đúng thứ VietTelex
  tránh (một issue của chính bộ gõ A: ngủ trong đường phím).

## 3. Phát hiện chính: compositor đã giữ thứ tự phím forward + commit

### 3.1 GNOME (mutter + gnome-shell, IBus)

- gnome-shell `js/misc/inputMethod.js` (giống nhau ở 42.0, 46.0, main):
  `_onForwardKeyEvent(keyval, keycode, state)` → `this.forward_key(keyval, keycode + 8, …)`;
  `_onCommitText` → `this.commit(text)`.
- mutter `clutter/clutter/clutter-input-method.c`: `clutter_input_method_forward_key` tạo phím
  mang `CLUTTER_EVENT_FLAG_INPUT_METHOD` rồi `clutter_event_put`; `clutter_input_method_commit`
  → `clutter_input_method_put_im_event(CLUTTER_IM_COMMIT)` → cũng `clutter_event_put`. Commit
  mutter **51760692** "clutter: Push commit/delete_surrounding as IM events" (MR !1286, có từ
  3.37.92/3.38.0): *"all actions triggered by the input method (commit and preedit buffer ones,
  but also synthesized key events) queue up the same way, and are thus processed in the exact
  same order than they are given to us."*
- `clutter_input_method_filter_key_event`: phím có cờ `INPUT_METHOD` → không gửi lại cho IM ⇒
  **không có echo**, engine không thấy lại BackSpace của mình.
- `src/wayland/meta-wayland-text-input.c`: `done` được hoãn sang idle `CLUTTER_PRIORITY_EVENTS+1`
  để gom; trước khi một phím IM/không bị lọc được gửi cho client thì `flush_done` (42: trong
  `handle_event` cho phím mang cờ IM; 46+: trong `update`, commit **381048cf**, đóng
  mutter#3090). GNOME **45.x** có hồi quy 7716b62fa2 làm mất flush ⇒ chuỗi *commit → phím* có
  thể đảo (ibus-hangul, mutter#3090); chuỗi của ta là *phím → commit* nên không bị, nhưng phím
  ranh giới sau commit vẫn có thể đảo trên 45 như mọi bộ gõ — Ubuntu không phát hành GNOME 45 LTS.
- Kết quả trên dây Wayland tới Chromium: `wl_keyboard.key(BackSpace)` ×n, rồi
  `zwp_text_input_v3.commit_string` + `done`.
- Kinh nghiệm cộng đồng: chế độ ForwardKeyEvent của bộ gõ B "chạy tốt nhất trên GNOME
  Wayland" (diễn đàn Arch #283571, 2023; gnome-shell 43.3-1 làm hỏng tạm, 43.3-2 sửa).
  Bộ gõ B vẫn ngủ 10–30 ms/phím vì lỗi thứ tự ở *X11 GTK* (`gdk_event_put`), không phải mutter.

### 3.2 KDE (KWin + Fcitx5 frontend `wayland` = zwp_input_method_v1)

- Fcitx5 `src/frontend/waylandim/waylandimserver.h` `forwardKeyDelegate`: phím có keycode và
  không modifier → `sendKeyToVK` → `zwp_input_method_context_v1.key(code-8)` (tự gửi luôn
  release); không keycode → `keysym`. `mayCommitAsText` bỏ qua `\b`.
- KWin `src/inputmethod.cpp`: `InputMethod::key` → `seat()->notifyKeyboardKey` (wl_keyboard,
  đồng bộ); `keysymReceived` → text-input-v2 keysym hoặc `forwardKeySym` → `notifyKeyboardKey`;
  `commitString` → text-input-v3 `commit_string` + `done` ngay. Tất cả trong handler request,
  đúng thứ tự Fcitx5 gửi. (`deleteSurroundingText` gửi `done` riêng ⇒ delete và commit là hai
  lô ở client.)
- KWin bỏ text-input-v1 (commit ef1b092db6, 27/02/2026: "Chromium now has native TextInputV3
  support"; bản Plasma đầu tiên mang thay đổi: chưa kiểm) ⇒ Chromium trên KWin mới dùng v3; các
  bản trước (từ 5.27) còn v1 (wiki Fcitx khuyên `=1` cho KWin). Cả hai: phím đi `wl_keyboard`,
  commit đi text-input — cùng thứ tự trên dây.

### 3.3 Chromium (client)

- `ui/ozone/platform/wayland/host/wayland_keyboard.cc`: `OnKey → ProcessKey → DispatchKey`
  đồng bộ; `InputMethodAuraLinux::DispatchKeyEvent` với context Wayland không lọc ⇒
  `DispatchKeyEventPostIME` ngay.
- `zwp_text_input_v3.cc` `OnDone` → `OnCommitString` → `InputMethodAuraLinux::OnCommit` →
  `InsertText` ngay (ngoài DispatchKeyEvent).
- Phía renderer: phím và `ImeCommitText` đều đi qua `WidgetInputHandler`; **giả định** giữ thứ
  tự (chưa đọc mã renderer, chưa đo) — mục 2–3 của kế hoạch kiểm thử tay (§7) kiểm điều này.
- **GTK/Qt thì không**: GTK đưa `wl_keyboard` vào hàng đợi GDK nhưng phát `commit` ngay khi
  nhận `done`; Qt dùng `QWindowSystemInterface` (bất đồng bộ) cho phím, `sendEvent` cho commit.
  Vì vậy forward-keys **chỉ** cho họ Chromium; app GTK/Qt đã có surrounding text tin được.
- Chromium chạy IME qua module GTK4 (`--gtk-version=4`, không `--enable-wayland-ime`): commit
  đi trên kết nối Wayland *riêng của GTK* ⇒ mất thứ tự. Không phân biệt được từ phía IM
  (cả hai đều là text-input-v3) ⇒ dựa vào xác nhận §6.2 + hướng dẫn cờ trong tab Tương thích.

## 4. Đánh giá 4 phương án

| | 1. KWin (fake_input / IM forward) | 2. GNOME (extension / IBus forward) | 3. libei qua portal | 4. delete+commit một `done` |
|---|---|---|---|---|
| Khả thi | **Có**, qua chính `forwardKey` của Fcitx5 (đã là IM của KWin). `org_kde_kwin_fake_input` không cần | **Có**, qua chính ForwardKeyEvent của IBus (mutter giữ thứ tự). Extension không cần | Có, nhưng phím vào như bàn phím thật → đi qua IM → phải echo/chờ như bộ gõ A | Không chữa được Draft.js (Blink bỏ qua `beforeinput` bị huỷ) |
| Bảo mật | Không thêm quyền. `fake_input`: global hạn chế, `authenticate` của KWin "TODO: make secure" — quyền giả lập toàn hệ | Không thêm quyền. Extension: chạy trong gnome-shell, toàn quyền shell | Phiên RemoteDesktop: quyền giả lập bàn phím toàn phiên cho tiến trình bộ gõ | Không |
| UX | Không hỏi gì; bật cờ trong config | Không hỏi gì. Extension: cài + bật tay, vỡ theo phiên bản shell | Hộp thoại đồng ý ("typically… a dialog"); `persist_mode=2` + `restore_token` (RemoteDesktop v2) nhớ lần sau; chỉ báo "đang điều khiển từ xa" tuỳ DE (chưa kiểm) | — |
| Thứ tự | KWin xử lý request đồng bộ, Chromium đồng bộ | mutter MR !1286 + flush done; Chromium đồng bộ | Hai kênh (EIS vs IM) ⇒ cần chờ echo + đệm phím + timeout | Một `done` nhưng Blink vẫn xoá DOM |
| Lỗi có thể | Chromium qua GTK4 IM; app id chưa biết; BackSpace vào vùng chọn | như trái; GNOME 45; ô shell (Alt+F2) mang id app bên dưới | mất echo, phím người dùng chen giữa, chậm | lặp chữ / xoá 2 lần |
| Bảo trì | Thấp (dùng API có sẵn) | Thấp. Extension: cao (mỗi bản GNOME) | Cao (libei, portal, chính sách từng DE) | — |

**InputCapture portal** là để *bắt* input (Barrier/Input Leap), không phải để giả lập — loại.

## 5. Theo desktop

- **GNOME Wayland** — mọi app gõ qua gnome-shell (client `gnome-shell`, host `IBusWayland`). Cần
  app id thật: `GnomeAppMonitor` (LINUX-SPEC §6.1). Bật forward-keys khi id thuộc họ Chromium,
  surrounding đã chứng minh, ô không phải URL/terminal/số/mật khẩu. Ubuntu 22.04 = GNOME 42 có
  đủ hàng đợi IM (≥ 3.38) và flush cho phím IM; 24.04 = 46 có bản sửa 381048cf.
- **KDE Wayland** — Fcitx5 là IM của KWin (frontend `wayland`, host `FcitxWayland`). App id lấy
  từ `program` của Fcitx5 (có hay không trên KWin: chưa kiểm); thiếu ⇒ id chung ⇒ preedit. Qt/GTK trên KDE đi `fcitx`/Qt
  text-input riêng — không đổi.
- **X11** — giữ preedit mặc định. Chromium X11 tự gạch chân mọi attr (`composition_text_util_pango.cc`).
  Đã đo (§5.3): chỉ khi module fcitx5-gtk của app chạy chế độ đồng bộ thì sửa được bằng phím
  bơm qua X server, đúng thứ tự theo cấu trúc.
- **Fcitx5 trên GNOME Wayland** (Zorin OS, Ubuntu + `im-config -n fcitx5`) — xem §5.1.
- **wlroots** — Fcitx5 `wayland_v2` forward bằng `zwp_virtual_keyboard_v1`, commit bằng
  `zwp_input_method_v2`: hai object, compositor xử lý theo thứ tự nhận nhưng chưa đọc kỹ ⇒ giữ
  preedit (host `FcitxWaylandV2` tách riêng để bật sau).

### 5.1 Fcitx5 trên GNOME Wayland (frontend `ibus`) — 09/10/2026

gnome-shell chỉ nói giao thức IBus D-Bus, nên trên GNOME Wayland Fcitx5 phục vụ nó qua frontend
`ibus` (giả làm ibus-daemon). Nhưng frontend đó cũng phục vụ mọi client IBus khác (app X11 /
XWayland với `GTK_IM_MODULE=ibus`, Qt `QIBusInputContext`) ⇒ `frontend == "ibus"` không đủ.

**Tín hiệu đã chọn (theo từng input context, không dựa env toàn cục):**
`fcitxIBusIsGnomeShell(program, phiênGnomeWayland)` (`common/src/app.cpp`) ⇒ host `FcitxGnomeWayland`.

- gnome-shell tạo ngữ cảnh bằng `create_input_context_async('gnome-shell', …)`
  (`js/misc/inputMethod.js`, 42.0 → main). Fcitx5 `IBusFrontend::createInputContext` giữ tên
  không chung chung làm `program` (chỉ `""`, `QIBusInputContext`, `gtk-im` mới bị thay bằng tên
  tiến trình qua `GetConnectionUnixProcessID`) ⇒ `program() == "gnome-shell"`. Client X11 gửi
  `gtk3-im:<prgname>` / `gtk-im` (→ tên tiến trình, vd. `chrome`) / `QIBusInputContext` — không bao
  giờ là `gnome-shell`.
- Fcitx5 bản có `GnomeAppMonitor` riêng (`src/frontend/ibusfrontend/gnomeappmonitor.cpp`, chỉ bật
  khi desktop GNOME + `XDG_SESSION_TYPE=wayland` + không flatpak, nhận gnome-shell bằng **pid
  người gọi** == pid của `org.gnome.Shell`): engine thấy `VirtualInputContext` (frontend vẫn `ibus`)
  mỗi app, `program` = id ShellApp (`google-chrome.desktop`, `window:12`; overview = `gnome-shell`).
  Tên `*.desktop` / `window:N` không client IBus nào gửi ⇒ cũng nhận là gnome-shell. Addon không
  hỏi được pid người gọi (API công khai không có) ⇒ dùng tên.
- Kèm điều kiện phiên GNOME Wayland (`isGnomeWaylandSession()` của tiến trình Fcitx5,
  `XDG_CURRENT_DESKTOP` chứa GNOME — Zorin là `zorin:GNOME`): trên GNOME X11, ngữ cảnh
  `gnome-shell` chỉ phục vụ ô của chính shell, app X11 có IM module riêng.
- Đã loại: `InputContext::display()` — ngữ cảnh `ibus` nhận focus group mặc định
  (`Instance::defaultFocusGroup` ưu tiên nhóm `wayland:`), giống hệt cho client X11 ⇒ không phân
  biệt được; env `WAYLAND_DISPLAY`/`XDG_SESSION_TYPE` một mình — phiên Wayland vẫn có app
  XWayland; cờ capability — gnome-shell và module GTK đều báo PREEDIT|FOCUS|SURROUNDING.

**Thứ tự:** `IBusInputContext::forwardKeyDelegate` phát signal `ForwardKeyEvent` (keycode − 8,
`bus()->flush()`), `commitStringDelegate` phát `CommitText` — cùng một kết nối D-Bus tới
gnome-shell ⇒ gnome-shell nhận theo thứ tự gửi; `_onForwardKeyEvent` → `forward_key(keyval,
keycode + 8, …)`, `_onCommitText` → `commit()` — từ đây y hệt đường IBus (hàng đợi Clutter MR
!1286, flush `done` 6f316345). Khác IBus duy nhất: không qua ibus-daemon (bớt một chặng, không
thêm kênh). Keycode: addon gửi `Key(BackSpace, 0, 22)` ⇒ Fcitx5 gửi 14 ⇒ gnome-shell cộng 8 =
22 (đúng evdev KEY_BACKSPACE + 8); release do addon gửi (frontend `ibus` không tự thêm).
Cảnh báo GNOME 45 (mutter#3090) áp dụng y như IBus: chỉ ranh giới commit→phím, không ảnh hưởng
chuỗi BS→commit.

**App id:** gnome-shell là client nên `program` là `gnome-shell`. Fcitx5 cũ (không có app
monitor riêng — Zorin 17 / Ubuntu 22.04 Fcitx5 5.0.x, 24.04 5.1.7): addon đã dùng chung
`GnomeAppMonitor` của `linux/common` (cùng cơ chế với engine IBus: theo dõi reply
`GetRunningApplications` mà xdg-desktop-portal-gnome nhận) cho id chung `gnome-shell`. Fcitx5 mới:
`program` của ngữ cảnh ảo là id app luôn (`google-chrome.desktop` → `google-chrome`). Chưa có id
thật (portal thiếu, đang chờ reply, overview, `window:N`) ⇒ id chung ⇒ preedit.


### 5.2 GNOME 50: mutter bỏ phím forward — 11/10/2026

Thử trên Ubuntu 26.04 (GNOME Shell 50.1, mutter 50.1-0ubuntu2.4), VS Code 1.141 + Chromium
Wayland, cả IBus lẫn Fcitx5 5.1.19: `forward-keys` bật đúng (app id, surrounding đã chứng minh)
nhưng **BackSpace forward không tới app**, commit vẫn tới ⇒ "thuw" → "thuư"; xác nhận phát hiện
lệch và về preedit, nhưng chữ đã sai.

Nguyên nhân (mutter, không phải VietTelex/Fcitx5): từ 50.alpha (e68b5882, "Drop virtual device
field from ClutterEvent structs") `clutter_input_method_forward_key` tạo key event với
`source_device = NULL`, mà `clutter_event_key_new` vẫn `g_return_val_if_fail
(CLUTTER_IS_INPUT_DEVICE (source_device), NULL)` ⇒ trả NULL, phím mất (journal có critical
`clutter_event_key_new`). Issue mutter #4853 (bộ gõ tiếng Việt daklak gặp y hệt), sửa bằng
!5121 (2710ddc8) — **chỉ có từ 51.0**, không backport về nhánh `gnome-50`; Ubuntu 26.04 chưa
vá (changelog tới 50.1-0ubuntu2.5).

Xử lý: `GnomeAppMonitor` đọc `org.gnome.Shell` `ShellVersion` lúc khởi động;
`gnome::mutterDeliversForwardedKeys(major)` = `major > 0 && major != 50` (chưa biết ⇒ không);
engine đặt `FieldHints::forwardedKeysDropped` cho host `IBusWayland` / `FcitxGnomeWayland` ⇒
`resolveAppPolicy` giữ preedit. App cài đặt: `launchers.applicability(..., gnome_major=50)` →
`"gnome_50"`, dòng mô tả giải thích. Không có đường thay thế trên GNOME 50:
`delete_surrounding_text` là đúng cái Draft.js/Lexical không theo được (§1).

### 5.3 X11 + Fcitx5: đo các cơ chế, chọn XTest + phím mốc ở chế độ đồng bộ — 18/12/2026

Issue #197 (GNOME X11 + Fcitx5, Chrome và một app chat Electron). Đo trên ARM64 Ubuntu 24.04:
Xvfb riêng, dbus riêng, Fcitx5 5.1.7 (frontend `dbus`), module GTK3 fcitx5-gtk 5.1.1, Chrome 159
`--ozone-platform=x11`. Ngữ cảnh Chrome: `frontend:dbus cap:6000000032` = Preedit |
FormattedPreedit | ClientUnfocusCommit | KeyEventOrderFix | ReportKeyRepeat, **không**
SurroundingText ⇒ host `FcitxOrdered`, không đọc được chữ trước con trỏ. Gõ bằng `xdotool`
200 từ Telex ngẫu nhiên (3 seed), đếm từ sai trên `<textarea>` / `contenteditable`.

| Cơ chế (module bất đồng bộ — mặc định của Chrome) | 0 ms | 12 ms/phím | 40 ms/phím |
|---|---|---|---|
| preedit (hiện có) | 11,5 % / 12,5 % (dấu cách đảo chỗ) | 0 | 0 |
| ⌫ forward qua Fcitx5 rồi commit | 97,5 % | 55 % | 54,5 % |
| forward mọi thứ (Direct hiện có) | 100 % (Chromium X11 bỏ phím forward ngoài ASCII, #186) | 100 % | 100 % |
| ⌫ + phím mốc bơm bằng XTest, commit khi phím mốc về | 18–30 % | 25 % | 33 % |
| như trên, hai vòng phím mốc | 1–3 % | 2–3 % | 1 % |

| Module **đồng bộ** (`FCITX_ENABLE_SYNC_MODE=1`) | 0 ms | 12 ms | 40 ms |
|---|---|---|---|
| preedit | 0 (chữ); 14–22 % khi trộn dấu phẩy/⌫ | 0 | 0 |
| ⌫ forward qua Fcitx5 rồi commit | ~90 % | ~56 % | — |
| `deleteSurroundingText` + commit | ~84 % (Chrome X11 bỏ qua hoàn toàn) | ~84 % | ~84 % |
| **XTest: [mốc, n×⌫, mốc], commit ở mốc thứ hai (chọn)** | **0** † | **0** † | **0** † |

Bản cuối (sau hai sửa ở dưới), module đồng bộ: gõ chữ 3 × 200 từ mỗi ô ở 0 và 12 ms — 0 từ sai;
gõ trộn (⌫ ngay sau phím dấu, dấu phẩy, chấm, Enter, ⌫ sau từ; 3 seed × ~150 từ mỗi ô) ở 0 / 4 /
12 / 40 ms — **khớp từng ký tự** với preedit gõ ở 40 ms (24/24 lượt). Không sự kiện composition
nào (không gạch chân). Chrome không có biến đồng bộ, hoặc `no_underline = "off"`: vẫn preedit.

**† Đính chính 25/12/2026.** Các số "0 từ sai" của đường XTest ở mục này (dòng in đậm của bảng
trên, đoạn ngay trên, hai dòng đầu bảng "Đo vòng 2") chỉ đúng với cách đo khi đó: `xdotool` bấm
rồi nhả từng phím (phím sau không bao giờ xuống khi phím trước còn giữ), trên máy rảnh. Chúng
**không** có nghĩa là đường này không sai chữ: khi hai phím gối nhau (người gõ nhanh luôn gõ như
vậy) hoặc khi máy bận, phím đi thẳng tới app có thể vượt chữ commit ngay trước nó — §5.4 đã gặp
5 / 60 lượt, §5.5 đo lại có hệ thống, tìm ra cơ chế và sửa. Câu "thứ tự trên dây X = thứ tự app
thấy" ở dưới chỉ đúng giữa các **phím** với nhau; chữ commit đi kênh khác.

XIM (`GTK_IM_MODULE=xim`) tệ hơn cả: preedit đã sai 24–42 % ở 12 ms, 99 % ở 0 ms; mọi cơ chế
forward 32–100 %.

**Vì sao.** Module GTK ở chế độ bất đồng bộ trả `TRUE` ngay cho mọi phím; phím Fcitx5 không nhận
được trả lại sau bằng `gdk_event_put` — xếp sau các commit đã tới ⇒ ⌫ forward rơi sau chữ (đo
được, giả thuyết H1). Phím bơm bằng XTest cũng quay về qua IM như phím thật nên cùng bị đẩy lùi.
Ở chế độ đồng bộ module chờ câu trả lời của Fcitx5 cho từng phím ⇒ thứ tự trên dây X = thứ tự
app thấy. Thiết kế đã chọn dựa vào đúng điều đó, không ngủ, không hết giờ (thứ tự không cần đồng
hồ; riêng việc *chờ* phím mốc thì từ 29/12/2026 có giới hạn — §5.6):

- Session ở Direct; mọi sửa trước con trỏ = `XTestFakeKeyEvent` từ tiến trình Fcitx5 (không
  root, không uinput): mốc, n × ⌫, mốc, một lần flush. Mốc = keycode cao nhất không có keysym.
- Phím quay về (`linux/common/src/x11_key_edit.cpp`, `x11edit::Queue`): phím người dùng tới
  trước mốc đầu = gõ trước khi lần bơm tới X server ⇒ giữ lại (kể cả ⌫ — không bao giờ nhầm với ⌫
  của mình); giữa hai mốc chỉ có ⌫ của mình (cho qua tới app); mốc thứ hai ⇒ commit chữ mới rồi
  trả từng phím đang giữ cho Session theo thứ tự. Phím Session không nhận (Enter, phím tắt…) được
  bơm lại giữa hai mốc khác, phím sau chờ nó.
- Phím Session không nhận nhưng chính nó gây ra một lần sửa (dấu cách trả từ về dạng gõ:
  "chuyeenj⌫␣") không được tới app trước lần sửa: lọc lại, giao sau mốc thứ hai
  (`Queue::passAfter`). Trước khi sửa: ⌫ bơm vào ăn mất dấu cách → "chuyệeej".
- Lần sửa thường trả lời chính phím ⌫ người dùng còn đang giữ: bấm giả một phím đang xuống là
  "lặp" với X server và app bỏ một ⌫ ("thoại⌫" → "thoọa"). Trước khi bơm, phím đó được nhả
  (`XQueryKeymap` → nhả giả); lần nhả thật sau đó không đổi chữ.
- Đổi focus / reset khi đang chờ: `abandon` — chỉ commit nếu mọi ⌫ đã tới; phím của mình còn trên
  đường thành "mồ côi" (`x11edit::Orphans`), gặp ở ô khác thì nuốt; phím lạ đầu tiên chấm dứt.
- Test thuần: `linux/common/tests/test_x11_key_edit.cpp` (20 000 thứ tự ngẫu nhiên: kết quả luôn
  = sửa xong rồi mới tới phím người dùng); chính sách: `testX11KeyEditPolicy` trong `test_common.cpp`.

**Bật (chỉ khi người dùng tự làm):**

1. `config.toml`: `[experimental] no_underline = "forward-keys"`.
2. Mở app với `FCITX_ENABLE_SYNC_MODE=1` (vd. sửa dòng `Exec=` trong file `.desktop`:
   `Exec=env FCITX_ENABLE_SYNC_MODE=1 google-chrome …`).
3. Addon đọc `/proc/<pid>/environ` của cửa sổ đang focus (`_NET_WM_PID`). Chrome ghi đè vùng đó
   bằng tiêu đề tiến trình (đo: 1 255 byte, `"7/"` rồi toàn NUL) ⇒ không biết. Khi không biết,
   `"forward-keys"` giữ preedit; `"forward-keys-x11-sync"` coi là đồng bộ — **chỉ dùng khi mọi
   app họ Chromium đều được mở với biến đó**, vì app nào mở thiếu biến sẽ gõ sai (25–33 % ở bảng
   trên). App cài đặt coi cả hai giá trị là "đang bật".

**Điều kiện cứng** (`resolveAppPolicy`): phiên X11 (Fcitx5 không có `WAYLAND_DISPLAY`), frontend
`dbus` + KeyEventOrderFix (`FcitxOrdered`), id họ Chromium, không ghim, không URL/terminal/số/mật
khẩu, XTest có mặt. Thiếu một ⇒ preedit như cũ. Mặc định `off` ⇒ không đổi gì.

**Đo vòng 2 (18/12/2026, cùng máy, nhánh 591c8306, Chrome 159, `--ozone-platform=x11`).** So
với chữ preedit gõ ở 40 ms (cùng chuỗi phím); "đổi focus" = 40 lượt × 2 lần đổi (một lần giữa từ,
một lần ngay sau phím gây sửa: dấu, ê/ơ/đ), so với preedit gõ chậm có nghỉ 300 ms.

| Trường hợp | Kết quả |
|---|---|
| Chrome có biến đồng bộ, `forward-keys-x11-sync`, Xvfb không WM (3 × 200 từ × 2 ô × 0/12/40 ms) | 0/3 600 từ sai †, 0 composition |
| như trên dưới **GNOME Shell 46.0 X11** (mutter 46.2 làm WM + compositor trên Xvfb) | 0/2 800 từ sai †, 0 composition |
| Chrome **không** có biến, `forward-keys-x11-sync` — Xvfb / GNOME | 32–38 % / 39–47 % từ sai ("hòa" → "hoò", "quyển" → "quyêể": commit tới trước ⌫) |
| Đổi focus giữa hai ô (click), 12 ms/phím, nghỉ 0 hoặc 300 ms — Xvfb / GNOME | 0/40, 0/40 / 0/40, 1/40 |
| như trên, 4 ms/phím (Xvfb) | nghỉ 0: 1/40, nghỉ 300: 0/40 |
| như trên, 0 ms/phím — Xvfb / GNOME | nghỉ 0: 40/40 / 40/40; nghỉ 300: 4/40 / 0/40 (preedit cùng kịch bản: 0/40) |
| Đổi cửa sổ (GNOME, `_NET_ACTIVE_WINDOW`), 12 ms | nghỉ 0: 11/40 (preedit: 1/40); nghỉ 300: 1/40 |
| như trên, 0 ms | nghỉ 0: 39/40; nghỉ 300: 4/40 (preedit: 0/40) |

Ba kiểu lỗi khi đổi focus (log addon có thêm dòng chẩn đoán, chỉ trên máy đo):
- **Mất phím người dùng:** gõ nhanh hơn một vòng bơm ⇒ phím bị giữ (Hold) chờ mốc; focus đổi trước
  khi mốc về ⇒ `abandon` bỏ hết phím đang giữ ("tuwf chuyee" → "tư", log `held_dropped=7`).
- **Mất lần sửa cuối:** phím bơm tới X server sau cú click ⇒ lần sửa bị bỏ, ô cũ giữ chữ chưa sửa
  ("hocj" → "hoc", "dd" → "d"). ⌫ mồ côi đều bị nuốt (log), không xoá nhầm ô mới.
- **Đảo dấu cách** ở từ đầu tiên sau khi đổi focus, chỉ ở 0 ms: "mai " → "ma i", "nam" → "na m".
  Fcitx5 nhận phím đúng thứ tự (log) ⇒ đảo trong Chrome; preedit cùng kịch bản không bị.
Ở tốc độ người gõ (≥ 12 ms/phím, click sau phím cuối ≥ vài chục ms) gần như không gặp; đổi cửa sổ
sát phím cuối thì in-place tệ hơn preedit rõ (11 so với 1/40).

**Tín hiệu rẻ để biết Chrome có biến đồng bộ (đã đo, chưa đưa vào mã):** Chrome ghi đè environ của
chính nó, nhưng `chrome_crashpad_handler` (Chrome exec lúc khởi động, rồi tách về init) giữ nguyên
môi trường thừa hưởng; pid của nó nằm trên dòng lệnh mọi tiến trình con
(`--crashpad-handler-pid=N`). Đọc `/proc/<pid>/task/<pid>/children` → `cmdline` một con →
`/proc/N/environ`: ba lần đọc file, một lần mỗi focus. Bản thử: với `"forward-keys"` thường, Chrome
có biến ⇒ `x11Sync=Yes`, gõ tại chỗ 0/1 600 từ sai; Chrome không biến ⇒ `No` ⇒ preedit (12 ms: 0 %;
0 ms: 12,5–14,2 % — đúng mức preedit bất đồng bộ ở bảng trên). Tức là `"forward-keys-x11-sync"` có
thể bỏ. Giới hạn (suy luận, chưa đo): Chromium build không có crashpad, Electron chưa gọi
`crashReporter.start()` ⇒ vẫn "không biết"; flatpak: pid khác namespace.

**Sửa 23/12/2026 (nhánh `wip/197-gnome-frame-focus`).**
- *Focus nằm ở khung cửa sổ (GNOME 44+).* Khung do tiến trình riêng `mutter-x11-frames` vẽ: khung
  là cửa sổ top-level của tiến trình đó (`_NET_WM_PID` = frames), cửa sổ app là con của khung
  (đo trên GNOME Shell 46 X11, cửa sổ Electron khung phía server: khung không có `WM_STATE`, có
  `_MUTTER_FRAME_FOR`; cửa sổ app có `WM_STATE` + `_NET_WM_PID` của app). Bản cũ đi *lên* từ cửa
  sổ đang focus tới `_NET_WM_PID` đầu tiên ⇒ focus ở khung = đọc environ của frames ⇒ `No` ⇒
  preedit tới lần click sau. Nay `x11edit::focusOwner` (thuần, `x11_key_edit.cpp`) theo cấu
  trúc, không theo tên tiến trình: cửa sổ client = cửa sổ có `WM_STATE` (WM đặt cho mọi client,
  ICCCM) ở focus hoặc phía trên; không có tới top-level ⇒ focus ở cửa sổ WM bọc quanh client ⇒
  tìm client có `WM_STATE` bên trong top-level đó (rộng trước, giới hạn), không có thì
  `_NET_ACTIVE_WINDOW` nếu là client. Client không có `_NET_WM_PID` ⇒ không biết (không bao giờ
  lấy pid của khung). Không có WM (X trần, không `_NET_ACTIVE_WINDOW`) ⇒ như cũ. Fcitx5 không
  cho biết pid của client (`InputContext` chỉ có `program()`/`display()`, 5.1.7). Log gỡ lỗi:
  `x11 focus pid=… via=… sync=…`. Test: `testFocusOwnerGnomeFrame`, `testFocusOwnerFallbacks`.
  Lần đo này focus luôn ở cửa sổ app (cả sau khi click thanh tiêu đề) — chưa tái hiện được
  trạng thái focus ở khung trên máy đo; cách sửa suy ra từ mã + cây cửa sổ đo được.
- *Electron ghi đè environ.* Đo `teams-for-linux` (Electron, X11): tiến trình chính 485 byte toàn
  NUL; tiến trình con còn một mẩu dòng lệnh (`ash-count=0 --ozone-platform=x11 …`) — bản cũ đọc
  mẩu đó như biến ⇒ `No` (app mở với tham số `--x=y` cũng vậy). Nay khối nào có mục không phải
  `TÊN=giá-trị` (tên kiểu shell) hoặc mục rỗng ⇒ `Unknown` (`testSyncModeClobberedEnviron`) ⇒
  `"forward-keys-x11-sync"` áp dụng đúng như người dùng khai. Đọc được `Yes` thật cho Electron thì
  **chưa**: không tiến trình nào trong cây giữ environ gốc (không có `chrome_crashpad_handler` —
  `--crashpad-handler-pid=` rỗng; cha là init; con bị ghi đè hoặc không đọc được vì sandbox).

**Chưa kiểm:** app chat Electron (máy đo không có Electron nào), Firefox (mặc định đã đồng bộ
nhưng không phải họ Chromium ⇒ không bật), flatpak (máy đo cài được Chromium Flathub nhưng `bwrap`
không chạy: "Can't mount proc on /newroot/proc" ⇒ chưa biết module IM nào được dùng; runtime 25.08
có sẵn `im-fcitx5.so`, quyền D-Bus của app không gồm `org.fcitx.Fcitx5` ⇒ đoán là qua
`org.freedesktop.portal.Fcitx`), GNOME có GPU thật / nhiều màn hình (GNOME ở trên chạy llvmpipe,
không logind — bus hệ thống riêng). Chế độ đồng bộ làm mỗi phím chờ một vòng D-Bus tới Fcitx5 — độ
trễ chưa đo trên máy thật.

### 5.4 X11: dạng bơm ngắn `x11_edit = "short"` (#197) — 25/12/2026 — **đã bỏ ở 2.0.4**

> **29/12/2026 — tuỳ chọn này đã bị bỏ.** Có trong Linux 2.0.0–2.0.3. Người báo #197 thử trong
> phiên điều khiển từ xa của họ: độ trễ không đổi (số đo dưới đây, trên máy đo: dạng ngắn bớt
> khoảng 1 ms mỗi lần sửa nhưng không làm khung hình trống giữa xoá và chèn ngắn lại — thứ người
> dùng thấy qua đường truyền), và lần "treo" họ gặp chỉ xuất hiện sau khi bật nó (§5.6). Từ 2.0.4 khoá `x11_edit` bị bỏ qua (mọi giá trị = dạng mặc định), mã của dạng ngắn và
> phím mốc thứ hai bị gỡ. Hướng dẫn rút ra: **qua phiên điều khiển từ xa nên dùng preedit (gạch
> chân)** — ở đó người báo không thấy trễ. Phần dưới giữ lại làm hồ sơ của lần thử.

**Bài toán.** Người báo #197 (phiên xrdp, Ubuntu 24.04 x86_64, một app chat Electron) thấy một
nhịp trễ mỗi lần chữ có dấu thay chữ thường, kể cả gõ chậm; nhật ký của họ: mỗi lần sửa mất
7–17 ms, `held=0`. Ở dạng §5.3 một lần sửa có n ⌫ là 4 + 2n sự kiện phím, mỗi sự kiện là một vòng
đồng bộ client → Fcitx5; chữ cũ biến mất khi app xử lý ⌫↓ và chữ mới chỉ được commit hai sự kiện
sau đó (⌫↑, mốc↓). Mục này thử rút ngắn hai khoảng đó mà không đổi dạng mặc định.

**Từng thành phần của dạng §5.3 để làm gì** (đọc mã + đo lại):

- *Mốc mở.* Tách ⌫ của người dùng đang trên đường (gõ trước khi lần bơm tới X server) khỏi ⌫ của
  mình. Bỏ mốc mở thì ⌫ người dùng bị đếm là của mình và ⌫ của mình thành "của người dùng": với
  chuỗi đang trên đường `⌫ x` kết quả là `x ⌫` — đảo phím. Không bỏ được.
- *Mốc đóng.* Là sự kiện chứng minh "app đã xử lý xong mọi ⌫↓" (chế độ đồng bộ: client xử lý
  xong phím trước rồi mới đưa phím sau cho IM). Về thứ tự thì sự kiện nào tới sau ⌫↓ cuối cũng
  chứng minh được điều đó — nhưng xem "commit ở lần nhả" bên dưới: nó phải là một lần **bấm**
  phím mà IM nuốt.
- *`liftIfDown` (`XQueryKeymap`).* Lần sửa thường trả lời chính phím ⌫ người dùng còn giữ; bấm giả
  một phím đang xuống là "lặp". Đo: `XQueryKeymap` p50 ≈ 25 µs, p99 ≈ 0,1–0,3 ms (2 000 lượt,
  Xvfb và xorgxrdp) — dưới 1 % một lần sửa. Thay bằng trạng thái tự theo dõi từ phím IM thấy thì
  kém tin hơn X server (lần nhả đang trên đường, phím bấm ở ngữ cảnh khác) mà không được gì ⇒
  **không làm**.

**Hai cách đã thử và bỏ — commit ở lần nhả phím.** Bản đầu bơm `[mốc↓, n×⌫, mốc↑]` (4 sự kiện
thay vì 6) và commit ở sự kiện đầu tiên sau ⌫↓ cuối, tức ⌫↑ (phím đó vẫn tới app); bản hai bơm
`[mốc↓, …, ⌫↓, mốc↑, ⌫↑]` và commit ở mốc↑ (IM nuốt). Cả hai đúng ở 0 ms và 12 ms/phím nhưng ở
4 ms/phím với phím chồng nhau (phím sau xuống trước khi phím trước lên) thì sai 1–4 từ / 200 ở
4/4 và 2/6 lượt (Chrome, `contenteditable`): "bộ và" → "b ộvà", "tôi thì" → "t ôithì". Nhật ký
hai phía cho một lần sai: Fcitx5 commit lúc …921,96 ms; phím cách của người dùng tới Fcitx5 lúc
…925,00 ms (3 ms **sau**); trang web nhận `keydown ' '` lúc …926,2 và `insertText 'ống'` lúc
…926,8. Tức là chữ commit ở một lần **nhả** phím bị Chromium áp dụng muộn hơn phím bấm kế tiếp.
Trong mã Chromium (`ui/base/ime/linux/input_method_auralinux.cc`) kết quả IME đến trong lúc xử
lý một lần bấm phím bị IM nuốt được gửi kèm một `keydown` giả (`DispatchImeFilteredKeyPressEvent`
rồi `InsertText`), còn ở lần nhả chỉ có `InsertText`; vì sao đường thứ hai bị phím sau vượt thì
chưa xác minh (phỏng đoán: hàng đợi ưu tiên phím của renderer). Cùng tham số, dạng §5.3 (commit
ở mốc↓): 6/6 lượt đúng. Kết luận dùng cho thiết kế: **chữ mới chỉ được gửi trong lúc xử lý một
lần bấm phím mốc; không bao giờ ở lần nhả, dù của ⌫ hay của mốc.**

**Dạng ngắn (đã cài, tắt mặc định).** Thêm phím mốc thứ hai T (keycode trống kế tiếp):

```
mặc định ("bracket"):  S↓ S↑  ⌫↓ ⌫↑ … ⌫↓ ⌫↑  S↓ S↑        commit ở S↓ thứ hai  (sự kiện 2n+3)
ngắn ("short"):        S↓     ⌫↓ ⌫↑ … ⌫↓  T↓  ⌫↑ S↑ T↑     commit ở T↓          (sự kiện 2n+1)
```

Vẫn 4 + 2n sự kiện, nhưng với n = 1 chữ mới ra ở sự kiện thứ 3 thay vì thứ 5, và chỉ còn một sự
kiện giữa ⌫↓ cuối và commit thay vì hai. `x11edit::Queue` không đổi một dòng: với nó cả hai phím
mốc là "mốc" (`markerCode`), lần bấm mốc đầu mở, lần bấm mốc sau đóng, mọi lần nhả mốc bị nuốt.
Thứ tự bơm nằm trong hàm thuần `x11edit::editWire`.

**Lập luận thứ tự của dạng ngắn** (cùng nền với §5.3):

1. Client đồng bộ ⇒ khi T↓ tới IM, app đã xử lý mọi phím IM cho qua trước nó; T↓ nằm sau ⌫↓ thứ n
   trong cùng một lượt bơm ⇒ lúc commit mọi ⌫ đã được áp dụng. ⌫↑ không đổi chữ nên được phép tới
   sau commit (trang web thấy: `keydown ⌫`, xoá, chèn chữ mới, `keyup ⌫`).
2. Commit gửi trong lúc xử lý T↓ — một lần bấm phím bị nuốt, đúng điều kiện đã đo là an toàn.
3. Phím người dùng tới trước S↓ (gõ trước khi lượt bơm tới X server) bị giữ, ⌫ cũng vậy, và được
   trả theo thứ tự sau commit; phím tới sau T↓ gặp hàng đợi rảnh ⇒ xử lý bình thường, sau chữ mới.
4. Sau commit chỉ còn ba lần nhả (⌫↑, S↑, T↑): lần nhả không mở, không đóng được lượt sửa nào, và
   không bị đếm là ⌫ của lượt sau (chỉ lần bấm mới được đếm) ⇒ lượt sửa kế tiếp bắt đầu ngay khi
   chúng còn trên đường cũng không lẫn.
5. Phím người dùng rơi vào giữa hai sự kiện giả của một lượt bơm: như dạng mặc định (giữ lại tới
   mốc đóng; giới hạn cũ — hai phím người dùng `⌫ x` cùng rơi vào trong thì đảo — vẫn còn, cửa sổ
   là vài chục µs của một lần flush).
6. Không có đồng hồ. Client không trả phím nào ⇒ phím người dùng bị giữ tới khi đổi focus / reset
   (`abandon`: không commit, phím của mình thành mồ côi) — như dạng mặc định. **Đó là một lỗi
   (ô nhập "chết"), đã sửa cho cả hai dạng: §5.6.**
7. Bảng phím chỉ có một keycode trống ⇒ `editWire` trả về dạng mặc định. Keycode thứ hai chỉ được
   coi là mốc sau khi đã bơm nó ít nhất một lần ⇒ không bật thì không đổi gì.

**Bật:** thêm `x11_edit = "short"` dưới `[experimental]` (cùng chỗ với `no_underline`); chỉ đặt
trong file, áp dụng ngay. Nhật ký gỡ lỗi (`VIETTELEX_DEBUG=1`) thêm vào dòng `x11 edit back`:
`ev=` số sự kiện phím quay về tới lúc commit, `us=` thời gian tới lúc commit, `gap_us=` từ lúc ⌫↓
cuối được cho qua tới lúc commit (chặn trên của quãng app không có chữ cũ lẫn chữ mới, nhìn từ
IM); dòng `field …` có `x11Edit=short`.

**Đo (25/12/2026, nhánh `wip/197-fewer-roundtrips` commit 5f323384; ARM64 Ubuntu 24.04, Xvfb riêng
không WM, Fcitx5 5.1.7, fcitx5-gtk 5.1.1 đồng bộ, `forward-keys-x11-sync`; Chrome
`--ozone-platform=x11` và một app chat Electron mở một trang thử có `<textarea>` +
`contenteditable`).** Mỗi lượt gõ 200 từ tiếng Việt ngẫu nhiên bằng Telex (3 seed), phím bơm bằng
XTest ở 0 / 4 / 12 ms mỗi phím, có và không chồng phím (phím sau xuống trước khi phím trước lên);
so chữ trong ô với đúng chuỗi từ đã chọn (không so với preedit). 60 lượt = 12 000 từ ≈ 19 600 lần
sửa cho mỗi dạng (Chrome 36 lượt, Electron 24 lượt ở 0 và 4 ms). Thời gian lấy từ nhật ký gỡ lỗi;
"trang" = `input` event trong trang (`deleteContentBackward` → `insertText`).

| Trung vị của p50 mỗi lượt | mặc định | ngắn |
|---|---|---|
| Sự kiện phím tới lúc commit, n = 1 / 2 / 3 (≥ 4 ms/phím) | 5 / 7 / 9 | 3 / 5 / 7 |
| Từ lúc bơm tới lúc commit, 4–12 ms/phím — Chrome | 3,0–3,2 ms | 1,9–2,2 ms |
| như trên — Electron (4 ms/phím) | 3,0 ms | 1,8–1,9 ms |
| như trên ở 0 ms/phím (các lần sửa nối đuôi: 3 lần nhả của lần trước đi trước) | 4,0–4,1 ms | 3,8–4,1 ms |
| ⌫↓ cuối → commit, nhìn từ IM (`gap_us`) — Chrome / Electron | 1,15 / 1,2 ms | 0,60 / 0,55 ms |
| xoá → chèn, nhìn từ trang — Chrome / Electron | 1,9–2,1 / 2,0–2,4 ms | 1,4–1,75 / 1,5–1,8 ms |
| Lần sửa có một khung hình (`requestAnimationFrame`) rơi vào giữa xoá và chèn | 2 957 / 19 640 = 15,1 % | 2 365 / 19 640 = 12,0 % |
| `held` > 0 ở 4 ms/phím (phím người dùng phải chờ lần sửa) | 272 / 7 856 lần sửa | 209 / 7 856 |
| Sự kiện composition | 0 | 0 |

**Quãng nhìn thấy được** (chụp điểm ảnh vùng chữ ~18 000 lần/giây quanh một lần sửa `a` + `s` →
`á`, gõ chậm, mỗi dạng 150 lần mỗi dòng):

| Nơi chụp | mặc định: có khung hình trống / kéo dài | ngắn |
|---|---|---|
| Chrome trên Xvfb | 16 / 150, 16,4 ms | 9 / 150, 16,4 ms |
| Electron trên Xvfb | 18 / 150, 16,5 ms | 21 / 150, 16,3 ms |
| Chrome trên Xorg + xorgxrdp, chụp ở cửa sổ client RDP (xrdp 0.10.7 → FreeRDP 3, loopback) | 17 / 150, 44 ms | 12 / 150, 44 ms |

"Khung hình trống" = đúng ảnh của ô khi chưa có chữ: chữ cũ đã mất, chữ mới chưa có. Khi một khung
hình của Chromium rơi vào quãng giữa xoá và chèn thì người dùng thấy ô trống trọn một khung hình
(16 ms tại chỗ); **qua RDP khung hình trống đó ở lại ~44 ms** — đủ để thấy nháy, khớp với mô tả ở
#197. Dạng ngắn chỉ làm hẹp cửa sổ để khung hình rơi vào (15,1 % → 12,0 % số lần sửa theo
`requestAnimationFrame`; theo điểm ảnh 51 / 450 → 42 / 450, chưa đủ mẫu để khẳng định), không làm
khung hình trống ngắn lại, và không thể bỏ hẳn: giữa ⌫ và commit luôn còn ít nhất một vòng phím.
Trên máy người báo mỗi vòng phím dài hơn ở đây 3–6 lần (7–17 ms cho 5 sự kiện) nên phần được lợi
tính theo ms lớn hơn, nhưng chưa đo được ở đó.

**Chữ sai — lỗi có sẵn của đường Direct trên X11, không riêng dạng nào.** Trong 60 lượt mỗi dạng:

| | mặc định | ngắn |
|---|---|---|
| Lượt có chữ sai (mỗi lượt 2 từ dính nhau) | 5 / 60 | 3 / 60 |
| — dấu cách tới trước chữ vừa sửa ("à nối" → " ànối", "ừ ừ", "với thầy" → "v ớithầy", "học khỏe") | 4 | 0 |
| — dấu cách tới trước một chữ thường vừa commit, không có lần sửa nào ("sinh mềm" → "sin hmềm", "viên xấu" → "viê nxấu") | 1 | 3 |
| Ở 12 ms/phím (12 lượt mỗi dạng) | 0 | 0 |

Cả hai kiểu là một: chữ đi bằng commit, còn dấu cách (phím Session không nhận) đi tiếp như phím
thường, và khi Chromium đang bận thì nó áp dụng phím thường đó trước chữ commit ngay trước (xem
nhật ký hai phía ở trên; một lượt mặc định sai đúng lúc mỗi lần sửa mất 30–78 ms thay vì 3 ms). Kiểu
thứ hai không dính gì tới ⌫ hay phím mốc. Chỉ gặp ở 0 và 4 ms/phím (≥ 250 phím/giây), nhưng một
máy chậm thì gặp ở tốc độ thấp hơn. Dạng ngắn không sinh thêm kiểu lỗi nào và không gặp kiểu thứ
nhất lần nào (sau commit còn ba lần nhả trước khi phím người dùng kế tiếp tới app, dạng mặc định
chỉ có một) — nhưng 0 / 60 so với 4 / 60 chưa đủ để nói là hết.

**Hướng sửa đã thử, chưa đưa vào mã** (bản sửa thật, khác hướng này: §5.5)**.** Bản thử chỉ có trên máy đo: khi đường sửa X11 đang bật,
phím in được mà Session không nhận (dấu cách, dấu câu) cũng được gửi bằng commit thay vì để đi
tiếp như phím — đúng điều `x11Drain` vẫn làm với phím bị giữ. Cùng các ô 0 và 4 ms/phím (Chrome +
Electron, dạng ngắn): 47 / 47 lượt đúng từng ký tự (9 400 từ; một lượt thứ 48 bị loại vì IM chưa
gắn lại sau khi khởi động lại Fcitx5, 0 lần sửa), so với 3 / 48 lượt sai của dạng ngắn và 5 / 48
của dạng mặc định khi chưa có bản thử. Chưa làm vì đổi hành vi của cả dạng mặc định (app nghe
`keydown` của dấu cách sẽ thấy khác) và Enter / Tab vẫn là phím thường nên vẫn có thể vượt chữ
commit; cần quyết định riêng.

**Chưa kiểm / còn mở:** x86_64; đường RDP thật có độ trễ mạng (ở đây loopback); GNOME X11 (lần này
Xvfb không WM); app chat mà người báo dùng (ở đây một app Electron khác mở trang thử); ô GTK / Qt
không dùng đường này (chỉ app họ Chromium) nên không có gì để đo; Wayland không liên quan. Lỗi dấu
cách vượt chữ commit ở trên cần sửa riêng cho cả hai dạng — đã sửa, §5.5.

### 5.5 X11: thứ tự giữa phím và chữ commit — 25/12/2026

**Lỗi.** Trên đường sửa X11 (§5.3, cả hai dạng bơm của §5.4) chữ đi bằng commit của IM, còn phím
Session không nhận (dấu cách, dấu câu, số, Enter, Tab, ⌫, mũi tên, phím tắt) đi tiếp tới app như
phím. Phím gõ ngay sau một chữ có thể tới app **trước** chữ đó: "sinh mềm" → "sin hmềm"; Enter gửi
dòng thiếu chữ cuối; ⌫ xoá nhầm chữ đứng trước. Lỗi có trong bản đang phát hành (1.0.45–1.0.46,
chỉ khi người dùng tự bật `no_underline` và mở app ở chế độ đồng bộ).

**Tái hiện** (máy đo §5.3: ARM64 Ubuntu 24.04, 4 nhân, Xvfb không WM, Fcitx5 5.1.7, fcitx5-gtk
5.1.1, Chrome 159 và một app Electron (Electron 45, Chromium 156) mở trang thử; phím bơm bằng XTest từ một
chương trình C, trang đọc lại qua CDP, so khớp từng ký tự):

- Chắc chắn, không cần máy bận — hai phím gối nhau (phím sau xuống khi phím trước chưa lên):
  `b↓ 1↓ b↑ 1↑` → "1b"; `b↓ Enter↓` → xuống dòng rồi mới "b"; `b↓ ,↓` → ",b"; `a b↓ ⌫↓` → "b"
  (đúng là "a"); `b↓ 1↓ 2↓ 3↓` → "1b23" (đúng **một** phím vượt). `b↓ b↑ 1↓` hoặc `b↓ Shift↓ 1↓`
  thì đúng: một sự kiện phím bất kỳ chen giữa là đủ. Gõ 100 từ mà chữ cuối mỗi từ gối lên dấu
  cách: từ nào kết thúc bằng một chữ thường cũng sai ("sinh em" → "sin he m"), từ kết thúc bằng
  phím dấu (có lần sửa) thì đúng.
- Khi máy bận (3 vòng lặp chiếm CPU trên 4 nhân), cả phím **không** gối nhau cũng vượt, kể cả
  vượt chữ của một lần sửa đã xong: `a s` rồi `n` sau 5–8 ms → "ná" (3 / 354 lần ở bản thử chỉ
  có quy tắc 1–2 bên dưới; bản 1.0.46 cùng kiểu: "à à" → " àà").
- Preedit (cùng Chrome đồng bộ, `no_underline = "off"`) không bị: `b↓ 1↓` → "b1", 100 từ gối
  phím đúng hết. Lỗi là của riêng đường Direct trên X11.

**Cơ chế.** Đã chứng minh (nhật ký D-Bus, một thư viện chèn vào Chrome ghi lại lúc gọi/trả
`ProcessKeyEvent`, lúc luồng D-Bus nhận từng tin và lúc chữ được áp dụng; mã nguồn các bên):

1. fcitx5-gtk (GTK3) ở chế độ đồng bộ gọi `ProcessKeyEvent` chặn luồng chính của app, từng phím
   một (module tắt hẳn kiểu gọi gộp). Phím IM không nhận được áp dụng **ngay trong lời gọi đó**
   (ngữ cảnh GTK dự phòng gõ ký tự của phím).
2. Chữ commit là **tín hiệu** D-Bus `CommitString`. Luồng D-Bus của app nhận nó và xếp một việc
   vào vòng lặp chính; việc đó chỉ chạy ở một vòng sau.
3. Chromium xử lý **một** sự kiện X mỗi vòng (`XSourceDispatch` → `Connection::Dispatch()`),
   nguồn X và việc của tín hiệu cùng độ ưu tiên, nguồn X đứng trước. Vậy tín hiệu đã xếp hàng
   được áp dụng sau **đúng một** sự kiện X nữa nếu có sự kiện đang chờ ("1b23").
4. Với client có `KeyEventOrderFix` (mọi client của đường này), Fcitx5 **giữ lại** mọi thứ
   engine gửi trong lúc xử lý `ProcessKeyEvent` và chỉ gửi sau khi câu trả lời đã đi
   (`InputContextEventBlocker` trong frontend `dbus`; nhật ký D-Bus: trả lời số 10197, tín hiệu số
   10198). Luồng chính của app thức dậy vì câu trả lời trong khi luồng D-Bus còn đang đọc tín
   hiệu: hai luồng đua nhau. Máy rảnh thì tín hiệu kịp xếp hàng trước vòng kế (mục 3: một sự
   kiện); máy bận thì trễ thêm một, hai vòng — đo được trường hợp `mốc↓` trả lời xong, `mốc↑` và
   `n↓` đều được xử lý rồi chữ của lần sửa mới tới. Đây là lý do thiết kế §5.3 ("commit ở mốc↓,
   mốc↑ che phía sau") vẫn sai lác đác ở §5.4.
5. Lọc phím đứng sau chữ commit không cứu được phím không gõ ra chữ: Chromium giữ lần bấm phím
   bị lọc gần nhất và phát nó làm `keydown` cho commit một ký tự tới sau
   (`ime_filtered_key_event_`, `NeedInsertChar`) — đo được: ⌫ bị lọc vẫn xoá, còn chữ thì mất.

Suy luận, chưa đo trực tiếp: thứ tự hai nguồn trong cùng một vòng của GLib (theo mã GLib và số đo
"đúng một phím"); Chromium 156 của Electron có cùng các đoạn mã đó (kết quả đo giống Chrome 159).

**Sửa** (`x11_key_edit.h` mục "Keys and commits"; `viettelex.cpp`: `x11Commit`, `x11Live`,
`x11Finish`, `keyEvent`). Nguyên tắc: không bao giờ để một chữ commit còn trên đường khi một
phím của người dùng có thể tới app.

1. **Chữ Session gõ ra đúng như phím thì để chính phím đó tới app** (`x11edit::ownKey`): phím
   không bị lọc, không có commit nào. Đây là phần lớn các phím (mọi chữ cái thường / hoa không
   đổi). Điều kiện: lần bấm đang được xử lý trực tiếp (không phải phím bị giữ được trả lại sau),
   Session nhận phím và chỉ gõ đúng một ký tự bằng ký tự của phím, không Ctrl / Alt / Super,
   không có gì của mình còn trên đường.
2. **Chữ khác của một lần bấm phím** (`w` → "ư", chữ tự viết hoa, ngoặc cong, gõ tắt không xoá
   gì…) **được commit ở một phím mốc**, như một lần sửa không có ⌫ (`Queue::begin(0, chữ)`): bơm
   `mốc↓ mốc↑ mốc↓ mốc↑`, commit khi `mốc↓` thứ hai về. Phím người dùng tới trước đó bị giữ và
   trả lại theo thứ tự như ở mọi lần sửa.
3. **Mọi commit trên đường này đi trước câu trả lời của phím** (`x11Commit`): gỡ cái chặn của
   Fcitx5 quanh đúng lần commit đó (`setBlockEventToClient(false)` … `(true)`; thứ gì bị giữ từ
   trước được gửi trước, đúng thứ tự). Tín hiệu nằm trên dây trước câu trả lời.
4. **Phần còn lại** (`Queue::commitInFlight`): commit từ ngoài một sự kiện phím (chọn gợi ý, công
   cụ văn bản, `abandon`) hoặc một phím thật bị X server xếp chen giữa `mốc↓` và `mốc↑`. Khi đó
   chữ cái không đi bằng phím (quy tắc 1 từ chối) mà qua phím mốc, và ký tự của phím Session
   không nhận (dấu cách, dấu câu, số) cũng được commit qua phím mốc (`textBehindCommit`).

**Vì sao đúng thứ tự** (theo cấu trúc, không theo thời gian):

- Phím với phím: cùng một kênh, app xử lý theo thứ tự X (§5.3). Quy tắc 1 đưa chữ thường vào
  chính kênh đó.
- Commit gửi trong sự kiện phím *n*, trước câu trả lời: luồng D-Bus của app đọc socket theo thứ
  tự nên xếp tín hiệu vào vòng lặp chính **trước khi** đưa câu trả lời cho luồng chính; lời gọi
  chặn chỉ trở về sau đó. Vòng kế tiếp chạy nguồn X (một sự kiện, *n* + 1) rồi tín hiệu. Vậy chỉ
  sự kiện *n* + 1 có thể đứng trước chữ.
- Trên đường này commit trong sự kiện phím chỉ xảy ra ở `mốc↓` đóng (lần sửa, quy tắc 2, 4) — sự
  kiện *n* + 1 là `mốc↑` của chính nó (dạng ngắn: `⌫↑`), không đổi chữ. Mọi phím người dùng tới
  IM trước `mốc↓` đóng đều đang bị giữ; chúng được trả lại ngay trong sự kiện đó: chữ thành
  commit **cùng kênh, sau** chữ của lần sửa; phím không gõ ra chữ được bơm lại qua X server nên
  tới sau `mốc↑`.
- `commitInFlight` đếm đúng điều trên: commit gửi trong sự kiện *n* ⇒ *n* (phần còn lại) và
  *n* + 1 là "còn trên đường"; commit gửi ngoài sự kiện phím ⇒ app có thể đọc nó muộn tới lúc
  nhận câu trả lời của sự kiện phím kế *K* ⇒ *K* và *K* + 1.

**Không phủ được** (vẫn có thể sai, đã ghi trong test): một phím **không gõ ra chữ** (Enter, ⌫,
Tab, mũi tên, phím tắt) là một trong hai sự kiện phím ngay sau một commit từ ngoài sự kiện phím,
hoặc bị X server xếp đúng vào giữa `mốc↓` và `mốc↑` (hai sự kiện giả của cùng một lần flush; với
bàn phím thật cửa sổ này cỡ micro giây). Phím đó đi tiếp như phím và có thể đứng trước chữ. Lọc
nó thì gặp mục 5 của cơ chế. Bàn phím có phím chết / Compose: chữ thường nay đi qua ngữ cảnh GTK
dự phòng của app nên ghép với phím chết đứng trước như khi không có bộ gõ — chưa đo.

**App và trang web thấy gì khác** (đo bằng trang ghi `keydown` / `keypress` / `beforeinput` /
`input` / `keyup`, Chrome 159):

| Phím | 1.0.46 | Nay |
|---|---|---|
| chữ thường (`a`) | `keypress` → `beforeinput` → `input` (không có `keydown`; `keyup` của phím tới **trước** chữ) | `keydown` (key "a", keyCode 65) → `keypress` → `beforeinput` → `input` → `keyup`: y như gõ không có bộ gõ |
| chữ Session đổi, không xoá gì (`w` → "ư") | `keypress` "ư" → `beforeinput` → `input`, ngay | như cũ nhưng muộn hơn một vòng phím mốc (đo 1,7 ms trên máy rảnh), trước đó trang thấy thêm một `keyup` của phím mốc (key rỗng, keyCode 0) — lần sửa có ⌫ vốn đã vậy |
| lần sửa (`a` `s` → "á") | `keydown` ⌫ → xoá → chữ mới | không đổi |
| dấu cách, dấu câu, số, Enter… | phím thật | không đổi |

- Trang chặn `keydown` của chữ cái (ô chỉ nhận số, phím tắt một chữ) nay chặn được chữ thường —
  như khi gõ không có bộ gõ; trước đây chữ vẫn vào vì là commit. Session không biết phím bị
  chặn: phím dấu gõ tiếp sau đó sẽ gửi ⌫ cho một chữ không có trên màn hình. (Trang chặn
  `beforeinput` thì trước đây cũng vậy.)
- Enter, Tab, ⌫, Delete, Escape, mũi tên, F1–F12, mọi tổ hợp có Ctrl / Alt / Super: **vẫn là
  phím thật**, không bao giờ thành chữ. Dấu cách, dấu câu, số: vẫn là phím thật, trừ trường hợp
  hiếm ở quy tắc 4.
- Giữ phím (lặp): mỗi lần lặp của chữ thường là một phím thật; lặp `w` → mỗi "ư" một vòng phím
  mốc, các lần lặp tới trong lúc đó bị giữ rồi commit theo thứ tự.
- Ô mật khẩu, URL, terminal, app không thuộc họ Chromium, Wayland, chế độ bất đồng bộ, IBus:
  không dùng đường này ⇒ không đổi gì. (Frontend IBus không có đường sửa X11.)

**Phạm vi và lối thoát.** Chỉ nơi đường sửa X11 đang chạy (`no_underline = "forward-keys"` /
`"forward-keys-x11-sync"`, phiên X11, frontend `dbus` + KeyEventOrderFix, app họ Chromium ở chế độ
đồng bộ — điều kiện cứng của §5.3). Ở đó cách mới là **mặc định**. Lối thoát chỉ đặt trong file:
`[experimental] x11_key_after_commit = "raw"` ⇒ đúng hành vi 1.0.46 (mọi chữ là commit, gửi sau
câu trả lời; phím Session không nhận đi thẳng ngay). Dòng nhật ký `key …` có thêm `x11=key` /
`x11=marker` / `x11=text` cho quy tắc 1 / 2 / 4.

**Kết quả đo** (cùng máy; "cũ" = addon dựng từ `main` 949cf228, "mới" = nhánh này; hai bản chạy
**cùng lúc** trên hai Xvfb riêng, thêm hai phiên Electron cùng lúc ⇒ máy luôn bận, tải 5–10 trên
4 nhân — khắc nghiệt hơn máy người dùng; mỗi lượt gõ 200 từ ngẫu nhiên (lượt trộn: 150 từ + dấu
phẩy, chấm, số, Enter, ⌫), so khớp từng ký tự; số = lượt sai / lượt chạy):

| Lượt (loại, dạng bơm `x11_edit`, nhịp, kiểu gõ) | Chrome cũ | Chrome mới | Electron cũ | Electron mới |
|---|---|---|---|---|
| chữ + trộn, cả hai dạng, 0,5 ms (dồn dập: gần như mọi phím bị giữ rồi commit), cả ba kiểu gõ | 0 / 84 | 0 / 84 | 0 / 60 | 0 / 60 |
| chữ, mặc định, 2 ms, bấm–nhả từng phím | 0 / 8 | 0 / 8 | 0 / 4 | 0 / 4 |
| chữ, mặc định, 2 ms, phím gối nhau | 0 / 8 | 0 / 8 | 0 / 4 | 0 / 4 |
| chữ, mặc định, 2 ms, chữ cuối từ gối lên dấu cách | 3 / 8 | 0 / 8 | 0 / 4 | 0 / 4 |
| chữ, mặc định, 4 ms, bấm–nhả từng phím | 4 / 8 | 0 / 8 | 0 / 4 | 0 / 4 |
| chữ, mặc định, 4 ms, phím gối nhau | 4 / 8 | 0 / 8 | 1 / 4 | 0 / 4 |
| chữ, mặc định, 4 ms, chữ cuối từ gối lên dấu cách | 7 / 8 | 0 / 8 | 4 / 4 | 0 / 4 |
| chữ, mặc định, 12 ms, bấm–nhả từng phím | 3 / 4 | 0 / 4 | 1 / 4 | 0 / 4 |
| chữ, mặc định, 12 ms, phím gối nhau | 1 / 4 | 0 / 4 | 1 / 4 | 0 / 4 |
| chữ, mặc định, 12 ms, chữ cuối từ gối lên dấu cách | 4 / 4 | 0 / 4 | 4 / 4 | 0 / 4 |
| chữ, ngắn, 2 ms, bấm–nhả từng phím | 1 / 8 | 0 / 8 | 0 / 4 | 0 / 4 |
| chữ, ngắn, 2 ms, phím gối nhau | 0 / 8 | 0 / 8 | 0 / 4 | 0 / 4 |
| chữ, ngắn, 2 ms, chữ cuối từ gối lên dấu cách | 3 / 8 | 0 / 8 | 0 / 4 | 0 / 4 |
| chữ, ngắn, 4 ms, bấm–nhả từng phím | 0 / 8 | 0 / 8 | 1 / 4 | 0 / 4 |
| chữ, ngắn, 4 ms, phím gối nhau | 0 / 8 | 0 / 8 | 0 / 4 | 0 / 4 |
| chữ, ngắn, 4 ms, chữ cuối từ gối lên dấu cách | 7 / 8 | 0 / 8 | 4 / 4 | 0 / 4 |
| chữ, ngắn, 12 ms, bấm–nhả từng phím | 0 / 4 | 0 / 4 | 0 / 4 | 0 / 4 |
| chữ, ngắn, 12 ms, phím gối nhau | 0 / 4 | 0 / 4 | 1 / 4 | 0 / 4 |
| chữ, ngắn, 12 ms, chữ cuối từ gối lên dấu cách | 4 / 4 | 0 / 4 | 4 / 4 | 0 / 4 |
| trộn, mặc định, 4 ms, bấm–nhả từng phím | 2 / 6 | 0 / 6 | 1 / 6 | 0 / 6 |
| trộn, mặc định, 4 ms, phím gối nhau | 4 / 6 | 0 / 6 | 1 / 6 | 0 / 6 |
| trộn, mặc định, 4 ms, chữ cuối từ gối lên dấu cách | 6 / 6 | 0 / 6 | 5 / 6 | 0 / 6 |
| trộn, ngắn, 4 ms, bấm–nhả từng phím | 0 / 6 | 0 / 6 | 0 / 6 | 0 / 6 |
| trộn, ngắn, 4 ms, phím gối nhau | 1 / 6 | 0 / 6 | 1 / 6 | 0 / 6 |
| trộn, ngắn, 4 ms, chữ cuối từ gối lên dấu cách | 5 / 6 | 0 / 6 | 5 / 6 | 0 / 6 |
| **Tổng** | **59 / 240** | **0 / 240** | **34 / 168** | **0 / 168** |

Mỗi ô gồm cả `<textarea>` và `contenteditable` (nửa số lượt mỗi loại). "Cũ" sai cả ở 12 ms / phím
bấm–nhả từng phím vì máy bận (mục 4 của cơ chế); trên máy rảnh kiểu đó đúng, còn kiểu gối phím
thì sai ở mọi tốc độ. Riêng cuộc đua của mục 4, đo tách (`a s`, rồi `n` sau 3–10 ms, 3 vòng lặp
chiếm CPU): 3 / 354 lần sai khi commit còn đi sau câu trả lời, 0 / 232 khi đi trước. Lối thoát
`"raw"` trên addon mới: `b↓ 1↓` lại ra "1b" như cũ. Các chuỗi ở phần "Tái hiện" trên addon mới:
"b1", "b" rồi xuống dòng, "b,", "a", "b123"; thêm `w↓ Enter↓` → "ư" rồi xuống dòng, `a b ←  c` →
"acb" (cũ: "ca"), Ctrl+A rồi `x` → "x", Shift+`a` `b` → "Ab".

**Test.** `linux/common/tests/test_x11_key_edit.cpp`: `testOwnKey`, `testTextBehindCommit`,
`testCommitInFlight`, `testTextAtMarker`; `testKeyOvertakesCommit` dựng lại client như đã đo (một
sự kiện X mỗi vòng, commit trước / sau câu trả lời, độ trễ khi máy bận, phím bị lọc sống lại) và
chạy đúng các chuỗi phím đã sai ở trên — cách cũ ra đúng chữ sai đã đo, cách mới ra chữ đúng;
`testKeysAndCommitsRandom`: 20 000 chuỗi ngẫu nhiên (chữ, chữ đổi, lần sửa, phím thường, nhả phím,
commit từ ngoài, phím chen giữa hai mốc) — cách mới luôn đúng, cách cũ sai hơn 1 000 chuỗi.
Cấu hình: `test_common.cpp` (đọc / ghi `x11_key_after_commit`), `test_launchers.py` (app cài đặt
giữ nguyên dòng đó).

**Chưa kiểm:** x86_64; phiên từ xa thật (xrdp) của người báo #197; phiên GNOME X11 (ở đây Xvfb
không WM); bàn phím thật (ở đây XTest); IBus (không có đường này, không đo); các bản Fcitx5 /
fcitx5-gtk khác 5.1.7 / 5.1.1 (cái chặn `KeyEventOrderFix` và việc gỡ nó dựa vào mã của 5.1.7);
app chat mà người báo dùng.

### 5.6 X11: phím bơm không quay về — giới hạn chờ; phím bổ trợ không bơm lại (#197) — 29/12/2026

**Báo cáo.** Người báo #197 (phiên điều khiển từ xa, một app chat Electron, `forward-keys-x11-sync`),
sau khi thử `x11_edit = "short"`: "đôi khi còn khiến hệ thống bị treo, không thao tác được gì". Họ
cho biết thêm: chỉ bị sau khi thêm dòng đó, và ở chế độ gạch chân (preedit) thì không trễ chút
nào. Không có nhật ký của lần treo; chưa biết cái gì đứng (cả màn hình, một app, hay chỉ bàn
phím). Mục này rà toàn bộ đường sửa X11 (§5.3–§5.5) tìm mọi cách làm bàn phím chết hoặc phím kẹt.
Tìm được hai lỗi, cả hai có ở dạng mặc định, tái hiện được trên máy đo và đã sửa. **Chưa chứng
minh được lỗi nào trong đó là lần treo của người báo**, và đọc mã không thấy gì chỉ dạng ngắn
mới có.

**Quyết định (2.0.4).** Bỏ `x11_edit = "short"` (§5.4): không có lợi đo được ở nơi nó nhắm tới,
và là thứ duy nhất người báo đổi trước khi bị treo. Giữ hai sửa dưới đây cho dạng mặc định.
Qua phiên điều khiển từ xa, chế độ nên dùng là preedit (gạch chân).

**Kết quả rà** (đọc mã `linux/fcitx5/src/viettelex.cpp`, `linux/common/src/x11_key_edit.cpp`):

| Khả năng | Kết luận | Căn cứ |
|---|---|---|
| Phím bơm được bấm mà không nhả (⌫ lặp vô hạn, phím kẹt ở X server) | loại | Mọi sự kiện của một lần bơm, bấm lẫn nhả, được ghi liền nhau rồi gửi trong **một** `XFlush` (`X11Keys::edit` / `replay`), `XTestFakeKeyEvent` với độ trễ 0; giữa lần bấm và lần nhả không có nhánh lỗi, không chờ gì. `testEditWire`: mỗi phím xuống đều lên lại và không bao giờ bị bấm khi đang xuống (từ 2.0.4 `X11Keys::edit` bơm đúng dãy `editWire` mà test kiểm). Dạng ngắn (đã bỏ) giữ ⌫ qua thêm đúng một sự kiện (mốc 2 ↓) trong cùng lô ⇒ không khác về mặt này. |
| Chờ phím mốc không giới hạn, phím người dùng bị nuốt trong lúc chờ | **có — lỗi 1** | `Queue::onKey` giữ (lọc) mọi lần bấm phím của người dùng khi còn phím của mình trên đường; chỉ đổi focus / reset mới kết thúc (§5.4 mục 6). |
| Phím bổ trợ đang giữ bị nhả giả | **có — lỗi 2** | `x11Drain` bơm lại mọi phím bị giữ mà Session không nhận và không gõ ra chữ — kể cả Shift / Ctrl / Alt / khoá. |
| Lời gọi X chặn luồng chính của Fcitx5 | có, nhưng chỉ lâu bằng X server | `XQueryKeymap` mỗi lần sửa có ⌫ và mỗi lần bơm lại (`liftIfDown`, đo §5.4: p99 ≤ 0,3 ms); mỗi lần focus: `XGetInputFocus`, tối đa ~100 vòng `XQueryTree` / `XGetWindowProperty`, một `XSync`, đọc `/proc/<pid>/environ`. Kết nối riêng tới X server của chính phiên đó ⇒ chỉ đứng khi X server đứng (khi ấy cả phiên đã đứng). Ở chế độ đồng bộ app chờ Fcitx5 trả lời từng phím (lời gọi D-Bus chặn, mặc định tới 25 giây) ⇒ Fcitx5 đứng bao lâu thì app đứng bấy lâu — đó là giá của chế độ đồng bộ, không riêng đường này. |
| Đổi bảng phím cho phím mốc (không trả lại, bão `MappingNotify`) | loại | Không đổi bảng phím: mốc là keycode vốn không có keysym, chọn một lần khi mở kết nối. |
| Grab bàn phím / grab server | loại | Mã không gọi hàm grab nào. |
| Phím của mình quay về gây lần sửa mới (vòng phản hồi) | loại | Trong ngoặc: ⌫ của mình được đếm và cho qua, không tới Session. Ngoài ngoặc (sau `abandon`): mồ côi bị nuốt; nếu lọt, một ⌫ thành "⌫ người dùng" và làm từ đang gõ ngắn đi một chữ ⇒ tự dừng, không lặp vô hạn. |
| Vòng lặp / hàng đợi không chặn, đồng hồ tự hẹn lại | loại | `x11Drain` mỗi vòng lấy một phím ra, chỉ đặt lại khi một lần bơm mới bắt đầu (rồi thoát). Không có đồng hồ hẹn giờ nào. Hàng đợi phím giữ chỉ lớn dần trong lúc chờ của lỗi 1. |
| Thiếu keycode trống; XWayland | loại | Không có keycode trống ⇒ không có bộ bơm ⇒ đường Direct cũ. Phiên Wayland (kể cả XWayland) không bật đường này. |
| Riêng dạng ngắn (đã bỏ ở 2.0.4) | đọc mã không thấy gì riêng | Hai dạng dùng chung `Queue`; lỗi 1 và 2 có ở cả hai. Vì sao người báo chỉ bị sau khi bật nó: chưa giải thích được, chưa tái hiện được. |

**Lỗi 1 — ô nhập "chết" khi phím bơm không quay về.** Tái hiện (ARM64 Ubuntu 24.04, Xvfb riêng không
WM, Fcitx5 5.1.7, fcitx5-gtk 5.1.1 đồng bộ, Chrome `--ozone-platform=x11`, addon dựng từ `main`
2cc888f5 với `libtelexcore.so` của gói 2.0.3; một client X khác nhận hết lần bấm keycode của phím mốc bằng `XGrabKey` trong 6 giây):
gõ `ba` rồi `s` ⇒ lần sửa "a → á" được bơm, mốc không về. Từ đó ô nhập nuốt **mọi** phím — chữ,
Enter, ⌫, cả Ctrl+A — kể cả sau khi client kia đã thôi: mọi phím gõ trong 15 giây sau đó đều
không tới app. Chỉ một cú click chuột vào ô (Chromium reset IM) hoặc đổi focus mới hết; nhật ký:
`x11 edit sent`, không có `x11 edit back`, không có dòng `key` nào nữa, rồi
`x11 edit abandoned ms=15771 held=20`. Ai chỉ dùng bàn phím sẽ thấy app "treo". Cái gì làm mất
phím mốc ở máy người báo thì chưa biết; các cách đã biết: một chương trình khác giữ bàn phím đúng
lúc đó (grab), X server bỏ phím (AccessX bounce keys bỏ lần bấm thứ hai của cùng một phím — đúng
là mốc đóng của dạng mặc định; slow keys bỏ hết), client xử lý phím mà không qua IM.

*Sửa.* Chờ có giới hạn, không dùng đồng hồ hẹn giờ. Khi một phím người dùng vừa bị giữ:
`x11edit::stalled(đã chờ, im lặng)` đúng nếu đã ≥ 1 giây từ lúc bơm **và** client im ≥ 200 ms trước
phím đó (hàng đợi X của client đã rỗng ⇒ phím của mình không nằm trong đó ⇒ phím vừa tới được gõ
sau chúng). Cần cả hai: gõ dồn 1 272 phím một lúc thì có lần sửa mất 727 ms mới về, 1 283 phím
bị giữ trong lúc đó (đo) — các phím tới liên tục nên dù quá 1 giây cũng không bị coi là mất.
Đồng hồ chỉ được đọc khi đang có phím bơm trên đường ⇒ phím gặp hàng đợi rảnh không tốn gì thêm.
Khi hết chờ (`x11Stalled`):

- `Queue::giveUp`: chữ mới chỉ được commit nếu mọi ⌫ đã tới app (hoặc lần bơm không có ⌫); phím
  của mình còn trên đường thành mồ côi (về muộn thì nuốt); **phím người dùng đang chờ được giữ
  lại và trả theo thứ tự** — chữ không mất; phím không gõ ra chữ đang chờ (Enter, ⌫, mũi tên) bị bỏ.
- Từ đang gõ bị quên (như sau khi dời con trỏ); ô đó dùng preedit (gạch chân) tới lần focus sau.
  Ba lần hết chờ liên tiếp mà không lần sửa nào về ⇒ tắt đường sửa X11 tới khi khởi động lại Fcitx5.
- Một dòng nhật ký, kể cả khi không bật `VIETTELEX_DEBUG` (chỉ số đếm và thời gian):
  `VietTelex: x11 edit stalled kind=edit|text|replay opened=0|1 bsLeft=N held=N waited_ms=N
  stalls=N: …`. `opened=0`: không phím nào của mình về; `opened=1 bsLeft>0`: mất
  giữa chừng; `opened=1 bsLeft=0`: chỉ mất mốc đóng (chữ cũ đã bị xoá, chữ mới được commit lúc này).

Giới hạn còn lại: client đứng ≥ 1 giây trong khi một phím người dùng nằm trước phím của mình trong
hàng đợi ⇒ lần sửa đó bị bỏ nhầm (sai một từ, phím về muộn bị nuốt, không phím nào của người dùng
mất). Ô chỉ sống lại ở phím đầu tiên bấm sau một nhịp nghỉ ≥ 200 ms, sớm nhất 1 giây sau lần sửa.

Đo trên nhánh `wip/197-linux-x11-hang` commit 40e14190 (đã bỏ dạng ngắn, ngưỡng im lặng 200 ms;
cùng máy, cùng kịch bản; file cấu hình cố ý còn dòng `x11_edit = "short"` — bị bỏ qua, nhật ký
không có dòng nào về nó). Nhịp gõ là nhịp đo được của công cụ gõ, không phải tham số của nó:

| Kịch bản | `main` 2cc888f5 | nhánh |
|---|---|---|
| Mốc bị lấy mất: `ba`, `s`, `cd` (trong giây đầu), nghỉ 1 s, `e`, ` xin chaof` | ô giữ nguyên "ba", nuốt mọi phím | "bacde xin chào" (lần sửa bị bỏ, phần sau là preedit); `stalled kind=edit opened=0 bsLeft=1 held=4 waited_ms=1799` |
| Mốc bị lấy mất, rồi gõ đều 24 phím ~60 ms/phím (qua mốc 1 giây, không nghỉ), nghỉ 0,3 s, `xyz` | — | trong lúc gõ đều ô vẫn "ba"; phím đầu sau nhịp nghỉ trả lại đủ 25 chữ theo thứ tự; `held=26 waited_ms=1796` |
| Đổi focus rồi quay lại sau một lần hết chờ | — | lại gõ không gạch chân, đúng từng ký tự |
| Gõ thường một câu 110 phím ở ~14, ~8 và ~3 ms/phím | — | đúng từng ký tự, 0 composition, 0 lần hết chờ |
| Shift giữ trong lúc một lần sửa còn trên đường (lỗi 2) | "á1b" (3/3) | "á!B" (3/3) |

Đo ở bản trước khi bỏ dạng ngắn (ngưỡng im lặng khi đó 100 ms), không đo lại: gõ dồn 1 272 phím
ở ~0 và ~1 ms/phím — đúng từng ký tự, 0 lần hết chờ (lần sửa chậm nhất 727 ms, 1 283 phím bị
giữ); chỉ mất mốc đóng (khi đó thử được nhờ phím mốc thứ hai của dạng ngắn) — trong lúc chờ ô còn
"b", sau đó "bácde xin chào", `opened=1 bsLeft=0`. Ở dạng mặc định hai mốc là cùng một keycode
nên trường hợp "chỉ mất mốc đóng" chỉ còn được kiểm bằng test đơn vị
(`testStalledClosingMarkerLost`).

**Lỗi 2 — phím bổ trợ đang giữ bị nhả giả.** Phím người dùng bấm trong lúc một lần sửa còn trên
đường bị giữ; sau đó phím nào Session không nhận và không gõ ra chữ thì được bơm lại giữa hai mốc
(`liftIfDown` nhả giả nếu đang xuống, rồi bấm–nhả). Với Shift / Ctrl / Alt / Super đó là sai: lần
bấm thật đã đổi trạng thái phím bổ trợ của X server và người gõ còn đang giữ phím — sau lần nhả
giả, phím kế tiếp tới app không còn phím bổ trợ; Caps Lock / Num Lock thì bị bật–tắt thêm một lần.
Tái hiện (`main`): `a`, `s`, Shift↓ gửi dồn, 0,4 giây sau gõ `1` `b` khi Shift vẫn giữ ⇒ "á1b"
(3/3 lần); nhánh: "á!B" (3/3). Ctrl giữ trong lúc sửa rồi `a`: nhánh chọn hết như mong đợi.
*Sửa:* `x11edit::replayable` — phím bổ trợ / phím khoá không bao giờ được bơm lại (Session vẫn
thấy phím theo thứ tự; mọi sự kiện phím sau đó mang trạng thái bổ trợ từ X server). Không liên
quan tới "treo", nhưng làm phím tắt và chữ hoa ngay sau một chữ có dấu thỉnh thoảng sai.

**Nhận ra trong nhật ký** (`VIETTELEX_DEBUG=1`; không dòng nào có chữ đã gõ):

- Lỗi 1 ở bản tới 2.0.3: `x11 edit sent` không có `x11 edit back` theo sau, các dòng `key …` ngừng
  hẳn, tới khi đổi focus mới có `x11 edit abandoned ms=<hàng nghìn> held=<n>`.
- Từ bản có sửa: dòng `x11 edit stalled …` ở trên, rồi dòng `field … mode=0 … x11Keys=0`.
- Fcitx5 hoặc X server đứng: dấu thời gian của mọi dòng cùng nhảy một quãng, `x11 edit back ms=`
  lớn bất thường; không có `stalled` / `abandoned`.

**Test.** `linux/common/tests/test_x11_key_edit.cpp`: `testStalledRule`, `testStalledNothingBack`,
`testStalledClosingMarkerLost`, `testStalledTextOnly`, `testStalledReplay`, `testNotStalledWhenLate`
(phím dồn, client chậm, lần bơm ngoài sự kiện phím), `testStalledThenLateKeys` (phím về muộn sau
khi đã hết chờ: nuốt hết), `testGiveUpKeepsHeldKeys`, `testModifiersNotReplayed`; thứ tự bơm:
`testEditWire`, `testWireRoundTrip`, `testWireRandomOrders`.

**Chưa kiểm / còn mở:** nguyên nhân thật ở máy người báo (chờ nhật ký và mô tả lần treo); phiên
điều khiển từ xa thật; x86_64; bàn phím thật cho lỗi 2 (ở đây phím thật lẫn phím bơm đều đi qua
XTest); phím không gõ ra chữ đang chờ lúc hết chờ bị bỏ chứ chưa được trả lại.

## 6. Prototype (commit này)

### 6.1 Cấu hình + chính sách

- `config.toml`: `[experimental] no_underline = "off" | "forward-keys"` (mặc định `off`; giá trị
  lạ = `off`). Hợp đồng: `common/SETTINGS.md` §9. App cài đặt: nút "Bỏ gạch chân trong
  Chrome/Electron (thử nghiệm)" (tab Tuỳ chỉnh) — bật thì tự tạo lối tắt `.desktop` có cờ IME
  Wayland cho mọi app họ Chromium đã cài (§6.4).
- `resolveAppPolicy` (`common/src/app.cpp`): `forward-keys` + `isChromiumApp(id)` +
  `hostOrdersForwardedKeys(host)` (`IBusWayland`, `FcitxWayland`, `FcitxGnomeWayland`) + surrounding đã chứng minh +
  không pin + không phải id chung / URL / terminal / số / nhạy cảm ⇒ `mode = Surrounding`,
  `deleteWithKeys = true`, `allowSurroundingEdits = false` (không re-edit, không ⌫ mở lại từ —
  chỉ sửa trong từ đang gõ, gõ tắt, tự khôi phục). Pin `[app_modes]` luôn thắng. Danh sách
  Chromium tách ra `isChromiumApp` (vẫn nằm trong `isForcedPreeditApp` — đường mặc định không đổi).
- Fcitx5 frontend `wayland_v2` nay là `ClientHost::FcitxWaylandV2` (trước gộp với `wayland`);
  Direct không đổi (cả hai đều "không").

### 6.2 Session (`common/src/session.cpp`)

- `InputContext::forwardBackspaces(n)` (mặc định = `deleteBeforeCursor`). IBus:
  `ibus_engine_forward_key_event(BackSpace, 14, 0/RELEASE)`; Fcitx5: `forwardKey(Key(BackSpace,
  0, 22))`, frontend `wayland`/`wayland_v2` tự thêm release. Keycode thật bắt buộc: gnome-shell
  cộng 8, mutter gửi `event_code` cho client (keycode 0 ⇒ phím evdev 0).
- `replaceBeforeCursor`: khi `deleteWithKeys_`: `forwardBackspaces(n)` rồi `commit(chữ mới)`
  (không cần commit rỗng như text-input-v3). Mọi chỗ khác (verify-before-delete, chặn vùng chọn,
  distrust → preedit) dùng lại nguyên đường Surrounding.
- **Xác nhận (không chờ, không timer)**, `checkKeyEdit` ở đầu mỗi phím:
  - `ackTrail_`: chữ VietTelex biết nằm trước con trỏ (≤ 48 ký tự): mọi commit, phím ranh giới
    app tự gõ, ⌫ của app, mỗi BackSpace forward và chữ thay. `ackStates_`: mọi giá trị trước đó
    kể từ lần host xác nhận gần nhất (host áp dụng *muộn* nhưng *không đảo*, nên chỉ được hiện
    đúng một trong các trạng thái này).
  - Lần đầu trail bắt đầu (focus, click, Enter…): ghi `seed` = 8 ký tự host đang hiện trước con
    trỏ. Khi chưa neo, mọi trạng thái so như `seed + trạng thái` ⇒ "yỳ" không qua được "ỳ"
    (BackSpace đầu tiên bị mất), " " không khớp nhầm khoảng trắng có sẵn của host.
  - Host hiện đúng trail ⇒ **xác nhận**: neo trail vào chữ thật của host (+8 ký tự ngữ cảnh;
    biết cả "đầu ô" ⇒ so bằng nhau thay vì so đuôi).
  - Host hiện một trạng thái cũ ⇒ **đang trễ** (sửa tiếp vẫn an toàn vì kênh có thứ tự).
  - Khác mọi trạng thái, hoặc đang có sửa bằng BackSpace mà quá `kKeyEditAckTimeoutMs = 1000 ms`
    chưa xác nhận ⇒ **lỗi**: bỏ từ đang gõ (chữ để nguyên trên màn hình), `distrust()` ⇒ preedit
    tới lần focus sau. Chỉ gõ thường mà lệch (trang tự đổi chữ: emoji, autocomplete) ⇒ bắt đầu
    theo dõi lại, không phạt.
  - Chi phí: một lần đọc đuôi surrounding (≤ ~60 ký tự, đã có sẵn trong process) mỗi phím khi
    cờ bật; tắt cờ = 0 chi phí (không đọc gì).

### 6.3 Kiểm thử tự động (`common/tests/test_common.cpp`, ctest `common`)

`AsyncHost`: host áp dụng *muộn* theo đúng thứ tự (BackSpace forward, commit, phím app), báo
surrounding sau khi áp dụng; lỗi tiêm được: mất BackSpace, BackSpace đôi (trang xoá 2 lần),
commit đôi (Draft.js), surrounding đóng băng; đồng hồ giả.

| Test | Nội dung |
|---|---|
| `testForwardKeysTypesInPlace` | không preedit, không `del:`, mỗi `bs:n` đi ngay trước commit của nó |
| `testForwardKeysHostLags` | host trễ 2/3/5 phím, không báo gì một lúc, ⌫ của người dùng — không fallback |
| `…LostBackspace` / `…DoubledBackspace` / `…DuplicatedCommit` | phát hiện ở phím kế, về preedit, không gửi BackSpace nữa, `focusIn` mở lại |
| `testForwardKeysTimeout` | surrounding không cập nhật: trong 1 s vẫn gõ tại chỗ, quá 1 s ⇒ preedit |
| `testForwardKeysSelectionAndKeys` | vùng chọn ⇒ không BackSpace; Enter/tắt cờ ⇒ bỏ theo dõi |
| `testForwardKeysPolicy` / `…Config` | bảng chính sách (host, app, ô, pin, mặc định tắt), parse/serialize |
| `testForwardKeysAgreesWithSurrounding` | 1000 kịch bản ngẫu nhiên × chữ có sẵn trong ô: cùng kết quả với Surrounding (không re-edit), host trung thực không bao giờ fallback |
| `testForwardKeysRandomFaults` | 1000 kịch bản, một lỗi ngẫu nhiên, host trễ 1–3 phím: luôn đúng chữ hoặc fallback — không bao giờ sai mà im lặng |

Kết quả (Docker `viettelex-build:noble-arm64`): ctest đủ bộ xanh; chạy thêm
`VT_STRESS_ROUNDS=60000` (60 000 vòng mỗi test ngẫu nhiên): 0 lỗi. Đo phụ: host trung thực nhưng
trễ 1–3 phím *và* ô có sẵn chữ ⇒ 24/20 000 kịch bản (0,12 %) fallback thừa về preedit (seed lấy
lúc host còn trễ) — an toàn, không sai chữ.

### 6.4 Cờ IME Wayland tự động (app cài đặt, 10/10/2026)

Mặc định hiện tại (đọc mã Chromium main + ghi chú phát hành, 10/10/2026):

- **Chrome/Chromium ≥ 137**: text-input-v3 bật mặc định — `kWaylandTextInputV3`
  `FEATURE_ENABLED_BY_DEFAULT` (commit e48954bd "[ozone/wayland] Make WaylandTextInputV3 enabled by
  default", 10/04/2025; chromiumdash: bản đầu 137.0.7121.0). `IsImeEnabled()` trả true khi feature
  bật mà không cần `--enable-wayland-ime`; `GtkUiPlatformWayland::CreateInputMethodContext` trả
  `nullptr` ("Use text-input-v3 on Wayland") ⇒ không còn module GTK trên Wayland.
- **Chrome ≥ 140**: `--ozone-platform-hint=auto` thành mặc định (Wayland gốc khi phiên là Wayland);
  Chromium main đã bỏ hẳn cờ hint (`SetOzonePlatformForLinuxIfNeeded` tự chọn Wayland).
- **Electron ≥ 38** (Chromium 140): "Electron now runs as a native Wayland app by default"
  (`--ozone-platform` mặc định `auto`, bỏ `ELECTRON_OZONE_PLATFORM_HINT`) ⇒ cũng có text-input-v3.
- ⇒ Chrome/Electron cập nhật thì **không cần cờ** trên GNOME. Cần cờ: Electron < 38 (mặc định
  XWayland — cần `--ozone-platform-hint=auto` mới sang Wayland), Chromium 128–136, KDE với KWin
  < 6.7 (Fcitx khuyên text-input-v1). Không đọc được phiên bản (Electron, Brave, Vivaldi…) ⇒ vẫn
  thêm cờ (vô hại khi đã là mặc định). Chrome/Edge/Chromium .deb + snap chromium ≥ 140 ⇒ bỏ qua.
- Cờ thêm: `--enable-wayland-ime --wayland-text-input-version=3 --ozone-platform-hint=auto`
  (KWin < 6.7: `=1`). Cách chèn, quy tắc sở hữu file: `common/SETTINGS.md` §9.1.
- Không dùng `~/.config/chrome-flags.conf`: wrapper `google-chrome` của gói .deb
  (`chrome/installer/linux/common/wrapper`) không đọc file đó (chỉ gói AUR của Arch).
- Gợi ý "mở lại app" phía bộ gõ (khi app Chromium tới qua module GTK/XWayland): **không làm**.
  Kênh duy nhất có sẵn là gợi ý cạnh con trỏ (`showHint`, aux text) — gắn với Tab = áp dụng,
  phải thêm loại gợi ý mới + lưu "đã báo" + chạy trong đường phím. Thay vào đó app cài đặt dò
  `/proc`: app đang chạy mà tiến trình chính không mang `--enable-wayland-ime` ⇒ báo "thoát hẳn
  rồi mở lại …" ngay khi bật.

Nguồn: https://chromium.googlesource.com/chromium/src/+/e48954bdc391fcba2fd20a5a40a8a16332cf1638 ;
https://chromiumdash.appspot.com/commit/e48954bdc391fcba2fd20a5a40a8a16332cf1638 ; Chromium main
`ui/base/ui_base_features.cc`, `ui/ozone/platform/wayland/host/wayland_input_method_context.cc`
(`IsImeEnabled`, `CreateTextInput`), `ui/gtk/wayland/gtk_ui_platform_wayland.cc`,
`ui/linux/display_server_utils.cc`, `chrome/installer/linux/common/wrapper` ;
https://www.electronjs.org/blog/electron-38-0 ;
https://www.omgubuntu.co.uk/2025/08/chrome-140-wayland-auto-detection-linux ;
https://fcitx-im.org/wiki/Using_Fcitx_5_on_Wayland .

## 7. Còn phải kiểm trên máy thật — kế hoạch kiểm thử tay

Không chạy được phiên GNOME/KDE thật ở đây. Đã cân nhắc Docker headless (`gnome-shell
--headless` + Chromium + IBus + Mutter RemoteDesktop để bơm phím + CDP đọc DOM): cần image
GNOME + Chromium vài GB, và gnome-shell headless + IBus trong
container nhiều ẩn số ⇒ không làm trong spike này.

Chuẩn bị (mỗi máy), không cần gõ lệnh:

1. Cập nhật VietTelex (bản từ nhánh này).
2. Mở **VietTelex** (app cài đặt) → tab **Tuỳ chỉnh** → bật **"Bỏ gạch chân trong Chrome/Electron
   (thử nghiệm)"**. Dòng mô tả liệt kê app đã thêm cờ / đã bật sẵn / cần mở lại.
3. **Thoát hẳn** Chrome / VS Code / Slack… (Chrome: menu → Thoát, kể cả chạy nền) rồi mở lại từ
   menu ứng dụng hoặc dock.

Kiểm (tuỳ chọn) `chrome://gpu` → "Ozone platform: wayland". Mở app từ terminal thì không có cờ
của lối tắt — Chrome ≥ 140 / Electron ≥ 38 vẫn đúng vì đã là mặc định. Trang thử: `data:text/html,<textarea>`,
`data:text/html,<div contenteditable>`, messenger.com (Lexical), facebook.com ô bình luận
(Draft.js/Lexical), Google Docs, Slack/Discord (Electron), VS Code.

| # | Bước | Mong đợi |
|---|---|---|
| 1 | Ubuntu 24.04 GNOME Wayland + IBus, Chrome ở trên, gõ `tieesng vieejt dduwowcj ` vào textarea | Không gạch chân; ra "tiếng việt được " |
| 2 | Như 1 ở Messenger (ô chat) và bình luận Facebook | Không lặp chữ, ⌫ xoá đúng 1 ký tự, gửi tin đúng chữ |
| 3 | Gõ nhanh hết mức (giữ nhịp ~10 phím/s) một đoạn 3 câu; so với gõ trên gedit | Giống hệt; không ký tự thừa |
| 4 | Thanh địa chỉ (omnibox) | Gạch chân (ô URL ⇒ preedit) |
| 5 | Bôi đen chữ trong textarea rồi gõ `aa` | Thay vùng chọn bằng "â", không xoá thừa |
| 6 | `journalctl --user -f` / `ibus engine` + `dbus-monitor "interface='org.freedesktop.IBus.Engine'"` | Thấy `ForwardKeyEvent(0xff08, 14, …)` rồi `CommitText` |
| 7 | Mở Chrome bằng `--gtk-version=4` (không `--enable-wayland-ime`), làm lại 1–3 | Nếu lặp/sai chữ: phải tự về gạch chân sau ≤ 1 s (fallback); ghi lại |
| 8 | VS Code, Slack, Discord (Electron, cờ Ozone tương ứng) | Như 1–2 |
| 9 | Ubuntu 22.04 (GNOME 42) làm lại 1–3 | Như trên |
| 10 | Kubuntu/KDE Plasma 6 Wayland + Fcitx5 (Virtual Keyboard = Fcitx 5), Chrome v3 (và v1 nếu KWin ≤ 6.6) | Như 1–5 |
| 11 | KDE: `fcitx5-diagnose` phần "Frontend" + `WAYLAND_DEBUG=1 google-chrome … 2>&1 \| grep -E "wl_keyboard@.*key\|commit_string"` | Thứ tự `key(14)` ×n trước `commit_string` |
| 12 | Tắt nút trong app cài đặt | Về như 1.0.7: Chrome gạch chân; `~/.local/share/applications` không còn file có `X-VietTelex-Generated` |
| 12b | Bật lại; xem `~/.local/share/applications/google-chrome.desktop` (hoặc `code.desktop`…) | `Exec=` (cả Desktop Actions) có cờ ngay sau chương trình, trước `%U`; `Icon`/`TryExec`/`StartupWMClass` giữ nguyên; app vẫn hiện đúng trong menu/dock |
| 13 | Máy tải nặng (`stress -c $(nproc)`), gõ như 3 | Hoặc đúng chữ, hoặc tự về gạch chân; không bao giờ sai chữ mà vẫn không gạch chân |
| 14 | Zorin OS / Ubuntu GNOME Wayland + Fcitx5 (`im-config -n fcitx5`), Chrome + VS Code/Antigravity với cờ Ozone, làm lại 1–5 | Như 1–5 |
| 15 | Như 14: `dbus-monitor --session "interface='org.freedesktop.IBus.InputContext'"` (frontend `ibus` của Fcitx5 nằm trên session bus) | `ForwardKeyEvent(65288, 14, …)` nhấn + nhả cho mỗi BS rồi `CommitText` |
| 16 | Như 14 nhưng một app XWayland với `GTK_IM_MODULE=ibus` (vd. `google-chrome --ozone-platform=x11`) | Gạch chân (host `FcitxIBus`) |

Ghi lại cho mỗi dòng: phiên bản GNOME/KWin, Chrome, IBus/Fcitx5, kết quả, có fallback không
(VietTelex về gạch chân giữa chừng = fallback).

## 8. Rủi ro

- Chromium chạy IME qua GTK4 hoặc XWayland: thứ tự không bảo đảm; chỉ có lưới an toàn §6.2
  (phát hiện ở phím kế / ≤ 1 s, chữ sai đã nằm trên màn hình *một* lần).
- Lỗi ngay lần sửa đầu tiên sau khi con trỏ dời mà host còn trễ lúc đó: có thể không phát hiện
  (seed cũ = an toàn, seed thiếu = "eẽ" lọt). Hiếm nếu Chromium báo surrounding nhanh hơn nhịp
  gõ (chưa đo).
- Trang web chặn/đổi nghĩa phím BackSpace (editor code, game, phím tắt riêng) ⇒ xoá sai; xác
  nhận sẽ thấy lệch ⇒ preedit. Ô có autocomplete chèn chữ phía sau con trỏ không ảnh hưởng
  BackSpace; chèn phía trước ⇒ lệch ⇒ preedit.
- Shift đang giữ khi sửa (chữ hoa): Chromium nhận Shift+BackSpace = BackSpace. Phím Ctrl/Alt
  luôn kết thúc từ trước (không có Ctrl+BackSpace).
- GNOME 45 (không LTS): hồi quy flush mutter#3090 ảnh hưởng mọi bộ gõ (commit ↔ phím ranh giới).
- `ForwardKeyEvent` bị gnome-shell bỏ khi không có focus (`priv->focus` NULL) ⇒ mất BackSpace ⇒
  phát hiện được (test "lost BackSpace").
- Bảo trì: chỉ dùng API IM có sẵn; rủi ro là Chromium đổi cách xử lý `wl_keyboard`/text-input
  (theo dõi khi Chrome lớn ra bản) và mutter/KWin đổi hàng đợi (đã ổn định từ 2020).

## 9. Nguồn (đọc ngày 08/10/2026)

- mutter: `clutter/clutter/clutter-input-method.c`, `clutter-input-focus.c`,
  `src/wayland/meta-wayland-text-input.c` (main, 42.0, 46.0) —
  https://gitlab.gnome.org/GNOME/mutter ; commit 51760692 / MR
  https://gitlab.gnome.org/GNOME/mutter/-/merge_requests/1286 ; commit 6f316345 "wayland: Flush
  text_input.done event after IM key event"; commit 381048cf / MR
  https://gitlab.gnome.org/GNOME/mutter/-/merge_requests/3536 ; issue
  https://gitlab.gnome.org/GNOME/mutter/-/issues/3090 (hồi quy 7716b62fa2, GNOME 45).
- gnome-shell `js/misc/inputMethod.js` (42.0, 46.0, main) — https://gitlab.gnome.org/GNOME/gnome-shell
- KWin `src/inputmethod.cpp`, `src/wayland/textinput_v3.cpp`,
  `src/backends/fakeinput/fakeinputbackend.cpp` (master) — https://invent.kde.org/plasma/kwin ;
  commit ef1b092db6 "wayland: Drop TextInputV1"; MR https://invent.kde.org/plasma/kwin/-/merge_requests/3403
  (thêm text-input-v1 cho Chromium, 5.27).
- Fcitx5 `src/frontend/waylandim/waylandimserver.{h,cpp}`, `waylandimserverbase.cpp`,
  `src/frontend/ibusfrontend/ibusfrontend.cpp` — https://github.com/fcitx/fcitx5 ; wiki
  https://fcitx-im.org/wiki/Using_Fcitx_5_on_Wayland (KWin: ưu tiên text-input-v1 cho Chromium,
  "Chromium support for text-input-v1 is not very stable").
- Chromium `ui/ozone/platform/wayland/host/{wayland_keyboard,wayland_input_method_context,
  zwp_text_input_v3,zwp_text_input_v1}.cc`, `ui/base/ime/linux/input_method_auralinux.cc`,
  `third_party/blink/renderer/core/editing/ime/input_method_controller.cc` —
  https://chromium.googlesource.com/chromium/src (main); crbug.com/40113488, crbug.com/40189286
  (TODO trong mã).
- Mã nguồn công khai của bộ gõ A (addon, server, unit systemd, luật udev) và bộ gõ B (phần
  BackSpace) — không ghi tên theo quy ước của repo; diễn đàn Arch
  https://bbs.archlinux.org/viewtopic.php?id=283571
- IBus `src/ibusengine.c` (`ibus_engine_forward_key_event`) — https://github.com/ibus/ibus
- xdg-desktop-portal RemoteDesktop (`persist_mode`/`restore_token`, `ConnectToEIS` từ v2) —
  https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.RemoteDesktop.html
