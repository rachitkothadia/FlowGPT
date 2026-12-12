import AppKit
import SwiftUI
import Observation
import FlowCore
import ServiceManagement

@MainActor @Observable final class BrowserBridgeModel {
    let browser: ChatGPTBrowser
    let permissions = Permissions()
    let shortcuts = ShortcutService()
    let session: BrowserDictationSession
    let updater = MacUpdater()
    var launchAtLogin = false
    var history: [DictationResult] = []
    var notice = ""
    private(set) var shortcutPresses = 0
    private let store: HistoryStore
    let isDesignPreview: Bool
    private var historyReady = false
    @ObservationIgnored private var statePolling: Task<Void, Never>?
    init(enableShortcut: Bool = true, designPreview: Bool = false) {
        isDesignPreview = designPreview
        browser = ChatGPTBrowser(fixtureHTML: designPreview ? "<html><body>Isolated design fixture</body></html>" : nil)
        session = BrowserDictationSession(browser: browser, insertion: InsertionService())
        let support = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Flow", isDirectory: true)
        store = HistoryStore(url: support.appendingPathComponent("browser-history-v1.json"))
        session.saveResult = { [weak self] result in
            guard let self, historyReady else { throw FlowError.storage }
            let updated = Array(([result] + history).prefix(100))
            try await store.save(updated)
            history = updated
        }
        if designPreview {
            history = [
                DictationResult(raw: "आज के लिए तीन काम हैं:\n1. Send the project proposal.\n2. Grocery shopping कर लेना.\n3. शाम को meeting notes review करना.", final: "आज के लिए तीन काम हैं:\n1. Send the project proposal.\n2. Grocery shopping कर लेना.\n3. शाम को meeting notes review करना.", mode: .verbatim),
                DictationResult(raw: "The frontend connects to the backend through an API. Store the response in the database, then update the interface.", final: "The frontend connects to the backend through an API. Store the response in the database, then update the interface.", mode: .verbatim)
            ]
            historyReady = true
            return
        }
        Task {
            do { history = try await store.load(); historyReady = true }
            catch { notice = "Browser history could not be read. Recording is disabled to protect existing history." }
        }
        if enableShortcut {
            shortcuts.onPress = { [weak self] in
                guard let self else { return }
                shortcutPresses += 1; toggle()
            }
            shortcuts.onFailure = { [weak self] in self?.notice = "Keyboard monitoring was interrupted. Recheck permissions." }
            permissions.onChange = { [weak self] in self?.configureShortcut() }
        }
        permissions.refresh()
        launchAtLogin = SMAppService.mainApp.status == .enabled
        browser.restoreConnection()
        statePolling = Task { [weak self] in
            while !Task.isCancelled {
                do { try await Task.sleep(for: .milliseconds(80)) } catch { return }
                guard let self else { return }
                if session.state == .recording, let live = await browser.liveTranscript() { await session.receiveLive(live) }
                if session.state == .recording, await browser.finishedInPage(), session.state == .recording { session.finish() }
            }
        }
    }
    func configureShortcut() {
        guard permissions.accessibility, permissions.inputMonitoring, !permissions.needsRestart else { shortcuts.stop(); return }
        guard !shortcuts.isRunning else { return }
        do { try shortcuts.start(.fnSpace) }
        catch { notice = error.localizedDescription }
    }
    func toggle(localPreview: Bool? = nil) {
        guard !isDesignPreview else { return }
        guard historyReady else { notice = "Wait for local history to load, or resolve its storage error."; return }
        let inside = localPreview ?? false
        session.toggle(localPreview: inside)
    }
    func stopPolling() { statePolling?.cancel(); statePolling = nil; updater.stopAutomaticChecks(); browser.shutdown() }
    func setLaunchAtLogin(_ enabled: Bool) {
        guard !isDesignPreview else { launchAtLogin = enabled; return }
        do {
            if enabled { try SMAppService.mainApp.register() } else { try SMAppService.mainApp.unregister() }
            launchAtLogin = SMAppService.mainApp.status == .enabled
            if enabled && !launchAtLogin { notice = "Allow FlowGpt in System Settings → General → Login Items." }
        } catch { notice = "Couldn’t change launch at login. Check System Settings → General → Login Items." }
    }
    func refreshLaunchAtLogin() { if !isDesignPreview { launchAtLogin = SMAppService.mainApp.status == .enabled } }
    func writeIntegrationReport() {
        guard CommandLine.arguments.contains("--bridge-integration-check") else { return }
        let report: [String: Any] = ["state": session.state.rawValue, "shortcutPresses": shortcutPresses,
            "shortcutRunning": shortcuts.isRunning, "accessibility": permissions.accessibility,
            "inputMonitoring": permissions.inputMonitoring, "microphone": permissions.microphone,
            "connected": browser.connected, "browserWindowHidden": !browser.connectionWindowVisible,
            "localPreview": session.localPreview, "historyCount": history.count, "message": session.message]
        if let data = try? JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys]) {
            try? data.write(to: URL(fileURLWithPath: "/tmp/flowgpt-integration-check.json"), options: .atomic)
        }
    }
}

private final class BridgeHUDPanel: NSPanel {
    override var canBecomeKey: Bool { false }
    override var canBecomeMain: Bool { false }
}
private struct BridgeHUD: View {
    let session: BrowserDictationSession
    let browser: ChatGPTBrowser
    var body: some View {
        FlowGptRecordingStrip(state: session.state, audioLevel: browser.audioLevel, finish: { if session.state == .recording { session.finish() } else { session.cancel() } })
    }
}

private struct UpdateNotice: View {
    let version: String
    let update: () -> Void
    let later: () -> Void
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Label("FlowGpt \(version) is available", systemImage: "arrow.down.circle")
                .font(.headline)
            Text("A new update is ready to download.").font(.subheadline).foregroundStyle(.secondary)
            HStack { Button("Later", action: later); Spacer(); Button("Download update", action: update).buttonStyle(.borderedProminent) }
        }.padding(18).frame(width: 300)
            .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 18))
    }
}

@MainActor final class BrowserBridgeDelegate: NSObject, NSApplicationDelegate, NSWindowDelegate {
    private var model: BrowserBridgeModel!
    private var settings: NSWindow!
    private var panel: NSPanel!
    private var status: NSStatusItem!
    private var updatePanel: NSPanel?
    private var hudDismissal: Task<Void, Never>?
    private var activationObserver: NSObjectProtocol?
    private var previousApp: NSRunningApplication?
    private var settingsPresentation: Task<Void, Never>?
    static let reopenNotification = Notification.Name("in.vardaan.flow.showSettings")
    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(CommandLine.arguments.contains("--background") ? .accessory : .regular)
        DistributedNotificationCenter.default().addObserver(self, selector: #selector(reopenRequested(_:)), name: Self.reopenNotification, object: nil)
        let checkingWindows = CommandLine.arguments.contains("--bridge-window-check")
        model = BrowserBridgeModel(enableShortcut: !checkingWindows && !CommandLine.arguments.contains("--bridge-no-shortcut"), designPreview: checkingWindows)
        settings = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 850, height: 640), styleMask: [.titled, .closable, .resizable], backing: .buffered, defer: false)
        settings.title = "FlowGpt"; settings.isReleasedWhenClosed = false; settings.delegate = self
        settings.contentView = NSHostingView(rootView: BrowserBridgeView(model: model)); settings.center()
        settings.minSize = NSSize(width: 760, height: 580)
        settings.toolbarStyle = .unified
        panel = BridgeHUDPanel(contentRect: NSRect(x: 0, y: 0, width: 116, height: 44), styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
        panel.isOpaque = false; panel.backgroundColor = .clear; panel.level = .floating; panel.hidesOnDeactivate = false
        panel.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]
        panel.contentView = NSHostingView(rootView: BridgeHUD(session: model.session, browser: model.browser))
        model.session.onState = { [weak self] state in
            guard let self else { return }
            model.writeIntegrationReport()
            hudDismissal?.cancel()
            if state == .error || state == .copied {
                panel.orderFrontRegardless()
                let origin = panel.frame.origin
                let reduceMotion = NSWorkspace.shared.accessibilityDisplayShouldReduceMotion
                hudDismissal = Task { @MainActor [weak self] in
                    guard let self else { return }
                    for frame in 0..<36 {
                        guard !Task.isCancelled else { return }
                        let time = Double(frame) / 60
                        let shift = sin(time * 55) * 7 * exp(-time * 5)
                        if !reduceMotion && state == .error { panel.setFrameOrigin(NSPoint(x: origin.x + shift, y: origin.y)) }
                        do { try await Task.sleep(for: .milliseconds(16)) } catch { return }
                    }
                    guard !Task.isCancelled else { return }
                    panel.setFrameOrigin(origin)
                    if state == .copied { do { try await Task.sleep(for: .seconds(1)) } catch { return } }
                    guard !Task.isCancelled else { return }
                    panel.orderOut(nil)
                }
            } else if state.busy {
                let screen = NSScreen.screens.first { $0.frame.contains(NSEvent.mouseLocation) } ?? NSScreen.main
                if let frame = screen?.visibleFrame { panel.setFrameOrigin(NSPoint(x: frame.midX - 58, y: frame.minY + 2)) }
                panel.orderFrontRegardless()
            } else {
                panel.orderOut(nil)
            }
            // Completion must never steal the destination's focus or reopen a
            // window the user closed. Errors/recovery remain available here.
            status?.button?.toolTip = "FlowGpt · " + model.session.message
        }
        InsertionService.prepareFrontmostApplication()
        rememberForegroundApp(NSWorkspace.shared.frontmostApplication)
        activationObserver = NSWorkspace.shared.notificationCenter.addObserver(forName: NSWorkspace.didActivateApplicationNotification, object: nil, queue: .main) { [weak self] _ in
            MainActor.assumeIsolated {
                self?.rememberForegroundApp(NSWorkspace.shared.frontmostApplication)
                InsertionService.prepareFrontmostApplication()
            }
        }
        let main = NSMenu(), appItem = NSMenuItem(), appMenu = NSMenu(title: "FlowGpt")
        let settingsItem = NSMenuItem(title: "History and settings", action: #selector(showSettings), keyEquivalent: ","); settingsItem.target = self
        appMenu.addItem(settingsItem)
        let quitItem = NSMenuItem(title: "Quit FlowGpt", action: #selector(quit), keyEquivalent: "q"); quitItem.target = self
        appMenu.addItem(quitItem); appItem.submenu = appMenu; main.addItem(appItem)
        let editItem = NSMenuItem(), edit = NSMenu(title: "Edit")
        for (title, action, key) in [("Cut", "cut:", "x"), ("Copy", "copy:", "c"), ("Paste", "paste:", "v"), ("Select All", "selectAll:", "a")] { edit.addItem(NSMenuItem(title: title, action: Selector(action), keyEquivalent: key)) }
        editItem.submenu = edit; main.addItem(editItem); NSApp.mainMenu = main
        let loginLaunch = NSAppleEventManager.shared().currentAppleEvent?.eventID == AEEventID(kAEOpenApplication)
            && NSAppleEventManager.shared().currentAppleEvent?.paramDescriptor(forKeyword: keyAEPropData)?.enumCodeValue == OSType(keyAELaunchedAsLogInItem)
        registerStatusItem()
        if !CommandLine.arguments.contains("--background") && !loginLaunch { showSettings() } else { NSApp.setActivationPolicy(.accessory) }
        if checkingWindows { checkWindowLifecycle() }
        if !checkingWindows {
            model.updater.onAvailable = { [weak self] update in self?.showUpdateNotice(version: update.version) }
            model.updater.startAutomaticChecks { [weak self] in self?.model.session.state.busy ?? true }
        }
    }
    private func registerStatusItem() {
        status = NSStatusBar.system.statusItem(withLength: 20)
        // Use a new slot once, then preserve the user's placement across launches.
        status.autosaveName = "FlowGPT.Status"
        status.behavior = []
        status.isVisible = true
        if let image = NSImage(systemSymbolName: "waveform", accessibilityDescription: "FlowGPT") {
            image.size = NSSize(width: 16, height: 16); image.isTemplate = true
            status.button?.image = image
        } else { status.button?.title = "FG" }
        status.button?.setAccessibilityLabel("FlowGPT")
        status.button?.toolTip = "FlowGPT · Open dictation, history and settings"
        let menu = NSMenu()
        let connection = NSMenuItem(title: "Connecting to ChatGPT…", action: nil, keyEquivalent: "")
        connection.isEnabled = false; menu.addItem(connection); menu.addItem(.separator())
        for (title, action) in [("Start / finish dictation", #selector(toggle)), ("Connect ChatGPT", #selector(connect)), ("Open FlowGPT", #selector(showSettings)), ("Quit FlowGpt", #selector(quit))] {
            let item = NSMenuItem(title: title, action: action, keyEquivalent: ""); item.target = self; menu.addItem(item)
        }
        status.menu = menu
        menu.delegate = self
    }
    private func showUpdateNotice(version: String) {
        guard !model.session.state.busy else { return }
        let notice = BridgeHUDPanel(contentRect: NSRect(x: 0, y: 0, width: 336, height: 140),
            styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
        notice.isOpaque = false; notice.backgroundColor = .clear; notice.level = .floating
        notice.hidesOnDeactivate = false; notice.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]
        notice.contentView = NSHostingView(rootView: UpdateNotice(version: version, update: { [weak self] in
            guard let self, !model.session.state.busy else { return }
            updatePanel?.orderOut(nil)
            Task { await model.updater.downloadAndOpen() }
        }, later: { [weak self] in self?.updatePanel?.orderOut(nil) }))
        if let frame = NSScreen.main?.visibleFrame { notice.setFrameOrigin(NSPoint(x: frame.maxX - 350, y: frame.minY + 14)) }
        updatePanel?.orderOut(nil); updatePanel = notice
        notice.orderFrontRegardless()
    }
    private func checkWindowLifecycle() {
        Task { @MainActor in await runWindowLifecycle() }
    }
    private func runWindowLifecycle() async {
        try? await Task.sleep(for: .milliseconds(300))
        let initiallyVisible = settings.isVisible && NSApp.activationPolicy() == .regular
        let originalItem = status
        settings.performClose(nil)
        try? await Task.sleep(for: .milliseconds(300))
        var checks: [String: Bool] = ["freshLaunchShowsWindow": initiallyVisible,
            "closedSettingsRemainResident": !settings.isVisible,
            "dockHiddenAfterClose": NSApp.activationPolicy() == .accessory,
            "flowReleasesForegroundAfterClose": !NSApp.isActive && NSWorkspace.shared.frontmostApplication != .current,
            "menuBarRegistered": status.isVisible && status.button != nil,
            "menuBarIconOrLabel": status.button?.image != nil || status.button?.title == "FG",
            "nonactivatingStrip": !panel.canBecomeKey && !panel.canBecomeMain]
        showSettings()
        try? await Task.sleep(for: .milliseconds(300))
        checks["settingsReopenFromMenu"] = settings.isVisible && NSApp.activationPolicy() == .regular
        settings.setFrameOrigin(NSPoint(x: -20000, y: -20000))
        settings.performClose(nil)
        DistributedNotificationCenter.default().postNotificationName(Self.reopenNotification, object: nil, userInfo: nil, deliverImmediately: true)
        try? await Task.sleep(for: .milliseconds(300))
        checks["relaunchSignalShowsWindow"] = settings.isVisible && NSApp.activationPolicy() == .regular
        checks["reopenedWindowOnScreen"] = NSScreen.screens.contains { $0.visibleFrame.intersects(settings.frame) }
        checks["reopenedWindowCanReceiveKeyboard"] = settings.canBecomeKey
        checks["applicationUnhiddenOnReopen"] = !NSApp.isHidden
        settings.performClose(nil)
        try? await Task.sleep(for: .milliseconds(200))
        checks["dockHiddenAfterReclose"] = !settings.isVisible && NSApp.activationPolicy() == .accessory
        checks["menuBarItemSurvivesCloseAndReopen"] = status === originalItem && status.menu != nil
        model.session.onState?(.starting)
        checks["stripVisibleDuringStartup"] = panel.isVisible
        checks["compactStrip"] = panel.frame.size == NSSize(width: 116, height: 44)
        let screen = NSScreen.screens.first { $0.frame.contains(NSEvent.mouseLocation) } ?? NSScreen.main
        checks["stripAtUsableBottomEdge"] = screen.map { abs(panel.frame.minY - $0.visibleFrame.minY - 2) < 0.5 } ?? false
        for state: SessionState in [.success, .attempted, .cancelled] {
            model.session.onState?(state)
            checks["noReopenAfter\(state.rawValue)"] = !settings.isVisible && !panel.isVisible
        }
        let menuBarWindow = status.button?.window
        let occupiesRightSide = menuBarWindow.map { window in
            NSScreen.screens.contains { screen in
                let top = NSRect(x: screen.frame.midX, y: screen.frame.maxY - 50,
                                 width: screen.frame.width / 2, height: 50)
                return top.contains(NSPoint(x: window.frame.midX, y: window.frame.midY))
            }
        } ?? false
        let menuBar: [String: Any] = [
            "onRightSide": occupiesRightSide,
            "windowVisible": menuBarWindow?.isVisible ?? false,
            "windowUnoccluded": menuBarWindow?.occlusionState.contains(.visible) ?? false,
            "frameIntersectsDisplay": menuBarWindow.map { window in
                NSScreen.screens.contains { $0.frame.intersects(window.frame) }
            } ?? false,
            "frame": menuBarWindow.map { NSStringFromRect($0.frame) } ?? "none"
        ]
        let report: [String: Any] = ["menuBar": menuBar, "type": "Native window lifecycle fixture; no microphone, account or permissions changed", "checks": checks, "passed": checks.values.allSatisfy { $0 }]
        if let data = try? JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys]) { try? data.write(to: URL(fileURLWithPath: "/tmp/flowgpt-window-check.json"), options: .atomic) }
        NSApp.perform(#selector(NSApplication.terminate(_:)), with: nil, afterDelay: 0)
    }
    func windowShouldClose(_ sender: NSWindow) -> Bool {
        guard sender === settings else { return true }
        settingsPresentation?.cancel()
        let wasActive = NSApp.isActive
        sender.orderOut(nil)
        NSApp.setActivationPolicy(.accessory)
        if wasActive {
            NSApp.deactivate()
            DispatchQueue.main.async { [weak self] in
                guard let self, NSApp.activationPolicy() == .accessory else { return }
                let frontmost = NSWorkspace.shared.frontmostApplication
                if let frontmost, frontmost != .current, frontmost.activationPolicy == .regular { return }
                if let previousApp, !previousApp.isTerminated, previousApp.activate() { return }
                NSRunningApplication.runningApplications(withBundleIdentifier: "com.apple.finder").first?.activate()
            }
        }
        return false
    }
    private func rememberForegroundApp(_ app: NSRunningApplication?) {
        guard let app, app != .current, app.activationPolicy == .regular else { return }
        previousApp = app
    }
    @objc private func showSettings() {
        settingsPresentation?.cancel()
        rememberForegroundApp(NSWorkspace.shared.frontmostApplication)
        NSApp.setActivationPolicy(.regular)
        NSApp.unhide(nil)
        if settings.isMiniaturized { settings.deminiaturize(nil) }
        if !NSScreen.screens.contains(where: { $0.visibleFrame.intersects(settings.frame) }) { settings.center() }
        settings.makeKeyAndOrderFront(nil); NSApp.activate(ignoringOtherApps: true)
        // Switching from accessory to regular may finish on the next event turn.
        settingsPresentation = Task { @MainActor [weak self] in
            do { try await Task.sleep(for: .milliseconds(100)) } catch { return }
            guard let self, !Task.isCancelled, settings.isVisible else { return }
            NSApp.activate(ignoringOtherApps: true); settings.makeKeyAndOrderFront(nil)
        }
    }
    @objc private func reopenRequested(_ notification: Notification) { showSettings() }
    @objc private func toggle() { model.toggle() }
    @objc private func connect() { model.browser.show() }
    @objc private func quit() { NSApp.terminate(nil) }
    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows flag: Bool) -> Bool { showSettings(); return true }
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { false }
    func applicationDidBecomeActive(_ notification: Notification) { model?.permissions.refresh(); model?.refreshLaunchAtLogin() }
    func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply {
        hudDismissal?.cancel()
        settingsPresentation?.cancel()
        DistributedNotificationCenter.default().removeObserver(self)
        if let activationObserver { NSWorkspace.shared.notificationCenter.removeObserver(activationObserver) }
        model.stopPolling()
        model.shortcuts.stop()
        Task { await model.session.shutdown(); await InsertionService.waitForPendingPaste(); NSApp.reply(toApplicationShouldTerminate: true) }
        return .terminateLater
    }
}

extension BrowserBridgeDelegate: NSMenuDelegate {
    func menuWillOpen(_ menu: NSMenu) {
        menu.items.first?.title = model.session.state.busy ? model.session.message : (model.session.state == .idle ? model.browser.connectionMessage : model.session.message)
    }
}
