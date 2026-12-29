// caption.swift <out.png> <chữ> — vẽ MỘT phụ đề thành PNG nền trong suốt, rộng 886 px (bề ngang video).
// Phụ đề là lớp chữ duy nhất phủ lên hình quay: viên thuốc trắng, chữ đậm màu tối (tương phản cao
// trên giao diện tối của app). Chạy: swift caption.swift out.png "Gõ Telex, ra đúng dấu"
import AppKit

let args = CommandLine.arguments
guard args.count == 3 else {
    FileHandle.standardError.write("usage: caption.swift <out.png> <text>\n".data(using: .utf8)!)
    exit(2)
}
let width = 886, fontSize: CGFloat = 54, padX: CGFloat = 40, padY: CGFloat = 22, margin: CGFloat = 8
let font = NSFont.systemFont(ofSize: fontSize, weight: .bold)
let text = NSAttributedString(string: args[2], attributes: [
    .font: font,
    .foregroundColor: NSColor(calibratedWhite: 0.07, alpha: 1),
])
let textSize = text.size()
let pillW = ceil(textSize.width) + padX * 2, pillH = ceil(textSize.height) + padY * 2
guard pillW <= CGFloat(width) - 2 * margin else {
    FileHandle.standardError.write("caption too long for 886 px: \(args[2])\n".data(using: .utf8)!)
    exit(1)
}
let height = Int(pillH + 2 * margin)
let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: width, pixelsHigh: height, bitsPerSample: 8,
                           samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                           colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
rep.size = NSSize(width: width, height: height)
NSGraphicsContext.saveGraphicsState()
NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
let pill = NSRect(x: (CGFloat(width) - pillW) / 2, y: margin, width: pillW, height: pillH)
NSColor(calibratedWhite: 1, alpha: 0.97).setFill()
NSBezierPath(roundedRect: pill, xRadius: pillH / 2, yRadius: pillH / 2).fill()
text.draw(at: NSPoint(x: pill.minX + padX, y: pill.minY + padY))
NSGraphicsContext.restoreGraphicsState()
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: args[1]))
