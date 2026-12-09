import Foundation

/// A preview owns only the original selection; unrelated user edits stop delivery.
public struct LiveTextRegion: Sendable {
    public let prefix: String
    public let suffix: String
    public private(set) var text = ""
    public init(value: String, selection: NSRange) throws {
        let value = value as NSString
        guard selection.location >= 0, selection.length >= 0, selection.location <= value.length,
              selection.length <= value.length - selection.location else { throw FlowError.targetChanged }
        prefix = value.substring(to: selection.location)
        suffix = value.substring(from: selection.location + selection.length)
        text = value.substring(with: selection)
    }
    public var value: String { prefix + text + suffix }
    public var range: NSRange { NSRange(location: (prefix as NSString).length, length: (text as NSString).length) }
    public mutating func replace(_ next: String, current: String) throws {
        guard current == value else { throw FlowError.targetChanged }
        text = next
    }
}
@MainActor public protocol BrowserTextDelivery: TextInsertion {
    func preview(_ text: String) async throws -> Bool
    func copyTranscript(_ text: String) throws
}
