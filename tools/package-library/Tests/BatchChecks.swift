import AppKit
import SwiftUI

@main
struct BatchChecks {
    @MainActor
    static func main() throws {
        let work = FileManager.default.temporaryDirectory
            .appendingPathComponent("BatchChecks-\(UUID())", isDirectory: true)
        let r7 = Data("fixture7".utf8)
        let r6 = Data("fixture6".utf8)
        let other = Data("fixture?".utf8)
        let catalog = [
            FileFingerprint(bytes: r7.count, hash: Verifier.digest(r7), status: .r7Package),
            FileFingerprint(bytes: r6.count, hash: Verifier.digest(r6), status: .r6Package)
        ]
        var originals: [URL: Data] = [:]
        func fixture(_ path: String, _ data: Data) throws -> CheckResult {
            let url = work.appendingPathComponent(path)
            try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
            try data.write(to: url, options: .withoutOverwriting)
            originals[url] = data
            return Verifier.check(url, against: catalog)
        }

        let first = try fixture("甲/下载/Sony_A7M3-v0.01.zip", r7)
        let second = try fixture("乙/下载/Sony_A7M3-v0.01.zip", r6)
        let renamed = try fixture("备份/renamed.zip", r7)
        var batch = CheckBatch()
        batch.append([first])
        precondition(batch.folder(for: first) == nil)
        batch.append([second, renamed])
        precondition(batch.fileCount == 3 && batch.matchedCount == 3)
        precondition(batch.groups.map(\.status) == [.r7Package, .r6Package])
        precondition(batch.groups[0].files.map(\.url) == [first.url, renamed.url])
        precondition(batch.groups[1].files.map(\.url) == [second.url])
        precondition(batch.folder(for: first)?.hasSuffix("/甲/下载") == true)
        precondition(batch.folder(for: second)?.hasSuffix("/乙/下载") == true)
        precondition(batch.folder(for: renamed) == nil)
        if CommandLine.arguments.contains("--render") {
            try render(batch, width: 608, scheme: .light, to: work.appendingPathComponent("matches.png"))
        }

        let unknown = try fixture("丙/下载/Sony_A7M3-v0.01.zip", other)
        let unknownCopy = try fixture("备份/other.zip", other)
        let short = try fixture("备份/tiny.zip", Data([1]))
        let folder = Verifier.check(work)
        precondition(unknown.hash != nil && unknown.hash == unknownCopy.hash)
        precondition(short.hash == nil && short.status == .unknown)
        batch.append([unknown, unknownCopy, short, folder, folder])
        precondition(batch.fileCount == 8 && batch.matchedCount == 3)
        precondition(batch.groups.dropFirst(2).map(\.status) == [.unknown, .unknown, .unknown, .unreadable, .unreadable])
        precondition(batch.groups.dropFirst(2).allSatisfy { $0.files.count == 1 })
        precondition(batch.folder(for: unknown)?.hasSuffix("/丙/下载") == true)
        if CommandLine.arguments.contains("--render") {
            var mixed = CheckBatch()
            mixed.append([first, unknown, unknownCopy])
            try render(mixed, width: 440, scheme: .dark, to: work.appendingPathComponent("mixed.png"))
        }
        for (url, original) in originals {
            let after = try Data(contentsOf: url)
            precondition(after == original, "File changed at \(url.path)")
        }
        print("Batch checks passed. Fixtures at \(work.path)")
    }

    @MainActor
    private static func render(_ batch: CheckBatch, width: CGFloat, scheme: ColorScheme, to url: URL) throws {
        let content = BatchResultsView(batch: batch)
            .frame(width: width)
            .padding()
            .background(.background)
            .environment(\.colorScheme, scheme)
        let renderer = ImageRenderer(content: content)
        renderer.scale = 2
        guard let image = renderer.cgImage,
              let png = NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:]) else {
            throw CocoaError(.fileWriteUnknown)
        }
        try png.write(to: url)
    }
}
