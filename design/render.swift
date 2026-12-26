// SVG → PNG. Aufruf: swift design/render.swift <ein.svg> <aus.png> <Pixel> [Hintergrund-Hex]
import AppKit
let a = CommandLine.arguments
let px = Int(a[3])!
let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: px, pixelsHigh: px, bitsPerSample: 8, samplesPerPixel: 4,
                           hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
NSGraphicsContext.current!.imageInterpolation = .high
let r = NSRect(x: 0, y: 0, width: px, height: px)
if a.count > 4, let v = UInt32(a[4], radix: 16) {
    NSColor(deviceRed: CGFloat(v >> 16 & 255)/255, green: CGFloat(v >> 8 & 255)/255, blue: CGFloat(v & 255)/255, alpha: 1).setFill(); r.fill()
}
guard let img = NSImage(contentsOfFile: a[1]) else { fatalError("SVG nicht lesbar: \(a[1])") }
img.size = r.size
img.draw(in: r)
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: a[2]))
