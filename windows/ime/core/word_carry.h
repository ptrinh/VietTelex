// word_carry.h — (#206) a word in progress carried over a focus change (Excel: the first key
// typed into a selected cell starts a composition in the grid, Excel opens the cell editor
// and moves the focus there; app_policy.h carriesWordAcrossFocus). The TIP keeps the raw keys
// of the word (TypingSession::rawKeys), starts afresh in the new field (resetContext + the
// new field's classification) and replays them here, inside one edit session on the new
// context: the composition shows the whole word again and the next key goes on with it.
// Pure; the TIP calls it, tests replay it against a fake document.
#pragma once
#include <string>

#include "keymap.h"
#include "session.h"

namespace vtx {

// Upper bound on a carried word: the transition happens at the first key or two of a cell.
constexpr size_t kMaxCarriedKeys = 16;

// Feeds `raw` (letters / Telex keys as typed) to `s` as Char keys. True = the word is in
// progress again (composed in `sink`). False = nothing to carry, too long, or a key the
// session no longer takes there (then whatever was replayed stays as the word in progress).
inline bool replayWord(TypingSession& s, const std::u16string& raw, TextSink& sink) {
    if (raw.empty() || raw.size() > kMaxCarriedKeys || s.wordActive()) return false;
    for (char16_t c : raw) {
        KeyInput k;
        k.kind = KeyKind::Char;
        k.ch = c;
        if (!s.wantsKey(k) || !s.handleKey(k, sink)) return false;
    }
    return s.wordActive();
}

}  // namespace vtx
