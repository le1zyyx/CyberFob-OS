// Reads the QR codes in pictures with Apple's Vision, the way an iPhone does: one line per file, the text or "-".
// swiftc -O tools/qr_read.swift -o build/qr_read && build/qr_read out/qr.png
import AppKit
import Vision

for path in CommandLine.arguments.dropFirst() {
    guard let image = NSImage(contentsOfFile: path)?.cgImage(forProposedRect: nil, context: nil, hints: nil) else { print("-"); continue }
    let request = VNDetectBarcodesRequest()
    request.symbologies = [.qr]
    try? VNImageRequestHandler(cgImage: image).perform([request])
    print(request.results?.first?.payloadStringValue ?? "-")
}
