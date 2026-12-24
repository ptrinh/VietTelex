// macro_import.h — "Chuyển gõ tắt từ bộ gõ khác": read another input method's gõ tắt
// (macro) file into VietTelex's shortcut table. Portable; unit-tested with fixtures in
// app/tests/fixtures.
//
// Formats, verified against the public source code of the programs that write them:
//   Versioned   Header line
//             <UTF-8 BOM>;DO NOT DELETE THIS LINE*** version=1 ***      (Windows build)
//             DO NOT DELETE THIS LINE*** version=1 ***                  (other builds)
//           read as: after an optional BOM, "***", optional spaces, "version=<n>". Then one
//           macro per line, "key:text" split at the FIRST colon, nothing trimmed (only the
//           line's \n / \r\n). version 1 = UTF-8. A file without that header is version 0,
//           whose lines the writing program decodes as VIQR ("Vie^.t") — not converted
//           here: such lines are imported as they are and the result says so (`viqr`).
//   Compatible  Header ";Compatible <program> Macro Data file for <program>*** version=1 ***"
//           (UTF-8, no BOM), recognised by "Macro Data file"; the first line is ALWAYS
//           skipped; then "key:text" at the first colon, except that a key starting with
//           ':' takes the next field too (":D:smile" -> key ":D", text "smile").
//   Generic everything else: VietTelex/macOS JSON, flat YAML, "key: value" and
//           "key<TAB>value" text (parseShortcutFile + tab-separated lines). Files of
//           closed-source programs whose export format could not be verified from public
//           samples come through here (it accepts the versioned layout's lines).
// Encodings: UTF-8 (with or without BOM), UTF-16LE (with BOM, or without: detected by the
// NUL high bytes of ASCII text, as Notepad's "Unicode" files), UTF-16BE with BOM.
// Keys VietTelex cannot use (empty, whitespace inside, > 64 chars) are skipped and counted.
#pragma once
#include <cstddef>
#include <string>

#include "shortcuts.h"

namespace vtx {

enum class TextEncoding { Utf8, Utf8Bom, Utf16Le, Utf16Be, Unknown };
// Bytes of a file -> UTF-8 (no BOM). False when it is not text in any supported encoding.
bool decodeTextFile(const std::string& bytes, std::string& utf8, TextEncoding* enc = nullptr);

enum class MacroFormat { None, Versioned, Compatible, Generic };
struct MacroImport {
    MacroFormat format = MacroFormat::None;
    TextEncoding encoding = TextEncoding::Unknown;
    StringMap entries;     // UTF-8 key -> text
    size_t skipped = 0;    // lines with a key VietTelex cannot use
    bool viqr = false;     // versioned-format file without the header (old VIQR encoding)
};
// False when nothing usable was found.
bool parseMacroFile(const std::string& bytes, MacroImport& out);

}  // namespace vtx
