// make_vtx_icons.swift — draw the VTX app logo and the input-source icons.
//
// Usage: swift Scripts/make_vtx_icons.swift <outDir>
// Writes:
//   logo-1024.png      app icon: navy rounded square, "VT" white + "X" orange
//   logo-small.png     the same square with only the orange X, for 16/32 px slices
//   VI-outline.pdf     menu-bar icon of "VTX Telex" (template, letters in an outlined box)
//   VI-filled.pdf      list/palette icon of "VTX Telex" (template, letters knocked out of a filled box)
//   CM-outline.pdf, CM-filled.pdf   the same for "VTX Colemak"
// Scripts/make-vtx-icons.sh turns these into Assets.xcassets, AppIcon.icns and the PDFs Info.plist names.

import AppKit
import CoreText

let out = URL(fileURLWithPath: CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : ".")
try? FileManager.default.createDirectory(at: out, withIntermediateDirectories: true)

let navy = NSColor(srgbRed: 0x16 / 255.0, green: 0x22 / 255.0, blue: 0x3a / 255.0, alpha: 1)
let orange = NSColor(srgbRed: 0xff / 255.0, green: 0x8a / 255.0, blue: 0x1f / 255.0, alpha: 1)

func font(_ size: CGFloat, _ weight: NSFont.Weight) -> NSFont {
    let base = NSFont.systemFont(ofSize: size, weight: weight)
    if let rounded = base.fontDescriptor.withDesign(.rounded), let f = NSFont(descriptor: rounded, size: size) {
        return f
    }
    return base
}

/// Draws `runs` centered in `rect`, each run in its own colour, one line.
func drawCentered(_ runs: [(String, NSColor)], font f: NSFont, in rect: CGRect, kern: CGFloat = 0, ctx: CGContext) {
    let s = NSMutableAttributedString()
    for (text, color) in runs {
        s.append(NSAttributedString(string: text, attributes: [.font: f, .foregroundColor: color, .kern: kern]))
    }
    let line = CTLineCreateWithAttributedString(s)
    let bounds = CTLineGetBoundsWithOptions(line, .useGlyphPathBounds)
    let x = rect.midX - bounds.width / 2 - bounds.minX
    let y = rect.midY - bounds.height / 2 - bounds.minY
    ctx.textPosition = CGPoint(x: x, y: y)
    CTLineDraw(line, ctx)
}

func png(_ name: String, px: Int, draw: (CGContext, CGFloat) -> Void) {
    let cs = CGColorSpace(name: CGColorSpace.sRGB)!
    let ctx = CGContext(data: nil, width: px, height: px, bitsPerComponent: 8, bytesPerRow: 0,
                        space: cs, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: false)
    draw(ctx, CGFloat(px))
    let rep = NSBitmapImageRep(cgImage: ctx.makeImage()!)
    try! rep.representation(using: .png, properties: [:])!.write(to: out.appendingPathComponent(name))
}

/// macOS icon grid: the body is 824/1024 of the canvas with a ~185/1024 corner radius.
func appBody(_ s: CGFloat) -> CGPath {
    let inset = s * 100 / 1024
    let r = CGRect(x: inset, y: inset, width: s - 2 * inset, height: s - 2 * inset)
    return CGPath(roundedRect: r, cornerWidth: s * 185 / 1024, cornerHeight: s * 185 / 1024, transform: nil)
}

png("logo-1024.png", px: 1024) { ctx, s in
    ctx.saveGState()
    ctx.setShadow(offset: CGSize(width: 0, height: -s * 0.012), blur: s * 0.03,
                  color: NSColor.black.withAlphaComponent(0.3).cgColor)
    ctx.addPath(appBody(s)); ctx.setFillColor(navy.cgColor); ctx.fillPath()
    ctx.restoreGState()
    drawCentered([("VT", .white), ("X", orange)], font: font(s * 0.29, .heavy),
                 in: CGRect(x: 0, y: 0, width: s, height: s), kern: s * 0.004, ctx: ctx)
}

png("logo-small.png", px: 64) { ctx, s in
    ctx.addPath(appBody(s)); ctx.setFillColor(navy.cgColor); ctx.fillPath()
    drawCentered([("X", orange)], font: font(s * 0.56, .black),
                 in: CGRect(x: 0, y: 0, width: s, height: s), ctx: ctx)
}

/// Outline of `text` centered in `rect`, as one path (for knock-outs).
func textPath(_ text: String, font f: NSFont, in rect: CGRect, kern: CGFloat) -> CGPath {
    let s = NSAttributedString(string: text, attributes: [.font: f, .kern: kern])
    let line = CTLineCreateWithAttributedString(s)
    let bounds = CTLineGetBoundsWithOptions(line, .useGlyphPathBounds)
    let origin = CGPoint(x: rect.midX - bounds.width / 2 - bounds.minX,
                         y: rect.midY - bounds.height / 2 - bounds.minY)
    let path = CGMutablePath()
    for run in CTLineGetGlyphRuns(line) as! [CTRun] {
        let attrs = CTRunGetAttributes(run) as! [CFString: Any]
        let runFont = attrs[kCTFontAttributeName] as! CTFont
        let n = CTRunGetGlyphCount(run)
        var glyphs = [CGGlyph](repeating: 0, count: n)
        var points = [CGPoint](repeating: .zero, count: n)
        CTRunGetGlyphs(run, CFRange(location: 0, length: n), &glyphs)
        CTRunGetPositions(run, CFRange(location: 0, length: n), &points)
        for i in 0..<n {
            guard let g = CTFontCreatePathForGlyph(runFont, glyphs[i], nil) else { continue }
            path.addPath(g, transform: CGAffineTransform(translationX: origin.x + points[i].x,
                                                         y: origin.y + points[i].y))
        }
    }
    return path
}

/// 21×16 pt template PDF: black + alpha only (TextInputMenuAgent drops colour). macOS
/// fits the icon to the menu bar's ~16 pt icon height, so the box fills the whole height
/// (a 16×16 page with a 12 pt box drew noticeably smaller than the system's ABC badge)
/// and is wider than tall like that badge, which leaves room around two letters.
func badge(_ name: String, text: String, filled: Bool) {
    let url = out.appendingPathComponent(name) as CFURL
    var box = CGRect(x: 0, y: 0, width: 21, height: 16)
    let ctx = CGContext(url, mediaBox: &box, nil)!
    ctx.beginPDFPage(nil)
    NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: false)
    let frame = CGRect(x: 0.5, y: 0.75, width: 20, height: 14.5)
    // Wide letter pairs (CM) shrink until 3.5 pt of air is left inside each side of the box.
    var f = font(9, .heavy)
    while f.pointSize > 6,
          (text as NSString).size(withAttributes: [.font: f, .kern: 0.2]).width > frame.width - 7 {
        f = font(f.pointSize - 0.25, .heavy)
    }
    if filled {
        // Letters knocked out of the box: one even-odd fill of the box plus the glyph
        // outlines (a clear blend mode does nothing in a PDF context).
        let path = CGMutablePath()
        path.addPath(CGPath(roundedRect: frame, cornerWidth: 3.6, cornerHeight: 3.6, transform: nil))
        path.addPath(textPath(text, font: f, in: frame, kern: 0.2))
        ctx.addPath(path)
        ctx.setFillColor(NSColor.black.cgColor); ctx.fillPath(using: .evenOdd)
    } else {
        let stroke = frame.insetBy(dx: 0.7, dy: 0.7)
        ctx.addPath(CGPath(roundedRect: stroke, cornerWidth: 3, cornerHeight: 3, transform: nil))
        ctx.setStrokeColor(NSColor.black.cgColor); ctx.setLineWidth(1.4); ctx.strokePath()
        drawCentered([(text, .black)], font: f, in: frame, kern: 0.2, ctx: ctx)
    }
    ctx.endPDFPage()
    ctx.closePDF()
}

badge("VI-outline.pdf", text: "VI", filled: false)
badge("VI-filled.pdf", text: "VI", filled: true)
badge("CM-outline.pdf", text: "CM", filled: false)
badge("CM-filled.pdf", text: "CM", filled: true)
print("wrote icons to \(out.path)")
