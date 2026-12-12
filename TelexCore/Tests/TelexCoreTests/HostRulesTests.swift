import XCTest
@testable import TelexCore

/// Website rules in Settings → Ứng dụng (maintainer request 13/12/2026: "tắt tiếng Việt cho
/// một hostname").
final class HostRulesTests: XCTestCase {
    func testNormalize() {
        XCTAssertEqual(HostRules.normalize("desktop.trinh.uk"), "desktop.trinh.uk")
        XCTAssertEqual(HostRules.normalize("  https://Desktop.Trinh.UK/vnc?x=1#a "), "desktop.trinh.uk")
        XCTAssertEqual(HostRules.normalize("http://user:pw@host.example.com:8443/path"), "host.example.com")
        XCTAssertEqual(HostRules.normalize("@example.com"), "example.com")
        XCTAssertEqual(HostRules.normalize("example.com."), "example.com")
        XCTAssertEqual(HostRules.normalize("localhost:3000"), "localhost")
        XCTAssertEqual(HostRules.normalize("192.168.1.10"), "192.168.1.10")
        for bad in ["", "   ", "intranet", "a..b", ".com", "exa mple.com", "tiếngviệt.vn", "a_b.com"] {
            XCTAssertNil(HostRules.normalize(bad), bad)
        }
    }

    func testKeyRoundTrip() {
        let k = HostRules.key(forHost: "desktop.trinh.uk")
        XCTAssertEqual(k, "@desktop.trinh.uk")
        XCTAssertTrue(HostRules.isHostKey(k))
        XCTAssertEqual(HostRules.host(ofKey: k), "desktop.trinh.uk")
        XCTAssertFalse(HostRules.isHostKey("com.apple.Terminal"))
        XCTAssertNil(HostRules.host(ofKey: "com.apple.Terminal"))
        XCTAssertFalse(k.contains(":"), "the flat YAML export splits on the first colon")
    }

    func testHostOrBundleID() {
        let installed: Set<String> = ["notion.id", "com.apple.Terminal"]
        func host(_ t: String) -> Bool { HostRules.looksLikeHost(t) { installed.contains($0) } }
        XCTAssertTrue(host("desktop.trinh.uk"))
        XCTAssertTrue(host("https://github.com/ptrinh"))
        XCTAssertTrue(host("localhost:8080"))
        XCTAssertTrue(host("mail.example.org"))
        XCTAssertTrue(host("github.com"))
        XCTAssertTrue(host("@com.example"), "an explicit @ is always a website")
        XCTAssertFalse(host("com.apple.Terminal"))
        XCTAssertFalse(host("notion.id"), "installed app wins")
        XCTAssertFalse(host("com.microsoft.VSCode"))
        XCTAssertFalse(host("dev.warp.Warp-Stable"))
        XCTAssertFalse(host("org.mozilla.firefox"))
        XCTAssertFalse(host("someapp"), "no dot: not a host")
        XCTAssertFalse(host("test.viettelex.added"), "does not end with a known TLD: stays a bundle id")
        XCTAssertTrue(host("https://test.viettelex.added"), "…unless given as a URL")
        XCTAssertTrue(host("192.168.1.10"))
        XCTAssertTrue(host("localhost"))
        XCTAssertFalse(host("/Applications/Safari.app"))
    }

    func testModeMatchesHostAndSubdomainsLongestWins() {
        let rules = [
            "@trinh.uk": "marked",
            "@desktop.trinh.uk": "passthrough",
            "@example.com": "passthrough",
            "@bad.example.org": "tap",               // not a host mode: ignored
            "desktop.trinh.uk": "marked",            // a bundle-id key: ignored
            "com.apple.Terminal": "tap",
        ]
        XCTAssertEqual(HostRules.mode(forHost: "desktop.trinh.uk", rules: rules), "passthrough")
        XCTAssertEqual(HostRules.mode(forHost: "a.desktop.trinh.uk", rules: rules), "passthrough")
        XCTAssertEqual(HostRules.mode(forHost: "mail.trinh.uk", rules: rules), "marked")
        XCTAssertEqual(HostRules.mode(forHost: "TRINH.UK", rules: rules), "marked")
        XCTAssertEqual(HostRules.mode(forHost: "www.example.com", rules: rules), "passthrough")
        XCTAssertNil(HostRules.mode(forHost: "notexample.com", rules: rules), "suffix must sit on a label boundary")
        XCTAssertNil(HostRules.mode(forHost: "example.com.evil.net", rules: rules))
        XCTAssertNil(HostRules.mode(forHost: "bad.example.org", rules: rules))
        XCTAssertNil(HostRules.mode(forHost: "github.com", rules: rules))
        XCTAssertNil(HostRules.mode(forHost: nil, rules: rules))
        XCTAssertNil(HostRules.mode(forHost: "trinh.uk", rules: [:]))
        // A rule for a bare TLD would swallow every site under it: never matched via a parent.
        XCTAssertNil(HostRules.mode(forHost: "anything.uk", rules: ["@uk": "passthrough"]))
        XCTAssertEqual(HostRules.mode(forHost: "app.localhost", rules: ["@localhost": "passthrough"]), "passthrough")
    }
}
