#!/usr/bin/env python3
"""Dựng video App Preview 886×1920 từ hình quay gốc của record.sh.

  compose.py [--lang vi|en-US] [--out <thư mục>] [--name <tên file, mặc định viettelex-iphone-886x1920-<lang>>]

Đọc iOS/build/preview-video/out/{raw.mov,marks.txt,rec-start.txt}. Việc làm với hình quay CHỈ gồm:
cắt đầu/đuôi (một đoạn liền, không cắt giữa, không tua nhanh/chậm), đưa về 30 khung/giây, thu nhỏ đều
về bề ngang 886 px rồi xén vài px trên/dưới cho đủ 1920, và phủ phụ đề chữ. Không thêm cảnh nào khác
(không thẻ tiêu đề, không logo, không khung máy) — App Review 2.3.4.

Định dạng theo file đã được App Store Connect nhận trước đây và trang "App preview specifications":
H.264 High L4.0, yuv420p, 30 fps, 10 Mbps cố định (mức Apple ghi "target bit rate 10–12 Mbps";
màn hình gần như tĩnh nên phải ép bitrate cố định mới tới mức đó), kèm track AAC stereo 48 kHz im lặng, 15–30 giây.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
IOS = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(IOS, "build", "preview-video", "out")
W, H, FPS = 886, 1920, 30

# Phụ đề: (mốc bắt đầu, lệch, mốc kết thúc, lệch) — mốc là tên trong marks.txt; chữ theo ngôn ngữ.
# Chỉ nói điều đang thấy trên hình và có trong bản miễn phí; không ghi giá, không ghi ngày tháng.
WINDOWS = [
    ("open", 0.75, "suggest", -0.35),
    ("suggest", -0.15, "emoji", -0.10),
    ("emoji", 0.10, "templates", -0.25),
    ("templates", -0.05, "END", 0.0),
]
TEXTS = {
    "vi": ["Gõ Telex, ra đúng dấu", "Gợi ý từ, chạm là xong", "Tìm emoji bằng tiếng Việt", "Mẫu câu: chèn một chạm"],
    "en-US": ["Type Telex, get the right tones", "Word suggestions, one tap",
              "Search emoji in Vietnamese", "Snippets: insert with one tap"],
}
HEAD = 0.7          # giây giữ lại trước lần chạm đầu tiên (màn hình app, chưa mở bàn phím)
TAIL = 2.2          # giây giữ lại sau khi mẫu câu được chèn
CAPTION_Y = 884     # mép trên của ảnh phụ đề: dải trống giữa thẻ trạng thái và ô gõ thử, phía trên bàn phím
FADE = 0.2


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, **kw)


def probe(path, entries, stream=None):
    cmd = ["ffprobe", "-v", "error"]
    if stream:
        cmd += ["-select_streams", stream]
    cmd += ["-show_entries", entries, "-of", "default=nw=1", path]
    return run(cmd, capture_output=True, text=True).stdout.strip()


def main(argv):
    out, name, lang = SRC, None, "vi"
    it = iter(argv)
    for a in it:
        if a == "--out":
            out = next(it)
        elif a == "--name":
            name = next(it)
        elif a == "--lang":
            lang = next(it)
        else:
            sys.exit(__doc__)
    if lang not in TEXTS:
        sys.exit("unknown --lang %s (have %s)" % (lang, ", ".join(TEXTS)))
    name = name or "viettelex-iphone-886x1920-" + lang
    os.makedirs(out, exist_ok=True)
    raw = os.path.join(SRC, "raw.mov")
    rec_start = float(open(os.path.join(SRC, "rec-start.txt")).read())
    marks = {}
    for line in open(os.path.join(SRC, "marks.txt")):
        t, n = line.split()
        marks[n] = float(t) - rec_start          # giây trong raw.mov
    start = marks["open"] - HEAD
    end = marks["insert"] + TAIL
    if start < 0 or end > marks["end"] + 0.3:
        sys.exit("take is too short for HEAD/TAIL")
    dur = round((end - start) * FPS) / FPS
    if not 15 <= dur <= 30:
        sys.exit("duration %.2f s is outside 15–30 s" % dur)
    marks["END"] = end

    work = os.path.join(SRC, "compose")
    os.makedirs(work, exist_ok=True)
    inputs = ["-i", raw]
    # fps TRƯỚC trim: hình quay của simulator chỉ có khung khi màn hình đổi; fps lấp đủ khung rồi mới cắt.
    graph = ["[0:v]fps=%d,trim=start=%.3f:duration=%.3f,setpts=PTS-STARTPTS,"
             "scale=%d:-2:flags=lanczos,crop=%d:%d,format=yuv420p[v0]" % (FPS, start, dur, W, W, H)]
    shots = []
    for i, ((m0, d0, m1, d1), text) in enumerate(zip(WINDOWS, TEXTS[lang])):
        a, b = marks[m0] + d0 - start, min(marks[m1] + d1 - start, dur)
        png = os.path.join(work, "caption-%s-%d.png" % (lang, i + 1))
        run(["swift", os.path.join(HERE, "caption.swift"), png, text])
        inputs += ["-loop", "1", "-framerate", str(FPS), "-t", "%.3f" % dur, "-i", png]
        last = b >= dur - 0.01
        fade_out = "" if last else ",fade=t=out:st=%.3f:d=%.2f:alpha=1" % (b - FADE, FADE)
        graph.append("[%d:v]format=rgba,fade=t=in:st=%.3f:d=%.2f:alpha=1%s[c%d]" % (i + 1, a, FADE, fade_out, i))
        graph.append("[v%d][c%d]overlay=0:%d:enable='between(t,%.3f,%.3f)'[v%d]" % (i, i, CAPTION_Y, a, b, i + 1))
        shots.append((a, b, text))
    n = len(WINDOWS)
    final = os.path.join(out, name + ".mp4")
    run(["ffmpeg", "-v", "error", "-y", *inputs,
         "-f", "lavfi", "-t", "%.3f" % dur, "-i", "anullsrc=r=48000:cl=stereo",
         "-filter_complex", ";".join(graph), "-map", "[v%d]" % n, "-map", "%d:a" % (n + 1),
         "-c:v", "libx264", "-profile:v", "high", "-level:v", "4.0", "-pix_fmt", "yuv420p",
         "-preset", "slow", "-b:v", "10M", "-minrate", "10M", "-maxrate", "10M", "-bufsize", "10M",
         "-x264-params", "nal-hrd=cbr", "-r", str(FPS), "-g", str(FPS * 2),
         "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-color_range", "tv",
         "-c:a", "aac", "-b:a", "256k", "-ar", "48000", "-ac", "2",
         "-t", "%.3f" % dur, "-movflags", "+faststart", final])

    # Bảng 12 khung cách đều (đọc trái → phải, trên → dưới).
    sheet = os.path.join(out, name + "-contact-sheet.png")
    frames = []
    for k in range(12):
        t = dur * (k + 0.5) / 12
        f = os.path.join(work, "sheet-%02d.png" % k)
        run(["ffmpeg", "-v", "error", "-y", "-ss", "%.3f" % t, "-i", final, "-frames:v", "1",
             "-vf", "scale=443:-1", f])
        frames.append(f)
    run(["ffmpeg", "-v", "error", "-y", "-framerate", "1", "-i", os.path.join(work, "sheet-%02d.png"),
         "-vf", "tile=6x2:padding=8:color=0x222222", "-frames:v", "1", sheet])

    print("raw take used: %.3f–%.3f s of raw.mov (one continuous segment, real time)" % (start, end))
    for label in ("open", "type", "typed", "suggest", "emoji", "search", "pick", "back", "templates", "insert"):
        print("  %6.2f s  %s" % (marks[label] - start, label))
    for a, b, text in shots:
        print("  caption %5.2f–%5.2f s  %s" % (a, b, text))
    print(final)
    print(probe(final, "stream=codec_name,profile,level,width,height,pix_fmt,r_frame_rate,sample_rate,channels,"
                       "channel_layout:format=duration,size,bit_rate"))
    print(sheet)


if __name__ == "__main__":
    main(sys.argv[1:])
