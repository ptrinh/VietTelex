// word_carry.h — (#206) a word in progress carried over a focus change (Excel: the first key
// typed into a selected cell starts a composition in the grid, Excel opens the cell editor
// and moves the focus there; app_policy.h carriesWordAcrossFocus). The TIP keeps the raw keys
// of the word (TypingSession::rawKeys), starts afresh in the new field (resetContext + the
// new field's classification) and replays them here, inside one edit session on the new
// context: the composition shows the whole word again and the next key goes on with it.
// Pure; the TIP calls it, tests replay it against a fake document.
#pragma once
#include <string>

#include "app_policy.h"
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

// The carry across the focus changes Excel makes (OnSetFocus -> kMsgCarryWord -> replay).
// 1.3.47 + first #206 build, real machine: the carry never fired. The log line "word
// dropped (1 keys, other window, class EXCEL7 -> EXCEL6)" proves the exe, both classes, a
// word in progress and (composition-only context) a composing word: the one condition left
// was the document — the first build required OnSetFocus to name one. So, through CUAS,
// Excel's move from the grid to the cell editor reaches the TIP first as a focus change to
// NO document (GetFocus() already the editor), the editor's document only later (no word in
// progress any more: nothing logged) — and the first build also cleared a pending carry at
// every focus change. Now: the decision is taken where the word is (document or
// not), a pending carry survives further focus changes that stay in the editor, and it is
// replayed only once a document has the focus (by kMsgCarryWord, or by the next key: see
// keyArrives). A focus change elsewhere ends it.
class WordCarry {
public:
    // OnSetFocus. `toClass` = class of the new focus window; `raw` = TypingSession::rawKeys
    // (read only when `wordActive`). True = a carry is pending (post kMsgCarryWord).
    bool focusChanged(const std::string& exe, const std::u16string& fromClass, const std::u16string& toClass,
                      bool wordActive, bool composing, const std::u16string& raw) {
        if (wordActive) {
            raw_ = carriesWordAcrossFocus(exe, fromClass, toClass, wordActive, composing) && raw.size() <= kMaxCarriedKeys
                       ? raw
                       : std::u16string();
        } else if (!raw_.empty() && !excelCellEditorOpened(exe, u"EXCEL7", toClass)) {
            raw_.clear();  // the focus left the cell editor before the word was composed again
        }
        return !raw_.empty();
    }
    bool pending() const { return !raw_.empty(); }
    // The keys to replay now — only once a document has the focus; without one the carry
    // stays pending (empty result).
    std::u16string take(bool documentFocused) {
        if (!documentFocused) return {};
        std::u16string r;
        r.swap(raw_);
        return r;
    }
    // (third #206 build) A key reached the TIP with the carry still pending. On the real machine
    // the next key always came first: kMsgCarryWord was not handled before it, and the second
    // build cancelled the carry at every key — the first letter was still lost. Now the key
    // itself carries the word: typed in the cell editor (EXCEL6 / EXCEL<) and a key that goes on
    // with a word in progress (a letter, ⌫, Enter / Tab / Esc, arrows) -> true: the TIP claims
    // it and replays the carried keys first, inside that key's own edit session. Anything else
    // (another window, F-keys, a chord...) ends the carry -> false. `focusClass` = class of the
    // focus window at the key (TextService::focusClass_ after the word-start evaluation).
    bool keyArrives(const std::string& exe, const std::u16string& focusClass, KeyKind kind) {
        if (raw_.empty()) return false;
        const bool goesOn = excelCellEditorOpened(exe, u"EXCEL7", focusClass) &&
                            (kind == KeyKind::Char || kind == KeyKind::Backspace || kind == KeyKind::Boundary ||
                             kind == KeyKind::Navigation);
        if (!goesOn) raw_.clear();
        return goesOn;
    }
    void cancel() { raw_.clear(); }

private:
    std::u16string raw_;
};

}  // namespace vtx
