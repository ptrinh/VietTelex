#!/usr/bin/env python3
"""Exercise actual detector cache code with a controlled asynchronous AX boundary.

Requires only macOS Command Line Tools. Native Accessibility scans and diagnostic
output are replaced in the temporary harness; cache/getter/invalidation code is
extracted unchanged from TerminalTap.swift. No live input source is registered.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--source", type=Path, default=ROOT / "App/Sources/TerminalTap.swift")
args = parser.parse_args()
source = args.source.read_text()


def between(start, end):
    return source[source.index(start):source.index(end, source.index(start))]


backoff = between("enum DetectorBackoff {", "/// What IMKit last activated")
secure = between("enum SecureFieldDetector {", "/// Per-FIELD mode resolution")
scan_start = secure.index("    private static func scan() -> Bool {")
scan_end = secure.index("    /// Return / keypad", scan_start)
secure = secure[:scan_start] + """
    private static func scan() -> Bool { boundary(); return verdict }
    static func drain() { scanQueue.sync {} }
""" + secure[scan_end:]
focused = between("enum FocusedFieldDetector {", "    /// Chromium builds")
text_state = between("    private static var cachedTextInput = false", "    private static func scanTextInput()")
focused += text_state + """
    private static func scanTextInput() -> Bool { boundary(); return verdict }
    private static func scan() -> (Bool, Bool, Bool, Bool, Bool, String?) {
        boundary()
        return (verdict, verdict, verdict, verdict, verdict, nil)
    }
    private static func pokeChromiumAX() {}
    private static func roleChain() -> String { "" }
    static func drain() { scanQueue.sync {} }
}
"""
header = """
import AppKit
import ApplicationServices
import Carbon.HIToolbox
import Foundation
let started = DispatchSemaphore(value: 0)
let released = DispatchSemaphore(value: 0)
var verdict = false
func boundary() {
    started.signal()
    precondition(released.wait(timeout: .now() + 5) == .success, "test did not release scan")
}
func awaitScan() {
    precondition(started.wait(timeout: .now() + 5) == .success, "refresh did not start")
}
func check(_ condition: @autoclosure () -> Bool, _ message: String) {
    if !condition() { print("FAIL: " + message); exit(1) }
}
struct AppState {
    static let shared = AppState()
    let debugLogging = false
}
enum DebugLog { static func log(_ value: String) {} }
"""
tests = """
// The AX scan starts for one field; IMKit invalidates while it is outstanding.
// Both directions matter: stale true drops ordinary input; stale false can
// misclassify a password field. Preserve the existing conservative cache policy.
for old in [true, false] {
    SecureFieldDetector._testSetCached(old)
    SecureFieldDetector.invalidate()
    verdict = !old
    _ = SecureFieldDetector.isSecure
    awaitScan()
    SecureFieldDetector.invalidate()
    released.signal()
    SecureFieldDetector.drain()
    check(!SecureFieldDetector._testIsFresh, "old secure scan stamped new focus fresh")
    check(SecureFieldDetector._testCached == old, "old secure scan changed password verdict")
    _ = SecureFieldDetector.isSecure
    awaitScan()
    released.signal()
    SecureFieldDetector.drain()
    check(SecureFieldDetector._testIsFresh, "secure scan gate remained stuck")
    check(SecureFieldDetector._testCached == !old, "current secure verdict was rejected")
}
print("PASS: old secure verdicts rejected in both directions; fresh scans accepted")

FocusedFieldDetector.invalidate()
verdict = true
_ = FocusedFieldDetector.wantsSelection
awaitScan()
FocusedFieldDetector.invalidate()
released.signal()
FocusedFieldDetector.drain()
check(!FocusedFieldDetector._testIsFresh, "old routing scan stamped new focus fresh")
check(!FocusedFieldDetector._testCached && !FocusedFieldDetector.wantsMarkedField
      && !FocusedFieldDetector.wantsPassthroughField
      && !FocusedFieldDetector.wantsEmptyResetField, "old field routing leaked into new field")
_ = FocusedFieldDetector.wantsSelection
awaitScan()
released.signal()
FocusedFieldDetector.drain()
check(FocusedFieldDetector._testIsFresh && FocusedFieldDetector.wantsPassthroughField,
      "current routing scan was rejected or gate remained stuck")
print("PASS: previous field routing rejected; current routing accepted")

FocusedFieldDetector.invalidate()
_ = FocusedFieldDetector.isTextInput
awaitScan()
FocusedFieldDetector.invalidate()
released.signal()
FocusedFieldDetector.drain()
// This read must trigger a fresh scan, rather than return the old field's true.
check(!FocusedFieldDetector.isTextInput, "old text-field verdict leaked into new focus")
awaitScan()
released.signal()
FocusedFieldDetector.drain()
check(FocusedFieldDetector.isTextInput, "current text-field verdict was rejected")
FocusedFieldDetector.invalidate()
verdict = false
check(!FocusedFieldDetector.isTextInput, "fresh old-field cache survived invalidation")
awaitScan()
released.signal()
FocusedFieldDetector.drain()
print("PASS: text-input verdict follows focus invalidation")
"""
with tempfile.TemporaryDirectory(prefix="viettelex-focus-tests-") as directory:
    path = Path(directory)
    (path / "main.swift").write_text(header + backoff + secure + focused + tests)
    subprocess.run(["swiftc", "-D", "DEBUG", str(path / "main.swift"),
                    "-o", str(path / "check")], check=True)
    subprocess.run([str(path / "check")], check=True)
