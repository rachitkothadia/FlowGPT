import Foundation
import Testing
@testable import FlowCore

@Suite @MainActor struct BrowserDeadlineTests {
    @Test func unresolvedPromiseCannotHoldLoaderForever() async {
        var late: CheckedContinuation<String, Never>?
        do {
            _ = try await BrowserDeadline.run(timeout: .milliseconds(20)) {
                await withCheckedContinuation { late = $0 }
            }
            Issue.record("Expected timeout")
        } catch { #expect(error is BrowserBridgeError) }
        late?.resume(returning: "Late browser response")
        await Task.yield()
    }
    @Test func cancellationDoesNotWaitForBrowserPromise() async {
        var late: CheckedContinuation<String, Never>?
        let work = Task { try await BrowserDeadline.run(timeout: .seconds(30)) {
            await withCheckedContinuation { late = $0 }
        } }
        for _ in 0..<50 { if late != nil { break }; await Task.yield() }
        work.cancel()
        do { _ = try await work.value; Issue.record("Expected cancellation") }
        catch { #expect(error is CancellationError) }
        late?.resume(returning: "Ignored")
        await Task.yield()
    }
}
