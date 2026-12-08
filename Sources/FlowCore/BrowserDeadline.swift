import Foundation

/// Does not wait for an uncooperative browser promise after the deadline.
@MainActor public enum BrowserDeadline {
    public static func run<Value: Sendable>(timeout: Duration,
        operation: @escaping @MainActor () async throws -> Value) async throws -> Value {
        let gate = DeadlineGate<Value>()
        try Task.checkCancellation()
        return try await withTaskCancellationHandler {
          try await withCheckedThrowingContinuation { continuation in
            gate.continuation = continuation
            gate.operation = Task { @MainActor in
                do { gate.complete(.success(try await operation())) }
                catch { gate.complete(.failure(error)) }
            }
            gate.timer = Task { @MainActor in
                do { try await Task.sleep(for: timeout) } catch { return }
                gate.complete(.failure(BrowserBridgeError.unavailable("No transcript received in time. Try dictating again.")))
            }
          }
        } onCancel: {
            Task { @MainActor in gate.complete(.failure(CancellationError())) }
        }
    }
}
@MainActor private final class DeadlineGate<Value: Sendable> {
    var continuation: CheckedContinuation<Value, any Error>?
    var operation: Task<Void, Never>?
    var timer: Task<Void, Never>?
    func complete(_ result: Result<Value, any Error>) {
        guard let continuation else { return }
        self.continuation = nil
        operation?.cancel(); timer?.cancel(); operation = nil; timer = nil
        continuation.resume(with: result)
    }
}
