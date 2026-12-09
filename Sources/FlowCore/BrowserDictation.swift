import Foundation
import Observation

public enum BrowserBridgeError: LocalizedError, Equatable {
    case unavailable(String)
    public var errorDescription: String? { switch self { case .unavailable(let message): message } }
}

@MainActor public protocol BrowserDictationDriver: AnyObject {
    func start() async throws
    func finish() async throws -> String
    func discard(_ expected: String) async throws
    func cancel() async
}

/// A browser transcript is delivered verbatim. No API key or formatter participates.
@MainActor @Observable public final class BrowserDictationSession {
    public private(set) var state: SessionState = .idle
    public private(set) var message = "Connect ChatGPT to begin"
    public private(set) var text = ""
    public private(set) var localPreview = false
    public var onState: ((SessionState) -> Void)?
    public var saveResult: ((DictationResult) async throws -> Void)?
    private let browser: any BrowserDictationDriver
    private let insertion: any TextInsertion
    private var generation = UUID()
    private var work: Task<Void, Never>?
    private var liveFailed = false
    private var previewBusy = false
    private var stopAfterStart = false
    private let finishTimeout: Duration
    public init(browser: any BrowserDictationDriver, insertion: any TextInsertion, finishTimeout: Duration = .seconds(30)) {
        self.browser = browser; self.insertion = insertion; self.finishTimeout = finishTimeout
    }
    private func set(_ state: SessionState, _ message: String) {
        self.state = state; self.message = message; onState?(state)
    }
    public func toggle(localPreview: Bool = false) {
        if state == .recording { finish(); return }
        if state == .starting { finish(); return }
        if state.busy { cancel(); return }
        generation = UUID(); let token = generation
        liveFailed = false; previewBusy = false
        text = ""; self.localPreview = localPreview
        stopAfterStart = false
        if localPreview { insertion.reset() } else { insertion.captureTarget() }
        set(.starting, "Starting ChatGPT dictation…")
        work = Task {
            do {
                _ = try await BrowserDeadline.run(timeout: .seconds(25)) { [browser] in try await browser.start(); return true }
                try Task.checkCancellation(); guard generation == token else { return }
                set(.recording, "Recording your voice")
                if stopAfterStart { finish() }
            } catch {
                guard generation == token else { return }
                await cancelBrowser()
                guard generation == token else { return }
                set(.error, error.localizedDescription)
            }
        }
    }
    public func receiveLive(_ transcript: String) async {
        guard state == .recording, !localPreview, !previewBusy, !liveFailed, !transcript.isEmpty,
              let delivery = insertion as? any BrowserTextDelivery else { return }
        let token = generation; previewBusy = true
        defer { if generation == token { previewBusy = false } }
        do { _ = try await delivery.preview(transcript) }
        catch { if generation == token { liveFailed = true } }
    }
    public func finish() {
        if state == .starting { stopAfterStart = true; return }
        guard state == .recording else { return }
        let token = generation
        set(.transcribing, "Waiting for ChatGPT transcription…")
        work = Task {
            do {
                let transcript = try await BrowserDeadline.run(timeout: finishTimeout) { [browser] in try await browser.finish() }
                try Task.checkCancellation(); guard generation == token else { return }
                guard !transcript.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else {
                    throw BrowserBridgeError.unavailable("No speech captured. Try dictating again.")
                }
                _ = try TextValidation.validate(transcript)
                let raw = transcript
                text = transcript
                // Persist before clearing the owned draft or attempting insertion.
                // If persistence fails the browser draft is kept for recovery.
                try await saveResult?(DictationResult(raw: raw, final: text, mode: .verbatim))
                try Task.checkCancellation(); guard generation == token else { return }
                var draftNotice = ""
                do { _ = try await BrowserDeadline.run(timeout: .seconds(5)) { [browser] in try await browser.discard(raw); return true } }
                catch { draftNotice = " · ChatGPT draft kept; clear it before recording again" }
                try Task.checkCancellation(); guard generation == token else { return }
                if localPreview { set(.success, "Transcript saved in FlowGpt" + draftNotice); return }
                set(.inserting, "Inserting…")
                let outcome: InsertionOutcome
                do {
                    if liveFailed { throw FlowError.targetChanged }
                    outcome = try await insertion.insert(text, preserveClipboard: true)
                } catch {
                    try Task.checkCancellation(); guard generation == token else { return }
                    guard let delivery = insertion as? any BrowserTextDelivery else { throw error }
                    try delivery.copyTranscript(text)
                    set(.copied, "Copied"); return
                }
                try Task.checkCancellation(); guard generation == token else { return }
                set(outcome == .confirmed ? .success : .attempted,
                    (outcome == .confirmed ? "Inserted" : "Saved; insertion could not be verified") + draftNotice)
            } catch {
                guard generation == token else { return }
                await cancelBrowser()
                guard generation == token else { return }
                set(.error, error.localizedDescription)
            }
        }
    }
    public func cancel() {
        guard state.busy else { return }
        generation = UUID(); work?.cancel()
        stopAfterStart = false
        set(.starting, "Cancelling browser dictation…")
        work = Task { await cancelBrowser(); insertion.reset(); set(.cancelled, "Cancelled") }
    }
    private func cancelBrowser() async {
        _ = try? await BrowserDeadline.run(timeout: .seconds(3)) { [browser] in await browser.cancel(); return true }
    }
    public func shutdown() async {
        if state.busy { cancel() }
        await work?.value
        await cancelBrowser()
    }
}
