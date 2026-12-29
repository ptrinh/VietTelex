# Phát hành Windows qua GitHub Actions

Máy của người bảo trì không cần build, không cần Docker: workflow `windows-release.yml` chạy đúng
script `windows/scripts/release.sh` trên runner Ubuntu (biên dịch chéo, ký qua Azure Artifact Signing,
kiểm mọi chữ ký), rồi phát hành.

1. Viết `windows/release-notes/X.Y.Z.md` với ba mục (`python3 windows/tools/release_notes.py X.Y.Z --check`):

   ```
   ## store-vi
   (Microsoft Store "What's new" tiếng Việt, tối đa 1500 ký tự; cũng là dòng ghi chú trong stable.json)
   ## store-en
   ## github
   (tiếng Việt trước, rồi tiếng Anh)
   ```

2. Đẩy lên `main`, chờ CI xanh.
3. `gh workflow run windows-release.yml --ref main -f version=X.Y.Z -f publish=true`
4. Duyệt lượt chạy (job chỉ đọc được secret sau khi duyệt).

Bỏ `-f publish=true` để diễn tập: build, ký, kiểm chữ ký, để bộ cài trong artifact của lượt chạy,
không đăng gì.

`publish=true` làm lần lượt: release `windows-vX.Y.Z` (không phải "Latest") · bản Store mirror lên R2
(`docs/download/windows/X.Y.Z/` + `download-worker/upload.sh`) · commit `docs/stable.json`, manifest
Chocolatey và winget lên `main` · đẩy gói Chocolatey · mở PR `microsoft/winget-pkgs` · nộp Microsoft
Store. Ba bước cuối thiếu secret thì chỉ cảnh báo và bỏ qua; Store còn bản đang chờ duyệt thì cũng chỉ
cảnh báo — khi bản đó duyệt xong chạy `windows/installer/store/submit.sh X.Y.Z --vi "…" --en "…"`
(hoặc thêm `-f skip_store=true` ngay từ đầu).

Trong lúc một lượt phát hành đang chạy, đừng đẩy thay đổi file workflow lên `main`
(xem `android/RELEASING.md`).

## Đổi bộ cài (MSI) thì thử gỡ trên máy thật

`check_msi.py` chỉ kiểm thứ tự và kiểu custom action. Khi đổi `viettelex.wxs.in` hoặc phần dọn
dẹp lúc gỡ (`--cleanup-user`, `app/core/language_cleanup.h`), thử trên Windows thật trước khi
phát hành: máy chỉ có bàn phím en-US → cài → `msiexec /x <msi> /passive /l*v un.log` →
`Get-WinUserLanguageList` không còn `vi`, bộ chuyển bàn phím chỉ còn ENG, trong `un.log` có dòng
`CleanupUser … returned actual error code N` (các bit của N: windows/README.md, "Uninstall and the
language list"). Lặp lại trên máy đã có sẵn ngôn ngữ tiếng Việt: ngôn ngữ đó phải còn nguyên,
`HKCU\Keyboard Layout\Preload` đúng thứ tự như trước khi cài.

Thử cả hai lượt với **VietTelex đang được chọn ở cửa sổ phía trước lúc hộp xin quyền (UAC) hiện
ra**: chính hộp đó làm Windows nạp bàn phím "VIE Vietnamese" vào phiên (README, "Windows' own
Vietnamese layout in the session"); sau khi gỡ, Win+Space không được còn mục đó và cửa sổ đang mở
gõ ra chữ thường.

Nâng cấp: `msiexec /i <msi mới> /passive` đè lên bản đang chạy → sau đó `VietTelex.exe` phải đang
chạy lại (bộ cài đóng nó để thay file, `SetupUser` mở lại ở nền khi `LaunchApp` không chạy);
cài `/passive` lên máy chưa chạy VietTelex thì không mở. Điều kiện của `LaunchApp` trong
`viettelex.wxs.in` và `launchAppRuns` (`app/core/setup_helper_logic.h`) phải đổi cùng nhau —
`check_msi.py` chặn nếu lệch.

## Secret (environment `release`)

Nạp một lần bằng `windows/installer/ci-secrets-setup.sh` (đọc phần đầu file): đích ký `VTX_SIGN_*` và
`VTX_EXPECTED_PUBLISHER`, `AZURE_CLIENT_ID` / `AZURE_TENANT_ID`, `CLOUDFLARE_ACCOUNT_ID` /
`CLOUDFLARE_R2_TOKEN`, `CHOCO_API_KEY`, `MSSTORE_*`, `WINGET_TOKEN`. Các ID cũng để dạng secret vì nhật
ký của repo công khai ai cũng đọc được.

**Ký không cần mật khẩu:** workflow đăng nhập Azure bằng OIDC. App Entra dùng để ký cần một
federated credential cho đúng environment này (làm một lần, bằng tài khoản quản trị Azure):

```
az ad app federated-credential create --id <AZURE_CLIENT_ID> --parameters '{
  "name": "github-viettelex-env-release",
  "issuer": "https://token.actions.githubusercontent.com",
  "subject": "<subject của repo, environment release>",
  "audiences": ["api://AzureADTokenExchange"]
}'
```

`subject` là giá trị claim `sub` GitHub phát cho job chạy trong environment `release` của repo này
(dạng `repo:<owner>/<repo>:environment:release`; tài khoản dùng định danh bất biến thì có thêm id sau
`@`). App đó phải có vai trò "Artifact Signing Certificate Profile Signer" trên certificate profile.

## Bản MSI thử từ một nhánh (không ký)

Để thử một thay đổi trên máy thử trước khi gộp: workflow `windows-test-msi.yml` build MSI và bản
portable **không ký** từ bất kỳ nhánh nào của repo (cùng script, `release.sh --unsigned`), không dùng
secret, không phát hành gì; kết quả là artifact của lượt chạy (giữ 3 ngày).

```
gh workflow run windows-test-msi.yml --ref main -f ref=wip/<nhánh> -f version=2.0.79
```

Muốn thử đường nâng cấp thì chọn số phiên bản cao hơn bản đã phát hành (MSI không cài đè lên bản cao hơn).

## Phát hành tại máy (dự phòng)

`windows/scripts/release.sh --version X.Y.Z` (cần Docker, msitools, jsign, osslsigncode, `az login`),
rồi làm tay các bước nó in ra ở cuối.

## Lượt phát hành hỏng giữa chừng

Nếu lượt chạy hỏng **sau** khi GitHub release `windows-vX.Y.Z` đã được tạo (mirror R2,
stable.json, Chocolatey, winget, Store), không build lại — bộ cài đã ký và đã công bố:

    gh workflow run windows-release.yml --ref main -f version=X.Y.Z -f publish=true -f resume=true

`resume=true` tải lại bộ cài từ release, đối chiếu SHA256SUMS rồi chạy tiếp các bước còn lại.
Hỏng **trước** khi tạo release thì chạy lại bình thường (không `resume`).
