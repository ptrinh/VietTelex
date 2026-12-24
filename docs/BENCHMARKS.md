# VietTelex — Benchmark theo version

Đo engine latency bằng benchmark test trong `TelexCore` (release build):

```bash
cd TelexCore && swift test -c release --filter Benchmark
```

Ghi lại mỗi version một dòng để so sánh regression qua thời gian.
Budget: **< 50µs p99 / keystroke** (xem DESIGN.md).

## Corpus

Từ 2026-07-19, cả 3 case đo trên cùng một đoạn văn thực tế (đoạn giới thiệu Phil
Trịnh — có từ viết hoa, tên riêng nước ngoài, số, dấu câu; xem `corpusText` trong
`BenchmarkTests.swift`), được sinh tự động thành 3 luồng phím:

1. **Vietnamese (Telex)** — mỗi từ chuyển thành chuỗi phím Telex tạo ra nó
   (sáng → `sangs`, điều → `ddieeuf`, thương → `thuwowng`). Full engine:
   parse + render + diff + validator. Có sanity test round-trip.
2. **English mode (folded)** — cùng các từ đó bỏ dấu (sáng → `sang`): engine vẫn
   re-parse mỗi phím nhưng (gần như) không transform. Chi phí khi gõ tiếng Anh.
3. **Passthrough (non-letters)** — các phím không phải chữ cái trong đoạn văn
   (space, dấu câu, số): engine trả về ngay, không đụng buffer. Sàn overhead.

## Kết quả

| Ngày | Version | Máy | Vietnamese | English mode | Passthrough | Ghi chú |
|---|---|---|---|---|---|---|
| 2026-07-19 | 1.0 | Apple Silicon (darwin 25.5) | 0.27 | — | — | corpus cũ (15 từ), baseline đầu tiên |
| 2026-07-19 | 1.0 | Apple Silicon (darwin 25.5) | 0.211 | 0.2355 | 0.0076 | corpus cũ, sau đợt zero-alloc scratch buffers |
| 2026-07-19 | 1.0 | Apple Silicon (darwin 25.5) | **0.262** | **0.291** | **0.0078** | **corpus mới (đoạn văn thực tế)** — không so trực tiếp với 2 dòng trên |
| 2026-07-19 | 1.0 | Apple Silicon (darwin 25.5) | **0.135** | **0.147** | **0.0080** | rules→data: trie phẳng + tone bitmask, incremental parse, SIMD diff, zero-alloc validate |
| 2026-07-19 | 1.0 | Apple Silicon (darwin 25.5) | **0.129** | **0.159** | **0.0079** | sau khi thêm os_signpost (app layer) — engine không đổi, dao động run-to-run |
| 2026-07-26 | 1.4.16-dev | Apple Silicon (darwin 25.5) | **0.138** | **0.150** | **0.0073** | sau đợt tone-cancel + từ điển 757 từ ([`REGRESSION.md`](REGRESSION.md)) — engine hot path không đổi |
| 2026-07-27 | 1.4.16-dev | Apple Silicon (darwin 25.5) | **0.138** | **0.154** | **0.0082** | sau guard bounds trong `ClassTrie.step` (fix crash VNI, issue #28) — 1 phép so sánh/step |
| 2026-07-27 | 1.4.17-dev | Apple Silicon (darwin 25.5) | **0.144** | **0.157** | **0.0075** | validator thử mọi cách đọc onset/rime (fix quýt/giếc, issue #29) — thêm ≤2 lần walk trie khi cách đọc đầu trượt |

Đơn vị: µs/keystroke, release build.

### 2026-12-24 — bỏ bản chép struct mỗi phím + `prewarm()`

Đo bằng binary riêng (`swiftc -O -wmo` trên đúng các file của `Sources/TelexCore`), cùng đoạn
văn ở trên, **một engine dùng lại cho mọi từ** như app thật (ba case trong bảng trên tạo
`TelexEngine()` mới cho mỗi từ — 11 lần cấp phát mảng/từ nằm trong số đo, nên không so trực
tiếp được). Apple Silicon (darwin 27.2), min của 5 lượt chạy xen kẽ trước/sau, mỗi lượt min
của 9 vòng; chuỗi `TelexAction` của hai bản giống hệt nhau.

| Cấu hình | Trước | Sau | |
|---|---|---|---|
| Mặc định của app (freeMarking, liveSpellCheck, contextualEnglish, collisionPrefersVietnamese) | 100,5 ns/phím | **72,7 ns/phím** | −28% |
| Mặc định của engine | 65,5 ns/phím | **46,8 ns/phím** | −29% |

Kiểm "không đổi kết quả gõ" ngoài bộ test: 4 triệu phiên gõ ngẫu nhiên (8 seed × 500.000,
mọi tổ hợp cờ, có ⌫ và ranh giới từ) cho cùng một chuỗi hành động / `composed` / peek /
retro ở bản trước và bản sau (băm FNV của toàn bộ đầu ra trùng nhau).

Ba thay đổi tạo ra khoảng cách này (bảng thanh/dấu chữ phẳng trong `Tables` đo riêng thì nằm
trong nhiễu):

1. **`parseStep` không còn chép struct engine.** Lấy mẫu (`sample`) cho thấy ~11% thời gian là
   `initializeWithCopy` / `outlined destroy of TelexEngine`: gọi một hàm phụ KHÔNG `mutating`
   (`hasVowel`, `stopCodaRejectsTone`, `nucleusHasHornVowel`…) từ `parseStep` (mutating), trình
   biên dịch chép cả struct ra bản tạm — giữ rồi nhả ~14 bộ đệm mảng — ở 8 chỗ. Khai báo các
   hàm phụ đó `mutating` ⇒ truyền theo địa chỉ, 0 bản chép (kiểm bằng
   `objdump -d | grep "outlined init with copy of .*TelexEngine"`: 8 → 0 trong `parseStep`).
   **Hàm phụ mới gọi từ `parseStep` phải theo cách này**; cổng `KeystrokePerfTests` là lưới đỡ.
2. **`feed()` lấy mã ASCII từ `Character.utf8`** (một byte ⇔ ASCII) thay cho
   `Character.asciiValue`, vốn đi qua máy String (kiểm index, đếm scalar) ở mỗi phím (~7% mẫu).

3. **Chuỗi tra bảng từ tiếng Anh dựng một lần** (`lowerLetters(ofRaw:)`,
   `String(unsafeUninitializedCapacity:)`) thay cho nối từng scalar vào
   `String.UnicodeScalarView` — mỗi ranh giới từ dựng chuỗi này vài lần (~9% mẫu).

Riêng từng bước (min 5 lượt, cấu hình app): bước 1 ≈ −11 ns, bước 2 ≈ −8 ns, bước 3 ≈ −10 ns
mỗi phím.

**Khởi động lạnh** (từ đầu tiên của tiến trình, cùng máy, cấu hình app): các bảng tra dựng
lười ở lần dùng đầu — trie âm tiết ngay phím đầu, bảng từ tiếng Anh ở ranh giới từ đầu.

| | Không prewarm | Sau `TelexEngine.prewarm()` |
|---|---|---|
| 7 phím đầu ("tieengs") | 150–170 µs (lần chạy đầu sau khi build: tới 575 µs) | 6–7 µs |
| Ranh giới từ đầu | 145–155 µs (tới 445 µs) | ~3 µs |
| Từ thứ hai trở đi | 1,2–1,3 µs/từ | 1,0–1,3 µs/từ |

`prewarm()` tự nó tốn ~390 µs (một lần mỗi tiến trình; gọi lại ~0,25 µs) — gọi ở luồng nền
sau khi đặt cờ, lúc khởi động. Chỉ nạp bảng của tính năng đang bật. Linux đã gọi qua
`vt_prewarm` trong `Session::applySettings`; CI in số của runner ở dòng `ColdStart:`
(`BenchmarkTests.test00ColdStartCost`).

Chưa làm, còn trên bảng mẫu sau đợt này (ước lượng từ tỉ lệ mẫu, chưa đo bằng bản sửa):
kiểm "mảng có độc quyền không" (CoW) ở mỗi lần ghi phần tử ~10%; băm `Set<String>` cho
các bảng từ tiếng Anh ở ranh giới từ ~5%.

**Nhiễu trên CI (ghi lại 2026-07-27):** runner `macos-26` của GitHub là máy chia sẻ, con
số tuyệt đối dao động mạnh — cùng một commit đo được `0.2055`, `0.2108` rồi `0.4784`
µs/phím ở lần thứ ba (diff của lần đó chỉ có Info.plist + stable.json, không có code
engine). `min-of-5` bên trong test không cứu được vì cửa sổ nhiễu dài hơn cả test. Vì vậy
CI chạy cổng perf trong **3 process riêng biệt** và chỉ fail khi cả 3 lần đều vượt ngưỡng
— regression thì tái lập được, nhiễu thì không. Đừng nâng `ceilingMicros` để dập một lần
đỏ; chỉ nâng khi thấy 3 lần đỏ độc lập (và khi đó nó là regression thật, phải sửa engine).

**Ghi chú tối ưu (2026-07-19):** profiling cho thấy chi phí KHÔNG nằm ở vòng parse
(đã rẻ) mà ở boundary validation (`isValidSyllable` build String + hash
`Set<String>` mỗi từ) và các String tạm. Đợt tối ưu "rules→data" compile toàn bộ
bảng luật (onsets, rimes, luật thanh-coda) thành 2 trie phẳng trên bảng chữ nén
33 class (1 byte/chữ), luật "coda tắc chỉ nhận sắc/nặng" nén thành bitmask 6-bit
trên node kết thúc rime. Kèm: incremental parse (mỗi phím 1 bước fold, không
re-parse cả từ), SIMD8 cho diff/LCP, bitmask phân loại nguyên âm. Kết quả ~2×.

## Đo end-to-end (nơi milliseconds thật sự sống)

Engine chỉ chiếm ~0.1µs trong tổng keystroke latency 30–60ms; các công cụ sau đo
phần còn lại:

- **os_signpost** (`Instrumentation.swift`): mỗi keystroke phát interval
  `imk.handle` / `tap.handle` / `tap.emit` kèm tên chiến lược (in-place / marked /
  tap-defer / selection / emptyReset). Xem bằng Instruments → os_signpost, filter
  subsystem `com.viettelex.inputmethod.telex`. Gần như miễn phí khi không ghi.
- **`Scripts/keystroke-photon.swift <x> <y>`**: đo keystroke→pixel toàn pipeline
  (phương pháp typometer — bơm phím thật, poll 8×8 pixel qua ScreenCaptureKit).
  Chạy 2 lần (VietTelex vs ABC) để tách phần đóng góp thật của IME per app.
- **`Scripts/stress-typing.swift [rate] [repeats]`**: bơm 500 phím/s bắt race /
  corruption — bài test đúng đắn, không phải đo tốc độ (checklist 11.8).
- **Zero-alloc invariant**: `swift test -c release --filter ZeroAllocation` —
  fail nếu hot path bắt đầu cấp phát heap (thay cho `@_noAllocation`, vốn không
  thỏa được với buffer Array CoW trên target macOS 14; xem comment trong test).

**Đọc số liệu:**
- Gõ tiếng Anh tốn ngang (thậm chí nhỉnh hơn) gõ tiếng Việt vì engine re-parse cả
  từ mỗi phím bất kể có dấu hay không — chi phí nằm ở parse, không phải transform.
  Corpus mới có từ dài hơn ("programming"-class: SenPrints, Singapore) nên English
  mode nhỉnh hơn một chút.
- Passthrough gần như miễn phí (~8ns/phím).
- Mọi case đều dưới budget 50µs trên dưới ~200 lần.

## Chống hồi quy tốc độ (regression gate)

`KeystrokePerfTests` (release-only) canh cho **các bản sau không được chậm hơn bản
trước**. Gate chỉ chạy trên CI, mà runner GitHub `macos-15` luôn cùng một lớp phần
cứng (Apple Silicon) → chỉ có **một** máy để canh, nên gate thẳng trên **µs/keystroke
thô** (median-of-5, lấy min để loại nhiễu), ngưỡng hiệu chỉnh theo chính runner CI.
Máy dev nhanh hơn chỉ việc lọt sâu dưới ngưỡng (ngưỡng là chặn trên) nên không bao
giờ báo nhầm ở local.

> Bản đầu từng chuẩn hoá theo một workload tham chiếu để "độc lập phần cứng" — nhưng
> không: vòng lặp ALU đơn giản không co giãn cùng nhịp với code rẽ nhánh + tra bảng
> của engine, tỷ lệ nhảy 87→234 từ M-series nhanh sang M1 của CI. µs thô neo theo phần
> cứng CI mới là gate trung thực.

- **Ngưỡng: `ceilingMicros = 0.40 µs`** (đo 2026-07-20: CI `macos-15`/M1 = **0.2234 µs**; ngưỡng ≈1.8×).
- Local điển hình ~0.10 µs/keystroke; CI (M1) chậm hơn — xem dòng log
  `KeystrokePerf: us/keystroke=…` của run xanh gần nhất để biết số hiện tại.
- Chạy CI cùng nhóm: `swift test -c release --filter 'Benchmark|ZeroAllocation|KeystrokePerf'`.

> **Ratchet (bắt buộc):** mỗi khi engine nhanh hơn thật → **siết** `ceilingMicros`
> xuống (đặt ~1.5× số `us/keystroke` của một run CI xanh) để chốt tốc độ mới làm yêu
> cầu tối thiểu, và ghi lại số + ngày vào file này. Không bao giờ nới ngưỡng lên cho
> một bản chậm đi pass — phải sửa hồi quy. Nhờ vậy "bản sau nhanh hơn bản trước" được
> CI cưỡng chế, không trôi ngược.
