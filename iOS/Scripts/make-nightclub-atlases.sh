#!/bin/sh
# Sinh atlas người nhảy Night Club (cô gái, chàng trai; 1536 × 1024, 4 × 2 ô) từ ảnh gốc trong assets/companion/:
#   iOS     iOS/Keyboard/Resources/Buddies/buddy-<id>-v2.heic       HEIC có alpha, chất lượng 80 (sips của macOS)
#   Android android/app/src/main/assets/buddy-<id>-v2.webp          WebP lossy q90, alpha KHÔNG mất (cwebp -alpha_q 100)
#
#   sh iOS/Scripts/make-nightclub-atlases.sh        (chạy từ gốc repo, trên Mac có cwebp)
#
# Trước đây cả hai nền tảng ship nguyên PNG gốc (1.985.649 + 1.817.229 B). Đo 25/12/2026 (macOS 27.2.1 26B131,
# sips có sẵn; cwebp 1.6.0 / libsharpyuv 0.4.2): HEIC 207.726 + 160.473 B, WebP 330.714 + 234.508 B. Cùng cỡ điểm
# ảnh ⇒ lưới ô và RAM sau khi giải không đổi. Sai số so với PNG gốc (ghép lên nền tối, sáng 100 %):
#   HEIC q80: PSNR ~44 dB, SSIM ~0,998; alpha sai tối đa 9/255 (trung bình 0,1), không pixel trong suốt nào bị đục.
#   WebP q90: PSNR 43–45 dB, SSIM 0,996–0,998; alpha y hệt bản gốc.
# Người nhảy hiện ở ~12 % độ sáng sau phím (NightDancer.shade) ⇒ ở cỡ app thật sai số tối đa 4–6 mức / 255.
# Mã hoá HEIC của sips đổi theo bản macOS ⇒ chạy lại có thể ra byte khác (chất lượng tương đương).
set -eu
src=assets/companion
ios=iOS/Keyboard/Resources/Buddies
android=android/app/src/main/assets
command -v cwebp >/dev/null || { echo "cần cwebp (libwebp)" >&2; exit 1; }
for pair in girl:girl-eight-source.png boy:boy-v2-alpha.png; do
  id=${pair%%:*}; file=$src/${pair#*:}
  sips -s format heic -s formatOptions 80 "$file" --out "$ios/buddy-$id-v2.heic" >/dev/null
  cwebp -quiet -q 90 -m 6 -sharp_yuv -alpha_q 100 -mt "$file" -o "$android/buddy-$id-v2.webp"
  ls -l "$ios/buddy-$id-v2.heic" "$android/buddy-$id-v2.webp"
done
