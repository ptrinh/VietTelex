# Video App Preview (iPhone, 886×1920)

Quay video xem trước cho App Store bằng **hình quay thật** của app và bàn phím VietTelex đang chạy.
App Review từng trả bản 2.0.2 theo mục 2.3.4 vì video cũ có cảnh không phải app đang dùng (thẻ tiêu
đề che gần nửa màn hình, dải "phím bạn gõ" vẽ thêm, màn mở đầu và màn kết chỉ có logo, tua nhanh).
Bộ công cụ này chỉ làm ba việc với hình quay: cắt đầu/đuôi, thu nhỏ đều về 886×1920, phủ phụ đề chữ.

## Có gì trong video

Một lượt liền mạch, tốc độ thật, toàn tính năng miễn phí, trong chính app VietTelex (ô "Thử gõ"):

1. Bấm **Thử gõ** ở màn hình chính của app.
2. Gõ Telex `xin chaof, hoom nay trowif ddepj q` → "Xin chào, hôm nay trời đẹp q" (~7 phím/giây).
3. Chạm gợi ý **quá** trên thanh gợi ý.
4. Phím emoji → ô **Tìm emoji** → gõ `cuowif` ("cười") → chạm 😄 → về phím chữ.
5. Nút **Mẫu câu** → chạm ☕ → chèn "Cà phê không?".

Phụ đề (compose.py, `TEXTS`): 4 câu ngắn, đặt ở dải trống phía trên ô gõ — không che bàn phím.

## Chạy

Cần: Xcode, xcodegen, ffmpeg; một simulator iPhone **đã có sẵn** và đã thêm bàn phím VietTelex trong
Cài đặt → Cài đặt chung → Bàn phím (mặc định là máy thử chung của project — đổi bằng `--udid`).

```
iOS/tools/preview-video/record.sh --build-app     # build Release + quay → iOS/build/preview-video/out/raw.mov
iOS/tools/preview-video/compose.py --out <thư mục> # → viettelex-iphone-886x1920-vi.mp4 + bảng 12 khung
iOS/tools/preview-video/compose.py --lang en-US --out <thư mục>   # cùng hình quay, phụ đề tiếng Anh
```

- `record.sh` build app cấu hình **Release** (không cờ `DEBUG`: bản Debug có công tắc "Giả lập đã mua
  Plus" và lối tắt chụp màn hình) và từ chối quay nếu binary còn dấu vết của khối `#if DEBUG`.
- Thanh trạng thái được đặt 9:41 / đầy pin bằng `simctl status_bar override`.
- Simulator chạy không cửa sổ coi như có bàn phím cứng nên iOS thu bàn phím mềm xuống dưới màn hình;
  script tắt `AutomaticMinimizationEnabled` trong lúc quay rồi trả lại giá trị cũ.
- Lượt tập chạy trước (không quay) để dò toạ độ nút, rồi mới tới lượt quay; test so chữ cuối cùng
  trong ô gõ với câu mong đợi — sai là fail, không dùng hình quay đó.
- `record.sh` chạy `xcodegen generate` trong `iOS/` nên `VietTelex-iOS.xcodeproj/project.pbxproj` có
  thể đổi so với bản trong git — đừng commit kèm.
- Mọi thứ sinh ra nằm ở `iOS/build/preview-video/` (đã gitignore); video không commit vào repo.

## Khi giao diện đổi

`record.sh --test testExplore` ghi cây accessibility và ảnh chụp (bàn phím, bảng mẫu câu, lưới emoji)
vào `iOS/build/preview-video/out/` để sửa nhãn nút trong `Driver/PreviewDriver.swift`. Các mốc phụ đề
tính từ `marks.txt` của lượt quay nên không phải chỉnh tay khi quay lại.

## Đăng lên

`iOS/tools/asc_preview.py upload --type IPHONE_67 --poster 00:00:06:15 vi=<file.mp4>` (xem đầu file đó).
