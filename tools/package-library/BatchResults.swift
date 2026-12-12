import SwiftUI

struct BatchResultsView: View {
    let batch: CheckBatch

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text("已识别 \(batch.matchedCount) / \(batch.fileCount) 个文件")
                .font(.caption)
            if batch.fileCount <= 3 {
                rows
            } else {
                ScrollView { rows }
                    .frame(height: 154)
            }
        }
    }

    private var rows: some View {
        LazyVStack(alignment: .leading, spacing: 6) {
            ForEach(batch.groups.indices, id: \.self) { index in
                let group = batch.groups[index]
                if index > 0 { Divider() }
                if group.files.count > 1 {
                    HStack {
                        statusLabel(group.status)
                            .fontWeight(.medium)
                        Spacer()
                        Text("\(group.files.count) 个文件内容相同")
                            .foregroundStyle(.secondary)
                    }
                    ForEach(group.files.indices, id: \.self) { item in
                        fileLabel(group.files[item])
                            .padding(.leading, 20)
                    }
                } else if let file = group.files.first {
                    HStack {
                        fileLabel(file)
                        Spacer()
                        statusLabel(file.status)
                    }
                }
            }
        }
        .font(.callout)
    }

    private func fileLabel(_ file: CheckResult) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(file.filename)
            if let folder = batch.folder(for: file) {
                Text(folder)
                    .font(.caption)
                    .foregroundStyle(.secondary)
            }
        }
        .lineLimit(1)
        .truncationMode(.middle)
        .textSelection(.enabled)
        .accessibilityElement(children: .combine)
        .help(file.url.path)
    }

    private func statusLabel(_ status: CheckStatus) -> some View {
        Label(status.label, systemImage: status.matched ? "checkmark.circle.fill" : "exclamationmark.circle")
            .foregroundStyle(status.matched ? Color.primary : Color.orange)
            .fixedSize()
    }
}
