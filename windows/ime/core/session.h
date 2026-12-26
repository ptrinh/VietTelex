// session.h — the TIP's typing state machine, free of TSF/COM so it can be unit-tested
// on any OS against a fake document (tests/fake_document.h).
//
// One TypingSession per TSF document context (the TIP keeps one per ITfContext it
// sees focused; switching contexts resets). The session drives a TextSink that the
// TIP implements inside a synchronous read/write edit session:
//
//   Composition mode (default, spec §4.2): the current word lives in a TSF
//     composition whose display attribute has no underline; every key re-sets the
//     composition text to vtx_composed(); a boundary commits vtx_commit_text().
//   In-place mode (per app): no composition. Engine REPLACE actions become "delete
//     N chars before the caret, insert text", guarded by an exact comparison of the
//     N chars against what the session believes it put there. Plain appends are left
//     to the app (key not eaten) — cheapest, and the app's own autocomplete sees a
//     real keystroke.
//
// Every edit is verified; on any mismatch the session resets and lets the key through
// literally, so the worst case is "one word without accents", never garbage.
#pragma once
#include <cstdint>
#include <map>
#include <string>

#include "keymap.h"
#include "retro_english.h"

struct vtx_engine;

namespace vtx {

enum class OutputMode : uint8_t { Composition, InPlace };

// What an app's own window shows right before its caret (TextSink::appTextEndsWith).
enum class AppView : uint8_t { Unknown, Shows, Lacks };

// A classic Edit / RichEdit read with its own messages (the TIP: EM_GETSEL, EM_LINEFROMCHAR,
// EM_LINEINDEX, EM_GETLINE): `line` = the caret's line as EM_GETLINE copied it, `col` = the
// caret's offset from that line's start. Does `tail` end right at the caret? Unknown when
// the copy stops short of the caret, or the tail would start on an earlier line (a soft
// wrap in word-wrap mode moves a word to the next line: not proof of anything).
inline AppView editLineEndsWith(const std::u16string& line, size_t col, const std::u16string& tail) {
    if (tail.empty() || col > line.size() || col < tail.size()) return AppView::Unknown;
    return line.compare(col - tail.size(), tail.size(), tail) == 0 ? AppView::Shows : AppView::Lacks;
}

class TextSink {
public:
    virtual ~TextSink() = default;
    // Up to `max` UTF-16 units immediately before the insertion point, EXCLUDING any
    // active composition (in composition mode: the text before the composition).
    virtual std::u16string textBeforeCaret(int max) = 0;
    // First UTF-16 unit after the insertion point (after the composition), 0 if none.
    virtual char16_t charAfterCaret() = 0;
    // True when the selection is a non-empty range (typing replaces it).
    virtual bool hasSelection() = 0;
    // Delete expect.size() units before the caret iff they equal `expect`, then insert
    // `insert` there; caret ends after the insert. False = nothing changed.
    virtual bool replaceBeforeCaret(const std::u16string& expect, const std::u16string& insert) = 0;
    virtual bool compositionActive() = 0;
    // Start (if none is active) or update the composition so it shows `text`. When
    // starting, the `absorb` units before the caret are pulled into the composition
    // (re-edit / re-open). Caret ends at the composition end. `misspelled`: draw the
    // composition with the red-squiggle attribute instead of the plain one (opt-in
    // "Gạch đỏ âm tiết sai chính tả khi gõ"; always false when that setting is off).
    virtual bool setComposition(const std::u16string& text, int absorb, bool misspelled) = 0;
    // Set the composition text to `finalText` and end it (no-op without composition).
    virtual void endComposition(const std::u16string& finalText) = 0;
    // End the composition leaving whatever text it holds (orphaned composition).
    virtual void endCompositionAsIs() = 0;
    // In-place needs to read the text before the caret. False = this control cannot
    // (no selection / GetText fails): the session types this context in composition.
    virtual bool canReadContext() { return true; }
    // A sink that types blind (the hook: SendInput, nothing can be read back). The session
    // then trusts its own tracking: no stale checks, no verification fallbacks.
    virtual bool blind() { return false; }
    // A blind sink that shows, for this one key, the text around the caret as the TIP last
    // saw it (the hook in a Chromium address bar, screen_view.h, #207): textBeforeCaret /
    // charAfterCaret / hasSelection answer from that view, and a word start may re-edit the
    // word before the caret from it (tryReEdit) even though the hook's own session has
    // "Sửa dấu từ đã gõ" off (it cannot read anything else back).
    virtual bool reEditContext() { return false; }
    // The text the store now holds in our active composition. False = unknown (no
    // composition, or the sink cannot read it); the session then assumes it shows.
    virtual bool compositionText(std::u16string& out) {
        (void)out;
        return false;
    }
    // Read AROUND the text store: does the app's own window (a classic Edit / RichEdit:
    // EM_GETSEL + EM_GETLINE) show `tail` right before its caret? Shows / Lacks, or Unknown
    // (no such window, a selection, cannot tell). Asked only when the store's view went
    // stale: tells a store that misreads the field (the keys did reach the app) from an app
    // that dropped them (#134).
    virtual AppView appTextEndsWith(const std::u16string& tail) {
        (void)tail;
        return AppView::Unknown;
    }
};

struct SessionOptions {
    uint32_t engineFlags = 0;
    bool autoRestore = true;
    bool reEditWord = true;
    // "Gạch đỏ âm tiết sai chính tả khi gõ" (default OFF): composition mode only. OFF =
    // no validation call at all.
    bool underlineMisspelled = false;
    // "Tự sửa từ phía trước" switch OFF while VTX_RETRO_ENGLISH is on (contextualEnglish):
    // a verified correction is offered (retroOffer()) instead of applied.
    bool retroOffer = false;
    const std::map<std::u16string, std::u16string>* shortcuts = nullptr;  // not owned
    void (*log)(const char*) = nullptr;  // debug log (never typed text)
    // Debug logging is on (settings.debugLogging): decisions that cost a document read to
    // explain are logged only then.
    bool verboseLog = false;
    // "Bảng mã: TCVN3 (ABC)" (tcvn3.h, Windows only): the session puts a Tcvn3Sink in front of
    // every sink it is given — Vietnamese letters leave as their TCVN3 code, text read back is
    // decoded — and holds engine text folded (a toned capital as its lowercase letter, the
    // one code both have). Off = one bool test per key.
    bool tcvn3 = false;
};

class TypingSession {
public:
    TypingSession();
    ~TypingSession();
    TypingSession(const TypingSession&) = delete;
    TypingSession& operator=(const TypingSession&) = delete;

    bool ok() const { return engine_ != nullptr; }

    void configure(const SessionOptions& o);
    OutputMode outputMode() const { return mode_; }
    // Caller must flush() first when a word may be in progress.
    void setOutputMode(OutputMode m);

    // ITfKeyEventSink::OnTestKeyDown. May say true for a key handleKey() later lets
    // through; must never say false for a key handleKey() needs.
    bool wantsKey(const KeyInput& k) const;
    // ITfKeyEventSink::OnKeyDown. Returns "eaten". A key that is not eaten reaches the
    // app normally AFTER the edits made here (commit-then-pass-through).
    bool handleKey(const KeyInput& k, TextSink& sink);

    // Commit the word in progress (auto-restore, no shortcut): VN->EN toggle, focus
    // leaving, mode change.
    void flush(TextSink& sink);
    // Caret/selection moved by something other than us, or the app terminated the
    // composition: forget the word, touch nothing.
    void reset();
    // The same, and the word before the caret is unknown too (a click seen by the hook).
    void caretMoved();
    // New field / app: also forget the cross-word English context.
    void resetContext();

    bool wordActive() const;
    const std::u16string& shown() const { return shown_; }
    // The word in progress as the FIELD holds it: shown() in the output encoding (TCVN3: one
    // code per letter, same length). What a caller compares with text it reads itself.
    std::u16string shownOnScreen() const;
    // Word prediction (caret hints): raw keys of the word in progress ("dduw" for "đư"),
    // and whether the engine took the previous word as English (macOS previousWordEnglish).
    std::u16string rawKeys() const;
    bool previousWordEnglish() const;
    // In-place fell back to composition for this context (unreadable / verification
    // failed); cleared by resetContext() (new field or app).
    bool contextFellBack() const { return contextFallback_; }
    // The focused context cannot be read (console / transitory document): compose, and
    // never reach back into text before the caret (re-edit, ⌫ re-open). Set by the TIP
    // after each focus change; cleared by resetContext().
    void setCompositionOnlyContext(bool on);
    bool compositionOnlyContext() const { return compositionOnly_; }
    // In-place is unsafe in this field although its text reads fine: compose (re-edit and
    // ⌫ re-open stay on). Set by the TIP for a Chromium omnibox (app_policy.h
    // fieldPrefersComposition), or by the session itself when the app dropped the deletion
    // half of a replace (verifyScreen). Unlike contextFellBack() it never asks for the
    // hook: Direct's backspace-retype races the omnibox autocomplete (macOS 1.4.14). (#173:
    // the TIP first hands the address bar to the hook itself, which then types replaces with
    // the U+202F sequence; this flag is the address bar's fallback.)
    // Cleared by resetContext().
    void setPreferComposition(bool on);
    bool prefersComposition() const { return preferComposition_; }
    // In place here but for a composition PREFERENCE (setPreferComposition, a web store of
    // this app that lagged — setAsyncStore): the field itself is readable and the user's
    // mode is in place. A Chromium address bar is offered to the hook on this, not on
    // outputMode() (1.3.31, #173: after one lagging web field the address bar composed,
    // underlined, until the browser was restarted).
    bool inPlaceButForPreference() const {
        return mode_ == OutputMode::InPlace && !contextFallback_ && !compositionOnly_;
    }
    // The store mirrors the app ASYNCHRONOUSLY (Chromium's TSFTextStore: Chrome, Edge,
    // Electron, WebView2 — the transitory contexts classifyContext keeps Normal): what it
    // shows can be renderer round trips behind the page, while an in-place edit lands at
    // the page's caret. In such a store a stale view never seeds an edit (the key goes
    // through as typed and the field composes), failures never hand the field to the hook
    // (fallBack -> preferComposition), and re-edit (seeded from the view) is off. Set by
    // the TIP at each word start; cleared by resetContext().
    //   Once such a store has failed an in-place edit (lag, unverifiable text), every
    //   async field the session sees later — after any number of focus changes — composes
    //   from its first letter (#139: Canva in Brave, "OOngs" -> "OOngs"/"Ôngs": the web
    //   editor re-focuses its input often, and each new field paid one unaccented word
    //   before it fell back again). One TIP instance serves one UI thread of one app, so
    //   the latch is per app; resetContext() keeps it.
    void setAsyncStore(bool on);
    bool asyncStore() const { return asyncStore_; }
    bool asyncStoreLagged() const { return asyncLagged_; }
    //   Remembered across runs (2026-12, Edge: "vieetj" typed fast as the first word after
    //   each browser launch came out "viêtj" / "vieetj"): the in-process latch cost one word
    //   per process, i.e. per browser launch. The TIP counts a strike per app identity
    //   (HKCU\Software\VietTelex\WebStoreLag\<exe>) when takeAsyncLagNews() reports it; once
    //   the app is remembered (lag_memory.h: 3 strikes, for 30 days — #225: one detection
    //   used to be enough, for ever) a later run calls restoreAsyncLag() before the first
    //   word: async fields compose from their first letter, exactly as after the in-process
    //   latch. Sync stores of the same app are unaffected (setAsyncStore(false) never
    //   prefers composition).
    void restoreAsyncLag();
    // True once after THIS session latched on real lag evidence (a stale view or an edit
    // that did not verify in an async store) — not after restoreAsyncLag(), not for an
    // unreadable context.
    bool takeAsyncLagNews() {
        const bool r = asyncLagNews_;
        asyncLagNews_ = false;
        return r;
    }
    // #207 (Edge / Vivaldi): a focus change drops the word in progress (resetContext), so
    // after switching to another window and back the only way to go on with the word on
    // screen is re-edit — which is off in an async store, so "viet", Alt+Tab, back, "j"
    // gave "vietj" (Notepad, a sync store: "việt"). Re-edit is off there because keys still
    // in flight may be missing from the store's view; right after a focus change that came
    // long after the last key (asyncStoreSettled), nothing is in flight. The TIP calls this
    // in OnSetFocus, after resetContext(): `settled` lets the FIRST key of this focus reach
    // back into the word before the caret even in an async store. Any key (handled or let
    // through) ends it; resetContext() clears it (Việt/Anh toggle, game resume: keys the
    // session never saw may be in flight).
    void setSettledAfterFocus(bool settled) { focusSettled_ = settled; }
    bool settledAfterFocus() const { return focusSettled_; }
    // #207 reopened (1.3.47: "after coming back, a word can only be edited while the caret
    // stays where it was; once the caret moves, no word can be edited any more"): the same
    // verdict per KEY, not only per focus. The TIP calls this at a key's first offer, before
    // the session hears of it, with asyncStoreSettled() on the age of the previous key: no
    // key for that long = nothing in flight, the async store shows the page. That key
    //   * may reach back into the word before the caret (re-edit) — a click or arrows away
    //     from the last word, a pause, a tone key;
    //   * finding the word in progress no longer before the caret means the caret moved (a
    //     click while the word was open) or the page changed it: the word is dropped and the
    //     key starts afresh. Before, that read as store lag: the key went through as typed
    //     and the app was latched to composition (and remembered so, takeAsyncLagNews).
    // Ended like the focus verdict by the key itself (handleKey / noteKeyPassedBy).
    void setKeyAfterPause(bool settled) { focusSettled_ = settled; }
    // (#225, 2026-12) A mouse button was pressed or released since the previous key (the TIP:
    // PointerWatch below, at a key's first offer). In an async store a word in progress that
    // is no longer before the caret at such a key was LEFT by that click (a click or a
    // touchpad tap while the word was open) — the user moved the caret, the store does not
    // lag: the word is dropped and the key starts afresh, with no latch and nothing
    // remembered. Before, a key less than kAsyncSettleMs after the previous one read it as
    // store lag (tone key, click, key 326 ms later: the app composed from then on, and was
    // remembered so). Unlike a key after a pause it does not re-edit: keys may be in flight.
    // Ended by the key itself, like setKeyAfterPause().
    void setKeyAfterPointer(bool pressed) { pointerSeen_ = pressed; }
    // The host DROPS a key the TIP claimed (OnTestKeyDown) and then let through: an IMM32
    // app reached through CUAS (WinForms — MISA SME, #134; the TIP sets it for CUAS-emulated
    // contexts), where a claimed key has already become VK_PROCESSKEY. Set by the session
    // itself when in-place finds the field shows none of the letters it let through (they
    // never arrived): those letters are composed instead of lost. In such a field the
    // session eats what it can — a printable boundary goes out WITH the committed word
    // (one result string, "word␣"), ⌫ never re-opens (nothing readable) — and the TIP
    // retypes any other claimed key it did not eat (keymap.h passedKeyRetype). Cleared by
    // resetContext().
    void setHostDropsPassedKeys(bool on);
    bool hostDropsPassedKeys() const { return dropsPassedKeys_; }
    // The key just handled was claimed, is not eaten and may never reach the app: the TIP types
    // it again (retypeClaimedKey). Every such key in a host known to drop them; in a host not
    // yet known (hostUnproven) only Enter / Tab / navigation / a chord ending a word that had
    // no letter let through ("w" -> ư, then Enter): nothing on screen could tell.
    bool passedKeyMayBeLost() const { return dropsPassedKeys_ || keyUnsure_; }
    // The opposite case: a key the TIP claims (OnTestKeyDown) and then lets through still
    // reaches the app here (a TSF-native store — app_policy.h passedKeysReachApp). If such a
    // store keeps showing none of the letters let through, it is not the focused element's
    // text: the element is no text field at all (a WPF file list with type-to-filter — the
    // app takes the keys as text input, its default TSF store stays empty). Composing there
    // types into nothing: every key would be eaten and lost. Set by the TIP at each word
    // start; the evidence is kept until resetContext().
    void setPassedKeysReachApp(bool on) { passedKeysReachApp_ = on; }
    // Latched after that evidence (two words in a row, so one late store update in a real
    // field never trips it): every key passes through untouched, nothing is claimed, until
    // resetContext() (new field / app). The TIP may hand the field to the hook (Direct).
    bool notTextField() const { return notTextField_; }
    // Latch notTextField now, without the two-word evidence: the TIP knows from the context
    // alone that the element has no text (app_policy.h wpfDefaultStore — WPF's default store
    // behind a list). Called at a word start; ends any word. Kept until resetContext().
    void markNotTextField() {
        reset();
        notTextField_ = true;
        dropsPassedKeys_ = false;  // keys are not claimed at all: nothing to retype
    }
    // A WPF element's own store (app_policy.h wpfOwnsClaimedKeys): the TIP composes there
    // from the first key and never lets a claimed key through. In case the element is no
    // text field after all (WPF's empty default store), every composition start is read
    // back: a store that holds none of it latches notTextField at once — that key, no
    // longer claimed for retyping, goes to the app as typed. Kept until resetContext().
    void setCompositionMustShow(bool on) { compositionMustShow_ = on; }
    // The store does not show the letters let through, but the app's own window does
    // (TextSink::appTextEndsWith — Win10 Notepad's Edit with text in it, 2026-11 report:
    // its transitory-extension parent reads nothing before the caret, and a composition
    // there shows nowhere). The keys reach the app: the word in progress goes on AS TYPED
    // (passingWord) and the TIP stops using that store for this focus (asks the hook,
    // else composes in the keystroke context). Latched until resetContext().
    bool storeMisreads() const { return storeMisreads_; }
    // The word in progress passes to the app as typed (after storeMisreads): its word keys
    // are not claimed, until a key that is not part of a word. Cleared by resetContext().
    bool passingWord() const { return passingWord_; }
    // In-place word in progress, something changed the field (OnEndEdit): keep the word
    // only if the text before the caret still ends with it. Recognises the "deletion
    // dropped" signature (screen = word before the replace + inserted text) and switches
    // this field to composition (setPreferComposition).
    void verifyScreen(TextSink& sink);
    // Tự kiểm sau mỗi lần sửa tại chỗ (2026-11, ô tìm kiếm Navigation của Word: "đầu mối" ->
    // "đàu môi"): kho đồng bộ đọc ra đúng chữ TRƯỚC lần thay cuối của mình (cộng các chữ để
    // app tự chèn sau đó) — app đã bỏ / đặt lại lần thay (search-as-you-type tự đặt lại chữ).
    // Từ đang gõ được lấy lại vào một composition (đủ dấu), ô này chuyển composition, và
    // takeFieldUnreliable() báo cho TIP nhớ loại control đó trong phiên (cũng cho chữ ký
    // "bỏ phần xoá" ở trên). Kho bất đồng bộ (Chromium) không bao giờ báo: ở đó đọc trễ là
    // chuyện thường, đã có đường riêng (setAsyncStore).
    bool takeFieldUnreliable() {
        const bool r = fieldUnreliable_;
        fieldUnreliable_ = false;
        return r;
    }
    OutputMode wordMode() const { return wordMode_; }
    // The word the LAST handleKey committed at a printable boundary: its raw keys and the
    // text left on screen (auto-restore applied). Empty after any other key, after a
    // shortcut expansion or when nothing was committed (caret hints: typo gate).
    const std::u16string& lastCommitRaw() const { return lastRaw_; }
    const std::u16string& lastCommitText() const { return lastText_; }
    // "Học từ bạn gõ": the word the LAST handleKey composed and committed at a printable
    // boundary OR Enter / Tab / Esc (text on screen, auto-restore applied); empty otherwise
    // (shortcut expansion, chords, navigation, nothing composed).
    const std::u16string& lastCommitWord() const { return lastWord_; }
    // "Tự sửa từ phía trước" (VTX_RETRO_ENGLISH in engineFlags; core/retro_english.h): the
    // number of words the LAST handleKey rewrote (0 = none), and whether ⌫ next reverts it.
    int lastRetroWords() const { return lastRetroWords_; }
    bool retroUndoArmed() const { return retroUndo_.armed(); }
    // ⌫ right after a boundary restore-to-English ("hí" -> "his", "NÁ" -> "NAS") puts the
    // Vietnamese back (engine vtx_take_restore_undo, armed for exactly one key, verified
    // against the text before the caret). Count of such undos this session (diagnostics).
    bool restoreUndoArmed() const { return retroUndo_.armed() && retroUndo_.restore; }
    int restoreUndoCount() const { return restoreUndos_; }
    // Offer mode (SessionOptions::retroOffer): the correction the LAST handleKey verified and
    // did not apply, for the caret hint (empty = none). The TIP shows it once the app has
    // typed the boundary key and applies it on Tab (caret_hints.h Kind::Retro).
    const retro::Offer& retroOffer() const { return retroOffer_; }
    // A key wantsKey() declined (the TIP lets it through without an edit session): with the
    // retro flag on, the engine still has to hear about it — a boundary character keeps or
    // ends the English phrase, anything else ends it. One engine call, no document access.
    void noteKeyPassedBy(const KeyInput& k);
    // ⌫ re-open for a BLIND sink (the hook, which cannot read the text back): the caller's own
    // record says this ⌫ deletes the only character left after a word this session committed
    // in place from the keys `raw` as `text` (app/core/hook_reopen.h decides when). Puts the
    // word back in the engine so the next keys edit it; sends nothing (the ⌫ itself goes to
    // the app). False = no word in progress is possible here, or replaying `raw` does not
    // give `text` back exactly (English restore, other context): nothing changed.
    bool reopenCommitted(const char16_t* raw, int rawLen, const char16_t* text, int textLen);

    // The decision behind "a letter let through never reached the field", pure. `startCtx` =
    // the (up to `ctxMax`) units before the caret when the word started, `shown` = the word,
    // whose LAST letter was let through, `read` = up to ctxMax + shown.size() - 1 units
    // before the caret now, `app` = what the app's own window shows (asked only when the
    // store shows nothing). True = that letter never arrived.
    static bool lastLetterLost(const std::u16string& startCtx, const std::u16string& read,
                               const std::u16string& shown, size_t ctxMax, AppView app);

private:
    // handleKey / verifyScreen behind the encoding edge (SessionOptions::tcvn3).
    bool handleKeyOn(const KeyInput& k, TextSink& sink);
    void verifyScreenOn(TextSink& sink);
    bool isWordKey(char32_t c) const;
    // Numpad digits are never VNI marks (as in common VNI input methods): they end the word like punctuation (#124).
    bool isWordKey(const KeyInput& k) const { return !k.numpad && isWordKey(k.ch); }
    bool handleWordKey(char32_t c, TextSink& sink);
    bool handleBackspace(TextSink& sink);
    // kind: Char (printable boundary), Boundary (Enter/Tab/Esc), Navigation/Chord.
    bool commitWord(TextSink& sink, KeyKind kind, char32_t ch = 0);
    bool commitWordInner(TextSink& sink, KeyKind kind, char32_t ch);
    // Retro English: on with the engine flag (Settings: contextualEnglish + the switch).
    bool retroOn() const;
    retro::Field retroField(TextSink& sink) const;
    // After every boundary: take + apply the engine's correction, then report the boundary
    // character (the app inserts it after this key: it is not on screen yet).
    void finishRetro(TextSink& sink, KeyKind kind, char32_t ch);
    bool tryRetroUndo(const retro::Undo& u, TextSink& sink);
    // After every commit: arm the one-key ⌫ undo with the engine's restore-undo record.
    void armRestoreUndo(char16_t boundary);
    bool tryReEdit(char32_t c, TextSink& sink);
    bool tryReopen(TextSink& sink);
    void swapEngine(vtx_engine* e);
    void clearWord();                     // reset() without the engine
    void checkContextWord(TextSink& sink);
    std::u16string composed() const;
    // Red-underline decision for the word in `e` (the live engine or a re-edit clone).
    bool misspelled(const vtx_engine* e) const;

    vtx_engine* engine_ = nullptr;
    OutputMode mode_ = OutputMode::InPlace;       // app default since 1.0.9
    OutputMode wordMode_ = OutputMode::InPlace;   // mode of the word in progress
    bool contextFallback_ = false;
    bool compositionOnly_ = false;
    bool preferComposition_ = false;
    bool asyncStore_ = false;
    bool asyncLagged_ = false;      // see setAsyncStore(): survives resetContext()
    bool asyncLagNews_ = false;     // see takeAsyncLagNews()
    bool dropsPassedKeys_ = false;  // see hostDropsPassedKeys()
    // After an in-place replace: what the screen shows if the app inserted our text but
    // dropped the deletion (Chromium omnibox, 2026-10 field report "theêz"). Empty = none.
    std::u16string droppedSig_;
    // After an in-place edit: what the screen shows if the app UNDID it (the word as it was
    // before our last replace, plus the letters let through since). Empty = none / not
    // tracked. See takeFieldUnreliable().
    std::u16string undoneSig_;
    bool fieldUnreliable_ = false;  // see takeFieldUnreliable()
    // OnEndEdit saw the field half-way through re-setting its own text (emptied, all
    // selected, or only part of the word back — 1.3.19 Word Navigation search box through
    // TSF: an app's "set text" arrives as several edits; sync stores). Not proof of a change
    // of the word: the decision waits for the next key / the next OnEndEdit / the commit,
    // which see the finished text (undone -> re-take the word; anything else -> drop it).
    bool rewritePending_ = false;
    // Sync store: `before` looks like the field mid-way through re-setting its text.
    bool screenMidRewrite(const std::u16string& before, TextSink& sink) const;
    // Sync store, screen = undoneSig_ (not the word): the app undid our last replace.
    bool screenShowsUndone(const std::u16string& before) const;
    // Logs once per field, moves it to composition, raises takeFieldUnreliable().
    void noteUndone();
    size_t staleReadLen() const;
    OutputMode effectiveMode() const {
        return (contextFallback_ || compositionOnly_ || preferComposition_) ? OutputMode::Composition : mode_;
    }
    // True when `before` (text before the caret) is NOT the word on screen; detects the
    // dropped-deletion signature on the way (-> setPreferComposition).
    bool screenStale(const std::u16string& before);
    void noteReplace(const std::u16string& oldShown, const std::u16string& expect, const std::u16string& insert);
    bool mayReadBack() const { return opt_.reEditWord && !compositionOnly_ && !dropsPassedKeys_; }
    // Re-edit seeds a word from the text before the caret; an async store may show it
    // without the keys still in flight (model of the 2026-10 report: "tuwf" -> "tuưf") —
    // except at a key with nothing in flight: the first of a focus that began long after the
    // last key, or any key long after the previous one (#207).
    bool mayReEdit() const { return mayReadBack() && (!asyncStore_ || settledKey_); }
    bool focusSettled_ = false;  // see setSettledAfterFocus() / setKeyAfterPause()
    bool settledKey_ = false;    // the key handleKey is processing came with nothing in flight
    bool pointerSeen_ = false;   // see setKeyAfterPointer()
    bool pointerKey_ = false;    // the key handleKey is processing came after a mouse press
    // `lag`: an async store's failure is evidence of lag (stale view, edit that did not
    // verify) — the latch is then also worth remembering across runs (takeAsyncLagNews).
    void fallBack(const char* why, bool lag = true);
    // Debug log of a decision that drops / cannot continue a word (lengths, never text).
    void note(const char* msg) const;
    std::string staleNote(const char* what, size_t readLen) const;
    SessionOptions opt_;
    std::u16string shown_;     // what the current word looks like on screen
    bool overflow_ = false;    // engine overflowed: rest of the word passes through raw
    bool reopenArmed_ = false; // last event was a printable boundary after a commit
    // #227 (async stores only — a sync store's re-edit reads the field itself and needs none
    // of this): "thaay" ␣ s ⌫ ⌫ s in a Chromium field gave "thâys", because the tone key came
    // within kAsyncSettleMs of the ⌫ and re-edit is off for a key with others in flight. The
    // session's own keystream can vouch for where the caret is: after the ONE printable
    // boundary that committed word W, a stray word was typed through the session and deleted
    // again character by character (the ⌫ that removed its last character left no word), and
    // the next ⌫ — the app's own — deleted the boundary. The key after that may then re-edit
    // even unsettled, but ONLY when the word the store shows before the caret is exactly W
    // (tryReEdit): a view that lags (still shows the boundary or a stray letter) or a page
    // that changed W fails that and the key is the plain letter it was before.
    //   `stray_` is taken and cleared at the top of every key the session hears (handleKey /
    // noteKeyPassedBy, modifiers aside) and by reset(); only the continuing steps write it
    // back, so a chord, navigation, Enter / Tab / Esc, a second boundary, a dropped word, a
    // focus change (resetContext) or a mode change all end it. At most kMaxStrayKeys keys.
    enum class Stray : uint8_t { Idle, Boundary, Typing, Deleting, Ready, AtWord };
    static constexpr int kMaxStrayKeys = 8;
    Stray stray_ = Stray::Idle;
    uint8_t strayKeys_ = 0;
    std::u16string strayWord_;   // W, as left on screen by the commit
    bool strayVouches_ = false;  // this key: the keystream says the caret is right after W
    bool reEdited_ = false;      // this key re-edited a word (tryReEdit succeeded)
    uint32_t resets_ = 0;        // reset() calls: a word dropped inside a key ends the count
    // Enter / Tab / Esc commit: vtx_forget_last_commit waits until finishRetro has taken the
    // commit's retro edit (a flip-back is applied before the key goes through).
    bool forgetAfterRetro_ = false;
    std::u16string lastRaw_, lastText_;  // see lastCommitRaw()
    std::u16string lastWord_;            // see lastCommitWord()
    std::u16string contextWord_;         // last committed word, as on screen: see checkContextWord()
    retro::Undo retroUndo_;              // armed for exactly one key after a rewrite
    int lastRetroWords_ = 0;
    int restoreUndos_ = 0;               // see restoreUndoCount()
    retro::Offer retroOffer_;            // see retroOffer()
    bool passedKeysReachApp_ = false;    // see setPassedKeysReachApp()
    bool notTextField_ = false;          // see notTextField()
    bool compositionMustShow_ = false;   // see setCompositionMustShow()
    int emptyStoreHits_ = 0;             // words whose letters the store never showed
    static constexpr int kWordStartCtx = 8;
    std::u16string wordStartCtx_;        // text before the caret when this word started (IMM-host check)
    // A host not yet known to keep or drop the keys the TIP claims and lets through (an IMM32
    // app through CUAS, a classic Edit: passedKeysReachApp_ false), in place, sync store.
    // Until a letter let through is SEEN on screen (passProven_) the session
    //   * reads the text before the caret at each word start (wordStartCtx_),
    //   * checks the word's FIRST letter let through at the next key — a word key
    //     (handleWordKey) or the key ending the word (rescueLostLetter, 2.0.1: classic Notepad
    //     after a Việt/Anh switch, "[V] đi" -> "[ đi": "V" lost, and "]" — claimed because a
    //     word was open, let through — lost with it; every one-letter word went that way until
    //     a longer one proved the host). Not there = the host drops such keys: the word is
    //     composed (letters before it, typed through the store, are pulled in) and the host
    //     latched (setHostDropsPassedKeys);
    //   * inserts the printable key ending a word that had NO letter let through ("w" -> ư)
    //     through the store itself (commitWordInner); any other key ending such a word is
    //     typed again by the TIP (passedKeyMayBeLost).
    // rescueLostLetter is called by handleKey only, never by flush() (the focus may already
    // be elsewhere). No cost anywhere else: async stores, TSF-native stores, composing fields.
    bool hostUnproven(TextSink& sink) const;
    bool firstPassedLetterLost(TextSink& sink);
    void rescueLostLetter(TextSink& sink);
    bool passProven_ = false;   // a letter let through was seen on screen; until resetContext()
    uint8_t passed_ = 0;        // letters of this word let through (0, 1, 2 = more)
    bool lastPassed_ = false;   // the word's last key was a letter let through
    bool keyUnsure_ = false;    // see passedKeyMayBeLost(); of the last key handled
    bool storeMisreads_ = false;         // see storeMisreads()
    bool passingWord_ = false;           // see passingWord()
    // Gõ tắt with symbol / digit keys ("=>", "<>", "->": shortcuts.h findTokenShortcut).
    // The run of non-whitespace text this session saw typed right before the caret since the
    // last whitespace: committed words and the boundary characters it handled or let through
    // — not the word in progress (shown_). `tokenAnchored_`: the run starts right after a
    // whitespace the session saw (all a blind sink can go by; a readable one re-reads).
    std::u16string tokenRun_;
    bool tokenAnchored_ = false;
    void runAppend(char32_t c);
    void runAppendText(const std::u16string& t);
    void runBreak() {
        tokenRun_.clear();
        tokenAnchored_ = false;
    }
    // The run alone is a token key (decides whether a space / Enter / Tab is claimed).
    bool tokenCandidate() const;
    // At a whitespace boundary: run + word in progress is a token key, verified on screen ->
    // replaced by its expansion (the boundary key itself still goes to the app).
    bool tryTokenShortcut(TextSink& sink);
};

// #207: an async store (Chromium) shows the page again once no key has gone to it for this
// long; a focus change that comes later than this after the last key the TIP saw may let the
// next key re-edit (TypingSession::setSettledAfterFocus). A window switch takes longer; a web
// editor re-focusing its own input while the user types (#139) does not.
constexpr uint64_t kAsyncSettleMs = 500;
// `lastKeyMs` = 0: no key seen yet in this thread (nothing can be in flight).
inline bool asyncStoreSettled(uint64_t nowMs, uint64_t lastKeyMs) {
    return lastKeyMs == 0 || (nowMs >= lastKeyMs && nowMs - lastKeyMs >= kAsyncSettleMs);
}

// #207 on 1.3.48 (Vivaldi): "go tieng viet", ← ← ← ← ← to "tieng|", then "e" "s" stayed
// "tienges"-like instead of "tiếng". Every key — the arrows too — restarted the 500 ms
// "nothing in flight" clock, so a letter typed right after the arrows was never settled and
// could not reach back into the word. A caret-only key (arrows, Home / End, PgUp / PgDn,
// Ctrl+ them; not Alt / Win: Alt+← is the browser's Back) puts no TEXT in flight; what may
// still be in flight after it is only the caret move. So the verdict for a key is:
//   * the last key that may change text (a letter, ⌫, Delete, Enter, a chord, a key we
//     injected...) is at least kAsyncSettleMs old, and
//   * no caret-only key came after it, or the last one is kAsyncSettleMs old, or the store
//     has REPORTED a selection change since the last one (OnEndEdit, selection changed —
//     not our own edit) and it is at least kAsyncNavSettleMs old: the move reached the
//     store. (A report of an earlier arrow of the same burst could arrive after the last
//     one; the minimum age makes that race unlikely, and its absence only costs the old
//     500 ms wait.)
// Same verdict for a focus change (setSettledAfterFocus).
//
// #207 on 1.3.50 (Vivaldi address bar, a page textarea, Edge's new-tab search box — all the
// same): with "e" timed by the clock, ← ×5 then "e" "s" gave "tiếng" whenever "e" came about
// 150 ms or more after the last arrow, "tiengé" when it came ~100 ms after it — although the
// store had already reported the move (its reports arrive well within that). A fast typist's
// hand goes from ← to "e" in about that time. So the minimum age is waived when the store
// has reported at least as many caret moves as there were caret-only keys since the text
// clock settled: each arrow that moves the caret is reported once, an earlier arrow's late
// report cannot complete the count while the last one's is still missing. Counting starts
// with an arrow that comes once the text clock has settled (a late report of the typing is
// no arrow's); an arrow before that stops counting until the next text key. Arrows that move
// nothing (at the field's edge) or reports Chromium merged leave the count short: the
// 150 ms / 500 ms rules above, as before.
constexpr uint64_t kAsyncNavSettleMs = 150;
inline bool isCaretOnlyVk(uint32_t v, bool alt, bool win) {
    if (alt || win) return false;
    return v == vk::Left || v == vk::Right || v == vk::Up || v == vk::Down || v == vk::Home ||
           v == vk::End || v == vk::Prior || v == vk::Next;
}
class AsyncKeyClock {
public:
    // A key event (not a modifier) offered to the TIP at `nowMs`; returns whether nothing
    // was in flight when it came (the verdict before this key). `injected`: typed by our
    // hook / retype — never settled, and counted as text.
    bool key(uint64_t nowMs, bool caretOnly, bool injected) {
        const bool settled = !injected && settledAt(nowMs);
        if (caretOnly && !injected) {
            lastNav_ = nowMs;
            reportAfterNav_ = false;
            // Counted only once the text clock has settled (see kAsyncNavSettleMs); an arrow
            // before that leaves reports nobody can tell apart: no count until the next text.
            if (asyncStoreSettled(nowMs, lastText_)) ++navs_;
            else uncounted_ = true;
        } else {
            lastText_ = nowMs;
            navs_ = reports_ = 0;
            uncounted_ = false;
        }
        return settled;
    }
    // The store reported a selection change that is not our own edit. Counted only after a
    // counted arrow, i.e. once the text clock has settled (see kAsyncNavSettleMs).
    void selectionReported() {
        reportAfterNav_ = true;
        if (navs_ > 0) ++reports_;
    }
    // An activation: keys typed with another keyboard just before were never seen here.
    void activated(uint64_t nowMs) {
        lastText_ = nowMs;
        navs_ = reports_ = 0;
        uncounted_ = false;
    }
    bool settledAt(uint64_t nowMs) const {
        if (!asyncStoreSettled(nowMs, lastText_)) return false;
        if (lastNav_ == 0 || lastNav_ < lastText_ || asyncStoreSettled(nowMs, lastNav_)) return true;
        if (!reportAfterNav_ || nowMs < lastNav_) return false;
        return (!uncounted_ && reports_ >= navs_) || nowMs - lastNav_ >= kAsyncNavSettleMs;
    }

private:
    uint64_t lastText_ = 0;  // 0 = no key seen yet
    uint64_t lastNav_ = 0;
    bool reportAfterNav_ = false;
    int navs_ = 0;     // caret-only keys since the text clock settled
    int reports_ = 0;  // caret moves the store reported since then
    bool uncounted_ = false;  // an arrow came before the text clock settled
};

// (#225, 2026-12) Did the user press a mouse button between two keys? The TIP runs on the
// app's UI thread, whose key state (GetKeyState) follows the input messages that thread has
// read: for each mouse button a "down" bit and a toggle bit that flips at every press. The
// TIP samples them at each key's first offer and at each caret move the store reports; a
// sample that differs from the one before means a button went down or up in between — a
// click (or a touchpad tap) the session never hears of otherwise. Two full clicks between
// two samples leave the same bits; the sample at the store's report of the first one sees
// it. Touch and pen input press no mouse button: not seen (the latch rules in
// lag_memory.h cover what this misses).
// `buttons`: bit 0..2 = toggle of left / right / middle, bit 3..5 = down.
class PointerWatch {
public:
    void sample(uint8_t buttons) {
        if (known_ && buttons != last_) pressed_ = true;
        last_ = buttons;
        known_ = true;
    }
    // At a key: true when a button changed since the previous key.
    bool key(uint8_t buttons) {
        sample(buttons);
        const bool p = pressed_;
        pressed_ = false;
        return p;
    }

private:
    uint8_t last_ = 0;
    bool known_ = false;  // the first sample has nothing to differ from
    bool pressed_ = false;
};

// Characters that may belong to a word already on screen (ASCII letters + Latin
// letters with diacritics). Used to find the word before the caret for re-edit.
bool isWordCharForReEdit(char16_t c);
// Telex s f r x j z w (any case) / VNI digits: keys that can only add a diacritic.
bool isDiacriticOnlyKey(char32_t c, bool vni);

}  // namespace vtx
