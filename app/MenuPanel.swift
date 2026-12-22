import ServiceManagement
import SwiftUI

private let mint = Color(red: 0.30, green: 0.93, blue: 0.79)
private let ink = Color(red: 0.035, green: 0.10, blue: 0.12)
private let amber = Color(red: 1, green: 0.72, blue: 0.33)

struct MenuPanel: View {
    @ObservedObject var instrument: Instrument

    private var failed: Bool { instrument.status?.failedToStart == true }
    private var connection: String {
        if instrument.status == nil { return "Starting MIDI…" }
        if failed { return "MIDI unavailable" }
        if instrument.active { return "ATOM SQ · Enabled" }
        return instrument.connected ? "ATOM SQ · Connected" : "Waiting for ATOM SQ"
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 10) {
                Image(nsImage: NSApp.applicationIconImage).resizable().frame(width: 44, height: 44)
                VStack(alignment: .leading, spacing: 2) {
                    Text("ATOM SQ Middleware").font(.system(size: 18, weight: .bold, design: .rounded))
                    Text(connection).font(.callout).foregroundStyle(.secondary)
                }
                Spacer()
                Circle().fill(instrument.connected ? (instrument.active ? .green : .teal) : .orange)
                    .frame(width: 8, height: 8).accessibilityHidden(true)
            }
            if let status = instrument.status, status.active {
                Monitor(status: status)
            } else if !failed {
                Text(instrument.connected
                     ? "Monitor only ATOM SQ Middleware in your DAW. Leave the SQ unassigned as a control surface and release all pads."
                     : "Connect one ATOM SQ by USB in MIDI mode. Make sure no DAW control surface is using it.")
                    .foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
            }
            if let error = instrument.status?.message, !error.isEmpty {
                Label { Text(error) } icon: {
                    Image(systemName: "exclamationmark.triangle.fill").foregroundStyle(.orange)
                }.fixedSize(horizontal: false, vertical: true)
            }
            controls
            Divider()
            routing
            Toggle(isOn: $instrument.showChord) {
                Label("Show chord in menu bar", systemImage: "music.note")
                    .frame(maxWidth: .infinity, alignment: .leading)
            }.toggleStyle(.switch).controlSize(.small)
                .help("Show the SQ’s last chord or voicing next to the icon while enabled")
            login
            Divider()
            HStack {
                Text("Version \(Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "")")
                    .font(.caption).foregroundStyle(.secondary)
                Spacer()
                Button("Quit ATOM SQ Middleware") { NSApp.terminate(nil) }
                    .buttonStyle(.plain).keyboardShortcut("q")
            }
        }
        .padding(18)
        .frame(width: 338)
        .fixedSize(horizontal: false, vertical: true)
    }

    @ViewBuilder private var controls: some View {
        if failed {
            Button("Retry MIDI", action: instrument.start).buttonStyle(ActionStyle())
        } else if instrument.active {
            HStack(spacing: 10) {
                Button { instrument.send(.disable) } label: {
                    Label("Disable Chords", systemImage: "power")
                }.buttonStyle(ActionStyle())
                Button { instrument.send(.panic) } label: {
                    Label("Panic", systemImage: "speaker.slash.fill")
                }
                .buttonStyle(ActionStyle(panic: true)).frame(width: 100)
                .help("Stop all notes and clear Hold without leaving Chords")
            }
        } else {
            Button { instrument.send(.enable) } label: {
                Label("Enable Chords", systemImage: "power")
            }.buttonStyle(ActionStyle()).disabled(!instrument.connected)
        }
    }

    private var routing: some View {
        VStack(alignment: .leading, spacing: 10) {
            Button { instrument.showGuide.toggle() } label: {
                HStack {
                    Label("MIDI setup", systemImage: "cable.connector")
                    Spacer()
                    Text(failed ? "Unavailable" : "ATOM SQ Middleware").foregroundStyle(.secondary)
                    Image(systemName: instrument.showGuide ? "chevron.down" : "chevron.right")
                        .font(.caption.bold()).foregroundStyle(.secondary)
                }.contentShape(Rectangle())
            }.buttonStyle(.plain)
            if instrument.showGuide {
                VStack(alignment: .leading, spacing: 8) {
                    Text("1. Leave the ATOM SQ unassigned as a DAW control surface.")
                    Text("2. Enable **ATOM SQ Middleware** as a MIDI input. In Live, turn on **Track** only.")
                    Text("3. On an instrument track, monitor **ATOM SQ Middleware** only, not the raw SQ or All Inputs.")
                    Text("4. Enable Chords, then play the bottom pads. Press Song, Inst, Editor or User to exit.")
                }
                .font(.callout).fixedSize(horizontal: false, vertical: true)
                .padding(12).background(.secondary.opacity(0.08), in: RoundedRectangle(cornerRadius: 10))
            }
        }
    }

    private var login: some View {
        VStack(alignment: .leading, spacing: 8) {
            if instrument.loginStatus == .requiresApproval {
                Button("Approve in Login Items…") { SMAppService.openSystemSettingsLoginItems() }
            } else {
                Toggle(isOn: Binding(get: { instrument.loginStatus == .enabled }, set: instrument.setLogin)) {
                    Label("Launch at login", systemImage: "power")
                        .frame(maxWidth: .infinity, alignment: .leading)
                }.toggleStyle(.switch).controlSize(.small)
                    .help("Keep the MIDI input available. Chords always starts disabled.")
            }
            if let error = instrument.loginError {
                Text(error).font(.callout).fixedSize(horizontal: false, vertical: true)
            }
        }
    }
}

private struct ActionStyle: ButtonStyle {
    @Environment(\.isEnabled) var enabled
    var panic = false

    func makeBody(configuration: Configuration) -> some View {
        configuration.label.font(.system(size: 14, weight: .semibold))
            .frame(maxWidth: .infinity, minHeight: 38)
            .foregroundStyle(enabled ? ink : Color.secondary)
            .background(enabled ? (panic ? amber : mint) : .secondary.opacity(0.12),
                        in: RoundedRectangle(cornerRadius: 10))
            .contentShape(Rectangle())
            .opacity(configuration.isPressed ? 0.65 : 1)
    }
}

private struct Monitor: View {
    let status: SQStatus

    var body: some View {
        VStack(spacing: 14) {
            HStack {
                Text(status.mode).tracking(1).foregroundStyle(mint)
                Spacer()
                Text("HOLD \(status.hold.uppercased())")
                    .foregroundStyle(status.hold == "On" ? amber : .white.opacity(0.65))
            }.font(.system(size: 11, weight: .semibold, design: .monospaced))
            VStack(spacing: 3) {
                Text(status.title).font(.system(size: 29, weight: .semibold, design: .rounded))
                Text(status.notes.isEmpty ? (status.detail.isEmpty ? "Play a root pad" : status.detail) : status.notes)
                    .font(.system(size: 13, design: .monospaced)).foregroundStyle(.white.opacity(0.8))
            }.lineLimit(1).minimumScaleFactor(0.8)
            HStack(spacing: 4) {
                ForEach(0..<16) { pad in
                    RoundedRectangle(cornerRadius: 3)
                        .fill(status.roots & (1 << pad) != 0 ? amber : mint.opacity(0.35))
                        .frame(height: 14)
                }
            }.accessibilityElement(children: .ignore)
                .accessibilityLabel("\(status.roots.nonzeroBitCount) selected roots")
            HStack {
                Text("Roll").foregroundStyle(.white.opacity(0.65))
                Text(status.roll)
                Spacer()
                Text("Pattern").foregroundStyle(.white.opacity(0.65))
                Text(status.pattern)
            }.font(.system(size: 12, weight: .medium, design: .rounded))
        }
        .foregroundStyle(.white).padding(14)
        .background(LinearGradient(colors: [ink, Color(red: 0.07, green: 0.16, blue: 0.19)],
                                   startPoint: .topLeading, endPoint: .bottomTrailing),
                    in: RoundedRectangle(cornerRadius: 14))
    }
}
