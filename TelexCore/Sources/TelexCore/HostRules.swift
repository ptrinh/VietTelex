import Foundation

/// User rules keyed by WEBSITE host (Settings → Ứng dụng): "tắt tiếng Việt" or "gạch chân"
/// for one site inside a browser — e.g. a web remote-desktop / terminal page that must get
/// the raw keys. Stored in the same table as the per-app pins, with the host written as
/// `@host` so it can never collide with a bundle id and survives the flat YAML export
/// (`@desktop.example.com: passthrough`).
///
/// Pure (no AX, no defaults) so matching and the "is this text a host or a bundle id?"
/// guess are pinned by tests. The browser's focused-field scan applies the verdict.
public enum HostRules {
    /// Marks a host key in the pin table.
    public static let prefix = "@"

    /// Modes a host rule may carry (AppMode raw values). The field scan can only say
    /// "passthrough" or "marked" for a web area; every other mode is a per-app routing
    /// decision and makes no sense for one site.
    public static let allowedModes: Set<String> = ["passthrough", "marked"]

    public static func isHostKey(_ id: String) -> Bool { id.hasPrefix(prefix) }
    public static func key(forHost host: String) -> String { prefix + host }
    /// The host of a table key (`@host` → `host`); nil when the key is a bundle id.
    public static func host(ofKey id: String) -> String? {
        isHostKey(id) ? String(id.dropFirst(prefix.count)) : nil
    }

    /// Host out of what the user typed or pasted: a bare host, `host:port`, or a whole URL.
    /// Lowercased, no trailing dot. nil when it is not a plausible host (needs a dot or be
    /// "localhost"; letters, digits, "-" and "." only).
    public static func normalize(_ input: String) -> String? {
        var s = input.trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
        if s.hasPrefix(prefix) { s.removeFirst(prefix.count) }
        if let r = s.range(of: "://") { s = String(s[r.upperBound...]) }
        if let i = s.firstIndex(where: { $0 == "/" || $0 == "?" || $0 == "#" }) { s = String(s[..<i]) }
        if let at = s.lastIndex(of: "@") { s = String(s[s.index(after: at)...]) }   // user:pass@host
        if let colon = s.lastIndex(of: ":") { s = String(s[..<colon]) }             // :port
        while s.hasSuffix(".") { s.removeLast() }
        guard !s.isEmpty, s.count <= 253, !s.hasPrefix("."), !s.contains("..") else { return nil }
        guard s.unicodeScalars.allSatisfy({
            ($0.value >= 0x61 && $0.value <= 0x7A) || ($0.value >= 0x30 && $0.value <= 0x39)
                || $0 == "-" || $0 == "."
        }) else { return nil }
        guard s == "localhost" || s.contains(".") else { return nil }
        return s
    }

    /// Common top-level domains. A bundle id ("com.apple.Terminal") STARTS with one of these,
    /// a host ENDS with one.
    static let bundleIDLeads: Set<String> = [
        "com", "org", "net", "io", "dev", "app", "co", "me", "us", "uk", "de", "fr", "jp", "cn",
        "vn", "ai", "edu", "gov", "info", "tv", "eu", "ch", "nl", "se", "ru", "au", "ca", "it",
        "es", "at", "be", "pl", "kr", "in", "br", "xyz", "tech", "sh", "is", "to", "fm", "im",
    ]

    /// Is the text typed into "add a row" a WEBSITE rather than a bundle id? Both are dotted
    /// names, so: a URL (scheme, path or port) or an explicit `@` is a site; an installed
    /// app's id is an app; otherwise it is a site only when it ENDS with a common top-level
    /// domain and does not START with one (or is an IPv4 address / localhost). Anything
    /// unclear stays a bundle id, as before — a site can always be given as a URL.
    public static func looksLikeHost(_ text: String, isInstalledApp: (String) -> Bool) -> Bool {
        let t = text.trimmingCharacters(in: .whitespacesAndNewlines)
        if t.hasPrefix(prefix) { return normalize(t) != nil }
        guard let host = normalize(t) else { return false }
        if t.contains("://") || t.contains("/") || t.contains(":") { return true }
        if isInstalledApp(t) { return false }
        if t != t.lowercased() { return false }            // bundle ids carry capitals, hosts do not
        let labels = host.split(separator: ".").map(String.init)
        guard let lead = labels.first, let last = labels.last else { return false }
        if host == "localhost" { return true }
        if labels.count == 4, labels.allSatisfy({ UInt8($0) != nil }) { return true }   // IPv4
        return bundleIDLeads.contains(last) && !bundleIDLeads.contains(lead)
    }

    /// The rule for `host`: the entry for the host itself or for the closest parent domain
    /// ("example.com" also covers "a.example.com"; the longest match wins). `rules` is the
    /// pin table — keys without the prefix (bundle ids) and modes outside `allowedModes`
    /// are ignored. nil = no rule.
    public static func mode(forHost host: String?, rules: [String: String]) -> String? {
        guard let host = host?.lowercased(), !host.isEmpty, !rules.isEmpty else { return nil }
        var candidate = Substring(host)
        while true {
            if let m = rules[prefix + candidate], allowedModes.contains(m) { return m }
            guard let dot = candidate.firstIndex(of: ".") else { return nil }
            candidate = candidate[candidate.index(after: dot)...]
            if !candidate.contains(".") && candidate != "localhost" { return nil }   // never match a bare TLD
        }
    }
}
