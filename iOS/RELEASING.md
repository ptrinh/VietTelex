# Phát hành iOS qua GitHub Actions

Máy của người bảo trì không cần build: workflow `ios-release.yml` archive, ký, tải bản build lên
App Store Connect và gửi duyệt.

1. Tăng `MARKETING_VERSION` / `CURRENT_PROJECT_VERSION` trong `iOS/project.yml` (và chạy
   `xcodegen generate` trong `iOS/` để file project khớp).
2. Viết `iOS/release-notes/X.Y.Z.json`, tiếng Việt trước
   (`python3 iOS/tools/asc_release.py notes X.Y.Z --check`):

   ```json
   {"vi": "- …", "en-US": "- …"}
   ```

   Chỉ ghi phần mới của bản này. Bản trước còn chờ duyệt thì workflow tự rút bản đó, đổi số
   phiên bản và đặt ghi chú mới lên trước ghi chú nó đang mang.
3. Đẩy lên `main`, chờ CI xanh.
4. `gh workflow run ios-release.yml --ref main -f version=X.Y.Z -f publish=true`
5. Duyệt lượt chạy: `Scripts/approve-release.sh` (job chỉ đọc được secret sau khi duyệt).

Bỏ `-f publish=true` để diễn tập: archive, ký và xuất file `.ipa`, không tải lên gì.

Workflow từ chối bản build còn mang công tắc mua thử dành cho nhà phát triển.

Secret nằm trong environment `release` (chỉ nhánh `main`, phải có người duyệt); nạp một lần bằng
`iOS/tools/ci-secrets-setup.sh` (đọc phần đầu file). Script tạo một chứng chỉ phân phối riêng cho
CI, hết hạn sau một năm: khi đó chạy lại script và thu hồi chứng chỉ cũ.
