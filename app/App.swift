import AppKit
import ServiceManagement
import SwiftUI

@MainActor
final class Instrument: ObservableObject {
    @Published private(set) var status: SQStatus?
    @Published private(set) var loginStatus = SMAppService.mainApp.status
    @Published private(set) var loginError: String?
    @Published var showGuide = false
    @Published var showChord = UserDefaults.standard.bool(forKey: "showChord") {
        didSet {
            UserDefaults.standard.set(showChord, forKey: "showChord")
            onDisplayChange?()
        }
    }
    var onDisplayChange: (() -> Void)?
    private let engine = SQEngine()
    private var activity: NSObjectProtocol?

    var active: Bool { status?.active == true }
    var connected: Bool { (status?.connection ?? 0) != 0 }

    func start() {
        status = nil
        engine.start { [weak self] snapshot in
            guard let self else { return }
            let enableChanged = snapshot.active != self.active
            let titleChanged = self.showChord && snapshot.title != self.status?.title
            if enableChanged {
                if snapshot.active {
                    self.activity = ProcessInfo.processInfo.beginActivity(
                        options: .userInitiatedAllowingIdleSystemSleep, reason: "Playing ATOM SQ Middleware")
                } else if let activity = self.activity {
                    ProcessInfo.processInfo.endActivity(activity)
                    self.activity = nil
                }
            }
            self.status = snapshot
            if enableChanged || titleChanged { self.onDisplayChange?() }
        }
    }

    func send(_ action: SQAction) {
        engine.request(action, connection: status?.connection ?? 0)
    }

    func stop() { engine.stop() }

    func refreshLogin() { loginStatus = SMAppService.mainApp.status }

    func setLogin(_ enabled: Bool) {
        loginError = nil
        do {
            if enabled { try SMAppService.mainApp.register() }
            else { try SMAppService.mainApp.unregister() }
        } catch {
            loginError = "Move ATOM SQ Middleware to Applications and check Login Items in System Settings. \(error.localizedDescription)"
        }
        refreshLogin()
    }
}

@main @MainActor
final class AppDelegate: NSObject, NSApplicationDelegate {
    private let instrument = Instrument()
    private let popover = NSPopover()
    private let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)

    static func main() {
        let app = NSApplication.shared
        let delegate = AppDelegate()
        app.delegate = delegate
        withExtendedLifetime(delegate) { app.run() }
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        instrument.onDisplayChange = { [weak self] in self?.updateIcon() }
        item.button?.imagePosition = .imageLeading
        item.button?.target = self
        item.button?.action = #selector(toggle)
        popover.behavior = .transient
        let content = NSHostingController(rootView: MenuPanel(instrument: instrument))
        content.sizingOptions = [.preferredContentSize]
        popover.contentViewController = content
        NSWorkspace.shared.notificationCenter.addObserver(
            self, selector: #selector(sleeping(_:)), name: NSWorkspace.willSleepNotification, object: nil)
        instrument.start()
        updateIcon()
    }

    private func updateIcon() {
        let name = instrument.active ? "rectangle.grid.3x2.fill" : "rectangle.grid.3x2"
        let label = instrument.active ? "ATOM SQ Middleware enabled" : "ATOM SQ Middleware"
        item.button?.image = NSImage(systemSymbolName: name, accessibilityDescription: label)
        item.button?.toolTip = label
        let chord = instrument.active && instrument.showChord ? instrument.status?.title ?? "" : ""
        item.button?.title = chord.isEmpty ? "" : " \(chord)"
    }

    @objc private func toggle() {
        if popover.isShown { popover.performClose(nil) }
        else if let button = item.button {
            instrument.refreshLogin()
            popover.show(relativeTo: button.bounds, of: button, preferredEdge: .minY)
        }
    }

    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows: Bool) -> Bool {
        if !popover.isShown { toggle() }
        return true
    }

    @objc private func sleeping(_ notification: Notification) { instrument.send(.disable) }
    func applicationWillTerminate(_ notification: Notification) { instrument.stop() }
}
