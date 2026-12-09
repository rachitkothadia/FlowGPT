import Foundation
import Testing
@testable import FlowCore

@Suite struct LiveTextTests {
    @Test func replacesOnlyOwnedSelectionAndRetainsUnicode() throws {
        let original = "Before 🎤 after"
        let location = ("Before " as NSString).length
        var region = try LiveTextRegion(value: original, selection: NSRange(location: location, length: 2))
        try region.replace("नमस्ते", current: original)
        #expect(region.value == "Before नमस्ते after")
        try region.replace("नमस्ते world", current: region.value)
        #expect(region.value == "Before नमस्ते world after")
        #expect(region.range.length == ("नमस्ते world" as NSString).length)
    }
    @Test func stopsWhenUserChangesText() throws {
        var region = try LiveTextRegion(value: "Draft ", selection: NSRange(location: 6, length: 0))
        try region.replace("hello", current: "Draft ")
        #expect(throws: FlowError.targetChanged) { try region.replace("hello world", current: "Draft user edit") }
    }
    @Test func supportsRevisedPartialWithoutDuplication() throws {
        var region = try LiveTextRegion(value: "", selection: NSRange(location: 0, length: 0))
        try region.replace("their", current: "")
        try region.replace("there is", current: region.value)
        try region.replace("There is a test.", current: region.value)
        #expect(region.value == "There is a test.")
    }
    @Test func invalidSelectionIsRejected() {
        #expect(throws: FlowError.targetChanged) { _ = try LiveTextRegion(value: "hi", selection: NSRange(location: 3, length: 0)) }
    }
}
