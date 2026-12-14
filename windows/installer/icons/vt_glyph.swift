// vt_glyph.swift — the Vᴛ tray glyph as one PNG per pixel size, for make_icons.py.
// Same geometry as Scripts/make_icon.swift (MenuIcon.pdf), but the border is a WHOLE number
// of pixels sitting on the pixel grid: scaling the 16-pt PDF to 20 / 24 / 40 px gave a
// 1.25 / 1.5 / 2.5 px border that antialiased into a soft grey line on the taskbar.
//
// Usage: swift vt_glyph.swift <outDir> <size>...      → <outDir>/vt<size>.png (black on clear)
import AppKit
import CoreText
import ImageIO
import UniformTypeIdentifiers

func glyphPath(_ ch: Character, weight: NSFont.Weight, size: CGFloat,
               baselineY: CGFloat, leftX: CGFloat) -> (path: CGPath, width: CGFloat) {
    let font = NSFont.systemFont(ofSize: size, weight: weight) as CTFont
    var chars = [UniChar](String(ch).utf16)
    var glyph = CGGlyph()
    CTFontGetGlyphsForCharacters(font, &chars, &glyph, 1)
    var bbox = CGRect.zero
    withUnsafeMutablePointer(to: &glyph) { g in
        bbox = CTFontGetBoundingRectsForGlyphs(font, .default, g, nil, 1)
    }
    var transform = CGAffineTransform(translationX: leftX - bbox.minX, y: baselineY)
    return (CTFontCreatePathForGlyph(font, glyph, &transform)!, bbox.width)
}

let args = CommandLine.arguments
guard args.count >= 3 else { fputs("usage: vt_glyph.swift <outDir> <size>...\n", stderr); exit(1) }
for arg in args[2...] {
    guard let px = Int(arg), px > 0 else { fputs("bad size \(arg)\n", stderr); exit(1) }
    let S = CGFloat(px)
    let ctx = CGContext(data: nil, width: px, height: px, bitsPerComponent: 8, bytesPerRow: 0,
                        space: CGColorSpace(name: CGColorSpace.sRGB)!,
                        bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    let border = max(1, (S / 16).rounded())          // whole pixels; half-width inset keeps it on the grid
    let box = CGRect(x: border / 2, y: border / 2, width: S - border, height: S - border)
    let radius = box.height * 0.28
    let capPerPt = glyphPath("V", weight: .bold, size: 20, baselineY: 0, leftX: 0).path.boundingBox.height / 20
    let vSize = S * 0.53 / capPerPt
    let tSize = vSize * 0.4
    let gap = -vSize * 0.05
    let vW = glyphPath("V", weight: .bold, size: vSize, baselineY: 0, leftX: 0)
    let tW = glyphPath("T", weight: .black, size: tSize, baselineY: 0, leftX: 0)
    // Baseline on a pixel row so the foot of the letters is a hard edge.
    let baselineY = (box.minY + (box.height - vW.path.boundingBox.height) / 2).rounded()
    let leftX = box.minX + (box.width - (vW.width + gap + tW.width)) / 2
    let v = glyphPath("V", weight: .bold, size: vSize, baselineY: baselineY, leftX: leftX)
    let t = glyphPath("T", weight: .black, size: tSize, baselineY: baselineY, leftX: leftX + v.width + gap)

    ctx.setStrokeColor(CGColor.black)
    ctx.setFillColor(CGColor.black)
    ctx.setLineWidth(border)
    ctx.addPath(CGPath(roundedRect: box, cornerWidth: radius, cornerHeight: radius, transform: nil))
    ctx.strokePath()
    ctx.addPath(v.path); ctx.addPath(t.path)
    ctx.fillPath()
    ctx.setLineWidth(tSize * 0.06)
    ctx.setLineJoin(.round)
    ctx.addPath(t.path)
    ctx.strokePath()

    let url = URL(fileURLWithPath: args[1]).appendingPathComponent("vt\(px).png")
    let dest = CGImageDestinationCreateWithURL(url as CFURL, UTType.png.identifier as CFString, 1, nil)!
    CGImageDestinationAddImage(dest, ctx.makeImage()!, nil)
    guard CGImageDestinationFinalize(dest) else { fputs("cannot write \(url.path)\n", stderr); exit(1) }
}
