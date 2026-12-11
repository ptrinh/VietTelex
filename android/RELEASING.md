# Phát hành Android qua GitHub Actions

Máy của người bảo trì không cần build: workflow `android-release.yml` build, ký, đẩy lên Google Play
(production), tạo release `android-vX.Y.Z` (không phải "Latest") và cập nhật `docs/stable.json`.

1. Tăng `versionCode` / `versionName` trong `android/app/build.gradle.kts`.
2. Viết `android/release-notes/X.Y.Z.md` với ba mục (`python3 android/tools/release_notes.py X.Y.Z --check`):

   ```
   ## play-vi
   (tối đa 500 ký tự)
   ## play-en
   (tối đa 500 ký tự)
   ## github
   (tiếng Việt trước, rồi tiếng Anh)
   ```

   Bản trước còn chờ duyệt trên Play thì gộp cả nội dung của nó vào hai mục `play-*`.
3. Đẩy lên `main`, chờ CI xanh.
4. `gh workflow run android-release.yml --ref main -f version=X.Y.Z -f publish=true`
5. Actions → lượt chạy → **Review deployments → Approve** (job chỉ đọc được secret sau khi duyệt).

Bỏ `-f publish=true` để diễn tập: build, ký, kiểm chứng chỉ ký và cho Play kiểm bundle (dry run), không
phát hành gì.

Secret nằm trong environment `release` (chỉ nhánh `main`, phải có người duyệt); nạp một lần bằng
`android/tools/ci-secrets-setup.sh` (đọc phần đầu file).

Trong lúc một lượt phát hành đang chạy, đừng đẩy thay đổi file workflow lên `main`: bước tạo release
sẽ lỗi HTTP 403. Nếu lỗi xảy ra sau khi Play đã nhận bản build, chạy lại từ `main` với
`-f publish=true -f skip_play=true` (chỉ tạo release GitHub và cập nhật `stable.json`).
