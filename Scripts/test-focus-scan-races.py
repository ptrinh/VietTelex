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


# Slices are cut at declarations, never at comment text: rewording a comment in
# TerminalTap.swift must not break this check. A slice may end with the doc comment
# of the declaration it stops at; that is harmless.
backoff = between("enum DetectorBackoff {", "enum ClientFocus {")
secure = between("enum SecureFieldDetector {", "enum FocusedFieldDetector {")
scan_start = secure.index("    private static func scan() -> Bool {")
scan_end = secure.index("    static func leavesField(keyCode: Int) -> Bool {", scan_start)
secure = secure[:scan_start] + """
    private static func scan() -> Bool { boundary(); return verdict }
    static func drain() { scanQueue.sync {} }
""" + secure[scan_end:]
focused = between("enum FocusedFieldDetector {", "    private static var pokedPids")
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
/// True when no scan starts within 0.3 s (a scan signals `started` as it begins).
func noScanStarts() -> Bool { started.wait(timeout: .now() + 0.3) == .timedOut }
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
// Reading the helpers: awaitScan() returns once a scan has STARTED (it is then held
// at the AX boundary); released.signal() lets that one scan finish. The verdict
// checks use the _test seams, which never start a scan themselves.

// The AX scan starts for one field; IMKit invalidates while it is outstanding.
// Both directions matter: stale true drops ordinary input; stale false can
// misclassify a password field. Preserve the existing conservative cache policy.
// The dropped scan must hand over to a scan for the field focused NOW, with no
// read in between: the next read would be the first key typed there.
for old in [true, false] {
    SecureFieldDetector._testSetCached(old)
    SecureFieldDetector.invalidate()
    verdict = !old
    _ = SecureFieldDetector.isSecure
    awaitScan()
    SecureFieldDetector.invalidate()
    released.signal()
    awaitScan()                                  // the hand-over scan, nobody read
    check(!SecureFieldDetector._testIsFresh, "old secure scan stamped new focus fresh")
    check(SecureFieldDetector._testCached == old, "old secure scan changed password verdict")
    released.signal()
    SecureFieldDetector.drain()
    check(SecureFieldDetector._testIsFresh, "secure scan for the new focus was not published")
    check(SecureFieldDetector._testCached == !old, "current secure verdict was rejected")
    check(noScanStarts(), "a published secure scan started another one")
}
print("PASS: old secure verdicts rejected in both directions; the new focus is scanned at once")

FocusedFieldDetector.invalidate()
verdict = true
_ = FocusedFieldDetector.wantsSelection
awaitScan()
FocusedFieldDetector.invalidate()
released.signal()
awaitScan()                                      // the hand-over scan, nobody read
check(!FocusedFieldDetector._testIsFresh, "old routing scan stamped new focus fresh")
check(!FocusedFieldDetector._testCached && !FocusedFieldDetector.wantsMarkedField
      && !FocusedFieldDetector.wantsPassthroughField
      && !FocusedFieldDetector.wantsEmptyResetField, "old field routing leaked into new field")
released.signal()
FocusedFieldDetector.drain()
check(FocusedFieldDetector._testIsFresh && FocusedFieldDetector.wantsPassthroughField,
      "current routing scan was rejected or gate remained stuck")
check(noScanStarts(), "a published routing scan started another one")
print("PASS: previous field routing rejected; current routing accepted")

// activateServer: invalidate() then prefetch(). The app-switch observer invalidates
// AGAIN while that scan is out, and once more while its replacement is out. No key
// is typed in between, so nothing reads: the verdict must still arrive by itself,
// or the first word after the switch runs on the default verdict (what prefetch()
// exists to prevent). Several invalidations during one scan cost one extra scan.
FocusedFieldDetector.invalidate()
verdict = true
FocusedFieldDetector.prefetch()
awaitScan()
FocusedFieldDetector.invalidate()
FocusedFieldDetector.invalidate()
released.signal()
awaitScan()                                      // replacement 1, nobody read
check(!FocusedFieldDetector._testIsFresh, "prefetch from before the invalidation was published")
FocusedFieldDetector.invalidate()
released.signal()
awaitScan()                                      // replacement 2, nobody read
check(!FocusedFieldDetector._testIsFresh, "first replacement scan was published after another invalidation")
released.signal()
FocusedFieldDetector.drain()
check(FocusedFieldDetector._testIsFresh && FocusedFieldDetector._testCached,
      "prefetch lost: no verdict for the field in front without a key")
check(noScanStarts(), "the replacement scans did not stop")
print("PASS: a prefetch dropped by a second invalidation is replaced without a read")

FocusedFieldDetector.invalidate()
verdict = true
_ = FocusedFieldDetector.isTextInput
awaitScan()
FocusedFieldDetector.invalidate()
released.signal()
awaitScan()                                      // the hand-over scan, nobody read
check(!FocusedFieldDetector._testTextInputIsFresh && !FocusedFieldDetector._testTextInputCached,
      "old text-field verdict leaked into new focus")
released.signal()
FocusedFieldDetector.drain()
check(FocusedFieldDetector._testTextInputIsFresh && FocusedFieldDetector._testTextInputCached,
      "current text-field verdict was rejected")
FocusedFieldDetector.invalidate()
check(!FocusedFieldDetector._testTextInputCached && !FocusedFieldDetector._testTextInputIsFresh,
      "fresh old-field cache survived invalidation")
check(noScanStarts(), "invalidation alone started a scan")
print("PASS: text-input verdict follows focus invalidation")
"""
with tempfile.TemporaryDirectory(prefix="viettelex-focus-tests-") as directory:
    path = Path(directory)
    (path / "main.swift").write_text(header + backoff + secure + focused + tests)
    subprocess.run(["swiftc", "-D", "DEBUG", str(path / "main.swift"),
                    "-o", str(path / "check")], check=True)
    subprocess.run([str(path / "check")], check=True)
