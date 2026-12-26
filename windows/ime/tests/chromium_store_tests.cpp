// Field report 2026-10 (Windows, Messenger/Facebook in a Chromium browser): Telex
// "hai chuwowng trinhf hocj AI tuwf lowps 1" came out "ại chương tình ọc AI ừ óp 1" —
// letters gone. These tests drive the real session over a model of Chromium's TSF store
// (chromium_store.h: a cache that lags the page; edits land at the page's caret).
//
// Before the fix, the same model typed e.g. "hai chuưowng triìn hoọ AI tuừ loưps 1"
// (letters deleted / misplaced) in ~40% of random report schedules, and with a steady lag
// the field "fell back" — which hands it to VietTelex.exe's hook (blind backspace+retype).
#include "chromium_store.h"
#include "session.h"
#include "settings.h"
#include "test.h"

using namespace vtx;
using vtx::test::ChromiumLaggingStore;

namespace {

constexpr const char* kReport = "hai chuwowng trinhf hocj AI tuwf lowps 1";
constexpr const char* kWant = "hai chương trình học AI từ lớp 1";

struct ChromeRig {
    Settings settings;
    TypingSession s;
    ChromiumLaggingStore doc;
    // Every n-th key the browser refuses the synchronous edit session (0 = never):
    // TextService::OnKeyDown then resets the word and lets the key through.
    int refuseEvery = 0;
    int keys = 0;
    explicit ChromeRig(int lag) {
        s.setOutputMode(OutputMode::InPlace);
        SessionOptions o;
        o.engineFlags = settings.engineFlags();
        o.autoRestore = settings.autoRestore;
        o.reEditWord = settings.reEditWord;
        o.shortcuts = &settings.shortcuts;
        s.configure(o);
        s.setAsyncStore(true);  // what the TIP says for a Chromium (transitory) context
        doc.lag = lag;
    }
    void key(char c) {
        KeyInput k;
        k.kind = KeyKind::Char;
        k.ch = static_cast<unsigned char>(c);
        ++keys;
        bool eaten = false;
        if (s.wantsKey(k)) {
            // (A store refuses a synchronous lock while it holds one — not mid-composition
            // in this model.)
            if (refuseEvery && keys % refuseEvery == 0 && !doc.comp) s.reset();
            else eaten = s.handleKey(k, doc);
        }
        if (!eaten) {
            CHECK(!doc.comp);  // a key reaching the app never finds our composition open
            doc.appInsert(static_cast<char16_t>(c));
        }
        report();
    }
    // A renderer report; OnEndEdit (outside a composition) re-checks an in-place word.
    void report() {
        if (doc.report() && !doc.comp) s.verifyScreen(doc);
    }
    std::string type(const char* p) {
        for (; *p; ++p) key(*p);
        return utf16ToUtf8(doc.page.text);
    }
};

// Letters a reader sees: lower-case, diacritics stripped, Telex modifier keys dropped
// (a word that came out unaccented, "chuwowng", still holds every letter of "chương").
std::u16string letters(const std::u16string& s) {
    static const char16_t* const kFrom =
        u"àáảãạăằắẳẵặâầấẩẫậèéẻẽẹêềếểễệìíỉĩịòóỏõọôồốổỗộơờớởỡợùúủũụưừứửữựỳýỷỹỵđ";
    static const char16_t* const kTo =
        u"aaaaaaaaaaaaaaaaaeeeeeeeeeeeiiiiiooooooooooooooooouuuuuuuuuuuyyyyyd";
    std::u16string out;
    for (char16_t c : s) {
        if (c >= u'A' && c <= u'Z') c = static_cast<char16_t>(c - u'A' + u'a');
        for (size_t i = 0; kFrom[i]; ++i)
            if (kFrom[i] == c) { c = kTo[i]; break; }
        if (c == u'w' || c == u'f' || c == u's' || c == u'r' || c == u'x' || c == u'j' || c == u'z') continue;
        out += c;
    }
    return out;
}

// Every letter of `want` is still on the page, in order (extra ones allowed).
bool noLetterLost(const std::u16string& page, const char* want) {
    const std::u16string a = letters(page), b = letters(utf8ToUtf16(want));
    size_t i = 0;
    for (char16_t c : a)
        if (i < b.size() && c == b[i]) ++i;
    return i == b.size();
}

}  // namespace

TEST(chromium_store_without_lag_types_in_place) {
    ChromeRig r(0);
    CHECK_EQ(r.type(kReport), std::string(kWant));
    CHECK(r.s.wordMode() == OutputMode::InPlace);
    CHECK(!r.s.prefersComposition());
}

TEST(chromium_store_steady_lag_types_the_report_intact) {
    for (int lag = 1; lag <= 4; ++lag) {
        ChromeRig r(lag);
        CHECK_EQ(r.type(kReport), std::string(kWant));
        CHECK(r.s.prefersComposition());  // the field composes once the lag shows
        CHECK(!r.s.contextFellBack());     // ... and is never handed to the hook
    }
}

TEST(chromium_store_bursty_reports_type_the_report_intact) {
    // A busy page (React/Lexical): reports arrive only every k keys, then catch up.
    for (int k = 2; k <= 5; ++k) {
        for (int phase = 0; phase < k; ++phase) {
            ChromeRig r(1000);
            int i = 0;
            for (const char* p = kReport; *p; ++p, ++i) {
                r.key(*p);
                if ((i + phase) % k == 0) {
                    r.doc.catchUp();
                    if (!r.doc.comp) r.s.verifyScreen(r.doc);
                }
            }
            CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string(kWant));
            CHECK(!r.s.contextFellBack());
        }
    }
}

TEST(chromium_store_random_reports_and_refusals_never_lose_a_letter) {
    // Random report timing (sometimes a stale-but-newer state, sometimes a full catch-up)
    // and, for some runs, every 5th edit session refused. Accents may be missing on a
    // word typed while the store lagged; no typed letter may ever be lost or reordered.
    int intact = 0;
    for (unsigned seed = 1; seed <= 2000; ++seed) {
        ChromeRig r(1000);
        r.refuseEvery = seed % 7 == 0 ? 5 : 0;
        unsigned x = seed;
        for (const char* p = kReport; *p; ++p) {
            r.key(*p);
            x = x * 1103515245u + 12345u;
            const unsigned m = (x >> 16) % 4;
            if (m == 0) {
                r.doc.catchUp();
                if (!r.doc.comp) r.s.verifyScreen(r.doc);
            } else if (m == 1) {
                r.doc.lag = static_cast<int>((x >> 20) % 3);
                r.report();
                r.doc.lag = 1000;
            }
        }
        const bool ok = noLetterLost(r.doc.page.text, kWant);
        if (!ok) std::printf("  seed %u: %s\n", seed, utf16ToUtf8(r.doc.page.text).c_str());
        CHECK(ok);
        CHECK(!r.s.contextFellBack());
        if (utf16ToUtf8(r.doc.page.text) == kWant) ++intact;
    }
    CHECK(intact > 1500);  // most schedules: the whole sentence, accents included
}

TEST(chromium_store_stale_view_keeps_the_word_until_the_next_key) {
    // A report older than our last edit ("tu" while we typed "tư") is lag, not a change.
    ChromeRig r(1000);
    r.type("tu");
    r.doc.catchUp();
    r.key('w');
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("tư"));
    r.doc.view = r.doc.history[2];  // the page after "tu", before our edit
    r.s.verifyScreen(r.doc);
    CHECK(r.s.wordActive());
    r.doc.catchUp();
    r.type("f ");
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("từ "));
}

TEST(chromium_store_edit_key_on_a_stale_view_goes_through_as_typed) {
    // The view still lacks the "u" when "w" needs to edit it: an edit from that view would
    // land at the page's caret and eat the wrong letter. The key goes through instead.
    ChromeRig r(1000);
    r.type("tu");
    r.key('w');
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("tuw"));
    CHECK(r.s.prefersComposition());
    CHECK(!r.s.contextFellBack());
    r.doc.catchUp();
    r.type(" lowps ");
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("tuw lớp "));
    CHECK(r.s.wordMode() == OutputMode::Composition);
}

TEST(chromium_store_failures_never_hand_the_field_to_the_hook) {
    // TextService::OnKeyDown asks VietTelex.exe's hook to type a field whose in-place
    // edits failed (contextFellBack). In a browser that is the wrong cure: compose.
    ChromeRig r(1000);
    r.type("h");  // the view shows nothing yet: a lagging page, not an unreadable field
    r.type("ai ");
    CHECK(!r.s.contextFellBack());
    CHECK(r.s.prefersComposition());
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("hai "));
}

TEST(chromium_store_turns_reedit_off) {
    // Re-edit seeds the word from the view; in an async store the view may lack the
    // boundary just typed (" " still in flight) and the edit would hit the page's caret.
    for (int async = 0; async < 2; ++async) {
        ChromeRig r(0);
        r.s.setAsyncStore(async != 0);
        r.type("viet");
        r.s.reset();  // e.g. the caret was clicked back to the end of the word
        r.key('j');
        CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string(async ? "vietj" : "viẹt"));
    }
    ChromeRig r(0);
    r.s.resetContext();
    CHECK(!r.s.asyncStore());  // a new field is evaluated afresh by the TIP
}

// #207 (Edge / Vivaldi): "after switching to another window and back, the word already
// typed can no longer be edited; Notepad still can." The focus change drops the word in
// progress (OnSetFocus -> resetContext), so its tone key has to reach back into the word on
// screen (re-edit) — off in an async store: "viet", Alt+Tab, back, "j" gave "vietj". A focus
// change long after the last key (asyncStoreSettled) leaves nothing in flight: the first key
// of that focus may re-edit.
TEST(chromium_store_issue207_window_switch_then_tone_key_edits_the_word) {
    struct Case {
        const char* keys;     // typed before the window switch
        char key;             // the first key after it
        const char* want;     // settled focus: the word edited
        const char* asTyped;  // not settled (or before the fix): the key appended
    };
    for (const Case& c : {Case{"vieet", 'j', "việt", "viêtj"}, Case{"dda", 's', "đá", "đas"},
                          Case{"hoc", 'j', "học", "hocj"}, Case{"to", 'o', "tô", "too"}}) {
        for (int settled = 0; settled < 2; ++settled) {
            ChromeRig r(0);
            r.type(c.keys);
            r.doc.catchUp();
            // OnSetFocus (away and back): resetContext, then the verdict on the last key's age.
            r.s.resetContext();
            r.s.setSettledAfterFocus(settled != 0);
            r.s.setAsyncStore(true);  // evaluateHostAtWordStart at the next key
            r.key(c.key);
            const std::string want = settled ? c.want : c.asTyped;
            CHECK_EQ(utf16ToUtf8(r.doc.page.text), want);
            if (settled) {
                r.type(" ");
                CHECK_EQ(utf16ToUtf8(r.doc.page.text), want + " ");
            }
        }
    }
}

TEST(chromium_store_issue207_only_the_first_key_of_a_settled_focus_reaches_back) {
    // Any key before the tone key (handled or let through) is on its way to the page: the
    // store may not show it yet, so re-edit is off again ("tuwf" -> "tuưf" class).
    {
        ChromeRig r(0);
        r.type("viet ");
        r.s.resetContext();
        r.s.setSettledAfterFocus(true);
        r.s.setAsyncStore(true);
        r.type("ab");
        r.s.reset();  // e.g. a click back to the end of the word
        r.key('j');
        CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("viet abj"));
    }
    {
        // A key the session declines (a digit with no word) ends it too.
        ChromeRig r(0);
        r.type("viet");
        r.s.resetContext();
        r.s.setSettledAfterFocus(true);
        r.s.setAsyncStore(true);
        KeyInput k;
        k.kind = KeyKind::Char;
        k.ch = U'1';
        CHECK(!r.s.wantsKey(k));
        r.s.noteKeyPassedBy(k);
        CHECK(!r.s.settledAfterFocus());
    }
    {
        // resetContext (Việt/Anh toggle, game resume) clears it: keys the session never saw
        // may be in flight.
        ChromeRig r(0);
        r.type("viet");
        r.s.resetContext();
        r.s.setSettledAfterFocus(true);
        r.s.resetContext();
        r.s.setAsyncStore(true);
        r.key('j');
        CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("vietj"));
    }
}

TEST(chromium_store_issue207_settled_refocus_in_a_composing_app_absorbs_the_word) {
    // An app whose web store already lagged composes (#139 latch); the word left on screen
    // when the window lost focus (composition ended as is) is pulled back into a composition.
    ChromeRig r(1000);
    r.type("OOngs ");
    CHECK(r.s.asyncStoreLagged());
    r.doc.catchUp();
    r.s.resetContext();  // a later field of the same app: composes from the first letter
    r.s.setAsyncStore(true);
    CHECK(r.s.prefersComposition());
    r.type("vieet");
    CHECK(r.doc.comp);
    r.doc.endCompositionAsIs();  // TextService::OnSetFocus -> endCompositionAsync
    r.doc.catchUp();
    r.s.resetContext();
    r.s.setSettledAfterFocus(true);
    r.s.setAsyncStore(true);
    r.key('j');
    r.type(" ");
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("OOngs việt "));
    CHECK(!r.s.contextFellBack());
}

// #207 reopened on 1.3.47 (Edge / Vivaldi): "after coming back, a word can only be edited while
// the caret stays where it was; once the caret moves, no word can be edited any more." Live log:
// the first tone key after the refocus re-edited the word at the caret and left it open; a click
// after another word, then a tone key, read as store LAG (the open word no longer before the
// caret): key as typed ("nams"), the app latched to composition and the latch stored for later
// runs; re-edit stayed off for every later key. A key long after the previous one (TIP:
// setKeyAfterPause) has nothing in flight: the store shows the page, so a moved caret is a moved
// caret, and the key may reach back into the word before it.
namespace {
// A click (or arrows) moving the caret, then the renderer report it causes (OnEndEdit).
void clickAt(ChromeRig& r, size_t at) {
    r.doc.page.caret = at;
    r.doc.pageOp();
    r.doc.catchUp();
    if (!r.doc.comp) r.s.verifyScreen(r.doc);
}
}  // namespace

TEST(chromium_store_issue207_caret_moved_after_refocus_every_word_stays_editable) {
    for (int pause = 0; pause < 2; ++pause) {
        ChromeRig r(0);
        r.type("tieengs hoc nam ");
        r.doc.catchUp();
        r.s.resetContext();  // Alt+Tab away and back, long after the last key
        r.s.setSettledAfterFocus(true);
        r.s.setAsyncStore(true);
        clickAt(r, 9);  // "tiếng hoc| nam "
        r.key('j');
        CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("tiếng học nam "));
        CHECK(r.s.wordActive());  // the re-edited word stays open
        clickAt(r, 13);           // "tiếng học nam| "
        r.s.setKeyAfterPause(pause != 0);
        r.key('s');
        if (pause) {
            CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("tiếng học nám "));
            CHECK(!r.s.prefersComposition());  // a moved caret is no lag ...
            CHECK(!r.s.asyncStoreLagged());
            CHECK(!r.s.takeAsyncLagNews());  // ... and nothing is remembered as such
            clickAt(r, 5);                   // back to "tiếng|": a word with a tone already
            r.s.setKeyAfterPause(true);
            r.key('f');
            CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("tiềng học nám "));
        } else {
            // A key right after another: something may be in flight, the old caution stands.
            CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("tiếng học nams "));
        }
    }
}

TEST(chromium_store_issue207_tone_key_after_a_pause_edits_a_word_in_the_same_focus) {
    // No window switch at all: type, click back after an earlier word, pause, tone key.
    ChromeRig r(0);
    r.type("hoc sinh ");
    r.doc.catchUp();
    clickAt(r, 3);  // "hoc| sinh "
    r.s.setKeyAfterPause(true);
    r.key('j');
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("học sinh "));
    CHECK(!r.s.prefersComposition());
    // A key right after another (no pause) after a caret move still goes as typed.
    r.s.setKeyAfterPause(false);
    clickAt(r, 8);  // "học sinh| "
    r.key('f');
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("học sinhf "));
}

// #227 (macOS report, cross-checked here): "thaay" ␣ s ⌫ ⌫ s typed at speed in a Chromium field.
// The tone key comes within kAsyncSettleMs of the ⌫, so it is not "settled" and re-edit was
// off: "thâys". The session's own count of the stray word (typed after the one boundary,
// deleted again character by character, then the app's ⌫ on the boundary) now lets that key
// re-edit — only when the store shows exactly the word just typed before the caret.
namespace {
// ⌫ as the TIP offers it: the session's if it wants it, else the app's own (noteKeyPassedBy).
void backspace(ChromeRig& r) {
    KeyInput k;
    k.kind = KeyKind::Backspace;
    bool eaten = false;
    if (r.s.wantsKey(k)) eaten = r.s.handleKey(k, r.doc);
    else r.s.noteKeyPassedBy(k);
    if (!eaten) r.doc.appBackspace();
    r.report();
}
// Any other key the session does not claim (arrow, Enter…): it only hears of it.
void passBy(ChromeRig& r, KeyKind kind) {
    KeyInput k;
    k.kind = kind;
    if (!(r.s.wantsKey(k) && r.s.handleKey(k, r.doc))) r.s.noteKeyPassedBy(k);
}
std::string page(ChromeRig& r) { return utf16ToUtf8(r.doc.page.text); }
}  // namespace

TEST(chromium_store_issue227_stray_tone_key_after_space) {
    // The report: every key right after the previous one (never "after a pause").
    {
        ChromeRig r(0);
        r.type("thaay s");
        CHECK_EQ(page(r), std::string("thây s"));
        backspace(r);
        backspace(r);
        CHECK_EQ(page(r), std::string("thây"));
        r.key('s');
        CHECK_EQ(page(r), std::string("thấy"));
        CHECK(r.s.wordActive());  // the word is open again: it goes on like any word
        CHECK(!r.s.prefersComposition());
        CHECK(!r.s.asyncStoreLagged());
        r.type(" nha");
        CHECK_EQ(page(r), std::string("thấy nha"));
    }
    // Several stray keys; two keys that made one character ("aa" -> "â"): one ⌫ each on screen.
    {
        ChromeRig r(0);
        r.type("toan abc");
        for (int i = 0; i < 4; ++i) backspace(r);
        r.key('s');
        CHECK_EQ(page(r), std::string("toán"));
        ChromeRig a(0);
        a.type("toan aa");
        CHECK_EQ(page(a), std::string("toan â"));
        backspace(a);
        backspace(a);
        a.key('s');
        CHECK_EQ(page(a), std::string("toán"));
        ChromeRig p(0);
        p.type("toan,s");  // punctuation boundary
        backspace(p);
        backspace(p);
        p.key('s');
        CHECK_EQ(page(p), std::string("toán"));
    }
    // Outside the exact count: as before, key for key.
    {
        ChromeRig one(0);  // one ⌫ only: the caret is still after the space
        one.type("thaay s");
        backspace(one);
        one.key('s');
        CHECK_EQ(page(one), std::string("thây s"));
        ChromeRig three(0);  // one ⌫ too many, with no stray key: nothing vouches for the word left
        three.type("thaay s");
        for (int i = 0; i < 3; ++i) backspace(three);
        three.key('s');
        CHECK_EQ(page(three), std::string("thâs"));
        ChromeRig mid(0);  // a letter after a ⌫
        mid.type("toan ab");
        backspace(mid);
        mid.key('c');
        for (int i = 0; i < 3; ++i) backspace(mid);
        mid.key('s');
        CHECK_EQ(page(mid), std::string("toans"));
        ChromeRig two(0);  // a second boundary among the stray keys
        two.type("toan x ");
        for (int i = 0; i < 3; ++i) backspace(two);
        two.key('s');
        CHECK(page(two) != std::string("toán"));
        ChromeRig many(0);  // more than kMaxStrayKeys stray keys
        many.type("toan bcdghklmn");
        for (int i = 0; i < 10; ++i) backspace(many);
        many.key('s');
        CHECK_EQ(page(many), std::string("toans"));
        ChromeRig restored(0);  // a word the boundary restored leaves nothing to vouch for
        restored.type("google s");
        backspace(restored);
        backspace(restored);
        restored.key('s');
        CHECK_EQ(page(restored), std::string("googles"));
    }
    // Any other key in between (arrow, Enter, chord), at any point of the sequence.
    for (KeyKind kind : {KeyKind::Navigation, KeyKind::Boundary, KeyKind::Chord}) {
        for (int at = 0; at < 4; ++at) {
            ChromeRig r(0);
            r.type("toan ");
            if (at == 0) passBy(r, kind);
            r.key('s');
            if (at == 1) passBy(r, kind);
            backspace(r);
            if (at == 2) passBy(r, kind);
            backspace(r);
            if (at == 3) passBy(r, kind);
            r.key('s');
            CHECK(page(r) != std::string("toán"));
        }
    }
    // A focus change (resetContext) or a dropped word (reset) ends the count.
    for (int what = 0; what < 2; ++what) {
        ChromeRig r(0);
        r.type("toan s");
        backspace(r);
        if (what == 0) {
            r.s.resetContext();
            r.s.setAsyncStore(true);
        } else {
            r.s.reset();
        }
        backspace(r);
        r.key('s');
        CHECK_EQ(page(r), std::string("toans"));
    }
    // "Sửa dấu từ đã gõ" off.
    {
        ChromeRig r(0);
        SessionOptions o;
        o.engineFlags = r.settings.engineFlags();
        o.autoRestore = r.settings.autoRestore;
        o.reEditWord = false;
        o.shortcuts = &r.settings.shortcuts;
        r.s.configure(o);
        r.type("thaay s");
        backspace(r);
        backspace(r);
        r.key('s');
        CHECK_EQ(page(r), std::string("thâys"));
    }
}

// The count only opens the gate; the store must still SHOW the word. A view behind the page
// (the ⌫ not reported yet: it still ends with the boundary or the stray letter) or a page
// that changed the word: the key is the plain letter it was before — never an edit computed
// from a view that does not show the word.
TEST(chromium_store_issue227_view_must_show_the_word) {
    for (int lag = 1; lag <= 3; ++lag) {
        ChromeRig r(0);
        r.type("thaay s");
        r.doc.lag = lag;  // from here on the cache is `lag` renderer reports behind
        backspace(r);
        backspace(r);
        r.key('s');
        const std::string got = page(r);
        // Either the view had caught up (edited) or the key went as typed — nothing else.
        CHECK(got == "thấy" || got == "thâys");
        if (got != "thấy" && got != "thâys") std::fprintf(stderr, "  lag %d: [%s]\n", lag, got.c_str());
    }
    // The page rewrote the word after the space (autocorrect): the view shows another word.
    {
        ChromeRig r(0);
        r.type("thaay ");
        r.doc.page.text = u"Thầy ";
        r.doc.pageOp();
        r.doc.catchUp();
        r.key('s');
        backspace(r);
        backspace(r);
        r.key('s');
        CHECK_EQ(page(r), std::string("Thầys"));
    }
}

// #207 on 1.3.48 (Vivaldi): "go tieng viet", Left x5 to "tieng|", then "e" "s" -> expected
// "tiếng". The session reaches back with a vowel key (#169) when the key is settled ...
namespace {
// Arrow keys: the session hears each one first (Navigation: the open word is committed), then
// the page moves its caret and the store reports it.
void arrowsTo(ChromeRig& r, size_t at) {
    KeyInput k;
    k.kind = KeyKind::Navigation;
    if (!(r.s.wantsKey(k) && r.s.handleKey(k, r.doc))) r.s.noteKeyPassedBy(k);
    clickAt(r, at);
}
}  // namespace

TEST(chromium_store_issue207_arrows_then_vowel_and_tone_keys_edit_the_word) {
    for (int settled = 0; settled < 2; ++settled) {
        ChromeRig r(0);
        r.type("go tieng viet");
        r.doc.catchUp();
        arrowsTo(r, 8);  // "go tieng| viet", reported by the store
        r.s.setKeyAfterPause(settled != 0);
        r.key('e');
        r.key('s');
        CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string(settled ? "go tiếng viet" : "go tiengé viet"));
        CHECK(!r.s.prefersComposition());
        CHECK(!r.s.asyncStoreLagged());
    }
    // a / o / w the same way ("can" + a -> "cân", "to" + o -> "tô", "tu" + w -> "tư").
    for (const char* k : {"a", "o", "w"}) {
        ChromeRig r(0);
        r.type(*k == 'a' ? "can nha" : *k == 'o' ? "to nha" : "tu nha");
        r.doc.catchUp();
        arrowsTo(r, *k == 'a' ? 3 : 2);
        r.s.setKeyAfterPause(true);
        r.key(*k);
        CHECK_EQ(utf16ToUtf8(r.doc.page.text),
                 std::string(*k == 'a' ? "cân nha" : *k == 'o' ? "tô nha" : "tư nha"));
    }
}

// ... and the key IS settled now: arrows put no text in flight. On 1.3.48 the clock restarted
// at every key, arrows included, so "e" typed within 500 ms of the last arrow was not settled.
TEST(async_key_clock_arrows_do_not_restart_the_text_clock) {
    const uint64_t t = 100'000;
    // What 1.3.48 decided: the last key (an arrow) 200 ms before "e".
    CHECK(!asyncStoreSettled(t + 1400, t + 1200));
    AsyncKeyClock c;
    c.key(t, false, false);                  // "t" of "viet", the last letter
    CHECK(!c.key(t + 400, true, false));     // Left: 400 ms after "t"
    c.selectionReported();
    for (int i = 1; i < 5; ++i) {            // Left x4 more, each reported by the store
        c.key(t + 400 + 200 * i, true, false);
        c.selectionReported();
    }
    CHECK(c.key(t + 1400, false, false));   // "e": 200 ms after the last arrow, its move reported
    CHECK(!c.key(t + 1450, false, false));  // "s": right after "e" (handled as the open word)
}

TEST(async_key_clock_caret_move_must_reach_the_store) {
    const uint64_t t = 100'000;
    {   // no selection report since the last arrow: the move may be in flight -> 500 ms rule
        AsyncKeyClock c;
        c.key(t, false, false);
        c.key(t + 1000, true, false);
        c.selectionReported();
        c.key(t + 1100, true, false);  // the last arrow, not reported yet
        CHECK(!c.settledAt(t + 1300));
        CHECK(!c.settledAt(t + 1100 + kAsyncSettleMs - 1));
        CHECK(c.settledAt(t + 1100 + kAsyncSettleMs));
    }
    {   // a report after the last arrow, but fewer reports than arrows (an earlier arrow's
        // report may be the late one): not before kAsyncNavSettleMs
        AsyncKeyClock c;
        c.key(t, false, false);
        c.key(t + 1000, true, false);
        c.key(t + 1030, true, false);
        c.selectionReported();
        CHECK(!c.settledAt(t + 1030 + kAsyncNavSettleMs - 1));
        CHECK(c.settledAt(t + 1030 + kAsyncNavSettleMs));
    }
    {   // text still in flight: arrows right after a letter change nothing
        AsyncKeyClock c;
        c.key(t, false, false);
        c.key(t + 100, true, false);
        c.selectionReported();
        CHECK(!c.settledAt(t + 300));
        CHECK(c.settledAt(t + kAsyncSettleMs));
    }
    {   // an injected key is in flight, and never settled itself
        AsyncKeyClock c;
        c.key(t, false, false);
        CHECK(!c.key(t + 1000, true, true));
        CHECK(!c.settledAt(t + 1200));
        CHECK(c.settledAt(t + 1000 + kAsyncSettleMs));
    }
    {   // a focus change counts the same way (activation = keys never seen)
        AsyncKeyClock c;
        CHECK(c.settledAt(t));
        c.activated(t);
        CHECK(!c.settledAt(t + 100));
        CHECK(c.settledAt(t + kAsyncSettleMs));
    }
    // Only caret moves are caret-only: Delete edits text, Alt+Left is the browser's Back.
    CHECK(isCaretOnlyVk(vk::Left, false, false));
    CHECK(isCaretOnlyVk(vk::End, false, false));
    CHECK(isCaretOnlyVk(vk::Next, false, false));
    CHECK(!isCaretOnlyVk(vk::Left, true, false));
    CHECK(!isCaretOnlyVk(vk::Home, false, true));
    CHECK(!isCaretOnlyVk(vk::Delete, false, false));
    CHECK(!isCaretOnlyVk(vk::Back, false, false));
}

// #207 on 1.3.50 (Vivaldi address bar, a page textarea, Edge's new-tab search box): timed
// on a test machine, ← ×5 then "e" "s" gave "tiếng" when "e" came ~150 ms after the last
// arrow and "tiengé" at ~100 ms — the store had reported every move by then, only the
// 150 ms minimum age stood in the way. Every arrow reported -> settled at once.
TEST(async_key_clock_every_arrow_reported_settles_without_the_minimum_age) {
    const uint64_t t = 100'000;
    {
        AsyncKeyClock c;
        c.key(t, false, false);  // "t" of "tieng viet", the last letter
        for (int i = 0; i < 5; ++i) {
            c.key(t + 1000 + 60 * i, true, false);  // Left x5, 60 ms apart
            CHECK(!c.settledAt(t + 1000 + 60 * i + 10));
            c.selectionReported();  // the store shows each move
        }
        CHECK(c.key(t + 1240 + 100, false, false));  // "e" 100 ms after the last arrow
        CHECK(!c.key(t + 1240 + 180, false, false)); // "s" right after "e": the open word
    }
    {   // the last arrow's report still missing: 4 reports for 5 arrows -> 500 ms rule
        AsyncKeyClock c;
        c.key(t, false, false);
        for (int i = 0; i < 5; ++i) c.key(t + 1000 + 60 * i, true, false);
        for (int i = 0; i < 4; ++i) c.selectionReported();
        CHECK(!c.settledAt(t + 1340));
        CHECK(c.settledAt(t + 1240 + kAsyncNavSettleMs));  // a report after it: the old rule
    }
    {   // an arrow at the field's edge moves nothing (no report): the count stays short
        AsyncKeyClock c;
        c.key(t, false, false);
        c.key(t + 1000, true, false);
        c.selectionReported();
        c.key(t + 1060, true, false);  // Home again: already there
        CHECK(!c.settledAt(t + 1100));
        CHECK(c.settledAt(t + 1060 + kAsyncSettleMs));
    }
    {   // an arrow while the typing was still in flight: its report and the typing's own
        // cannot be told apart -> no counting until the next letter, the old rules
        AsyncKeyClock c;
        c.key(t, false, false);
        c.key(t + 300, true, false);       // Left 300 ms after the last letter: uncounted
        c.key(t + 600, true, false);       // Left after the text clock settled
        c.selectionReported();      // could be the first arrow's, late
        CHECK(!c.settledAt(t + 650));
        CHECK(c.settledAt(t + 600 + kAsyncNavSettleMs));
        c.key(t + 2000, false, false);     // a letter: counting again from here
        c.key(t + 3000, true, false);
        c.selectionReported();
        CHECK(c.settledAt(t + 3040));
    }
    {   // a report that comes while the text clock runs (the typing's own) counts for nothing
        AsyncKeyClock c;
        c.key(t, false, false);
        c.key(t + 600, true, false);
        c.key(t + 700, false, false);      // a letter
        c.selectionReported();             // the letter's report
        c.key(t + 1300, true, false);      // Left
        c.key(t + 1330, true, false);      // Left
        c.selectionReported();             // one report for two arrows
        CHECK(!c.settledAt(t + 1400));
        CHECK(c.settledAt(t + 1330 + kAsyncNavSettleMs));
    }
}

TEST(async_store_settled_only_long_after_the_last_key) {
    CHECK(asyncStoreSettled(1000, 0));  // no key seen yet
    CHECK(!asyncStoreSettled(10'000, 10'000));
    CHECK(!asyncStoreSettled(10'000 + kAsyncSettleMs - 1, 10'000));
    CHECK(asyncStoreSettled(10'000 + kAsyncSettleMs, 10'000));
    CHECK(asyncStoreSettled(60'000, 10'000));
    CHECK(!asyncStoreSettled(9'000, 10'000));  // a clock going back proves nothing
}

// #139 (Canva in Brave): Telex "OOngs" ("Ống"). Typed fast, the second O came before the
// store showed the first one ("OOngs"); typed slowly, "OO" -> "Ô" worked but "s" came
// before the store showed "ng" ("Ôngs"). Each failure switched only THAT field to
// composition, and the web editor re-focuses its input often (OnSetFocus ->
// resetContext), so nearly every word was a "first word" again. Once a store of this app
// has lagged, later async fields compose from the first letter.
namespace {
// What the TIP does on a focus change followed by a word start (OnSetFocus ->
// resetContext; evaluateHostAtWordStart -> setAsyncStore for a Chromium context).
void refocus(ChromeRig& r) {
    r.s.resetContext();
    r.s.setAsyncStore(true);
}
}  // namespace

TEST(chromium_store_issue139_fast_first_word_then_refocused_fields_compose) {
    ChromeRig r(1000);  // the store never catches up while typing fast
    r.type("OOngs");
    // The first word in this app still goes through as typed (no letter lost).
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("OOngs"));
    CHECK(r.s.asyncStoreLagged());
    r.type(" ");
    for (int i = 0; i < 3; ++i) {
        refocus(r);
        CHECK(r.s.prefersComposition());
        r.type("OOngs ");
    }
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("OOngs Ống Ống Ống "));
    CHECK(!r.s.contextFellBack());  // never handed to the hook
}

TEST(chromium_store_issue139_slow_typing_tone_key_then_refocused_fields_compose) {
    ChromeRig r(1000);
    auto settle = [&] {
        r.doc.catchUp();
        if (!r.doc.comp) r.s.verifyScreen(r.doc);
    };
    r.key('O');
    settle();
    r.key('O');  // the store shows the first O: in place
    settle();
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("Ô"));
    r.key('n');
    r.key('g');
    r.key('s');  // the store does not show "ng" yet
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("Ôngs"));
    r.key(' ');
    settle();
    refocus(r);
    r.type("OOngs ");
    CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("Ôngs Ống "));
}

TEST(chromium_store_lag_latch_survives_focus_changes_but_not_for_sync_stores) {
    // A store that never lagged keeps typing in place after a focus change.
    ChromeRig fine(0);
    fine.type("OOngs ");
    refocus(fine);
    CHECK(!fine.s.prefersComposition());
    CHECK(!fine.s.asyncStoreLagged());
    fine.type("OOngs ");
    CHECK_EQ(utf16ToUtf8(fine.doc.page.text), std::string("Ống Ống "));
    CHECK(fine.s.wordMode() == OutputMode::InPlace);
    // The latch only steers async (Chromium) fields: a classic store in the same app
    // (a native dialog, setAsyncStore(false)) keeps in-place.
    ChromeRig r(1000);
    r.type("OOngs ");
    CHECK(r.s.asyncStoreLagged());
    r.s.resetContext();
    r.s.setAsyncStore(false);
    CHECK(!r.s.prefersComposition());
}

// 2026-12 (Edge, a plain <textarea>, fresh msedge.exe each time): "vieetj" sent as one fast
// burst as the first word came out "viêtj" / "vieetj" on EVERY browser launch (the #139
// latch lived only as long as the process); sent slowly it was "việt". The latch is now
// remembered per app (TIP: HKCU\Software\VietTelex\WebStoreLag\<exe>): the session reports
// the news once, and a later run restores it before the first word.
TEST(chromium_store_lag_latch_news_once_per_process_for_the_tip_to_remember) {
    ChromeRig r(1000);  // first launch: a fast burst, the store never catches up
    r.type("vieetj");
    CHECK(noLetterLost(r.doc.page.text, "việt"));  // the #139 cost: unaccented, no letter lost
    CHECK(utf16ToUtf8(r.doc.page.text) != std::string("việt"));
    CHECK(r.s.asyncStoreLagged());
    CHECK(r.s.takeAsyncLagNews());   // -> TIP: config::noteWebStoreLag()
    CHECK(!r.s.takeAsyncLagNews());  // once
    r.type(" ");
    refocus(r);
    r.type("tooi ");
    CHECK(!r.s.takeAsyncLagNews());  // later fields compose: nothing new to remember
    // Typed slowly (the store keeps up): in place, nothing to remember.
    ChromeRig slow(0);
    CHECK_EQ(slow.type("vieetj "), std::string("việt "));
    CHECK(!slow.s.asyncStoreLagged());
    CHECK(!slow.s.takeAsyncLagNews());
}

TEST(chromium_store_remembered_lag_composes_the_first_word_of_a_new_launch) {
    // Second launch: the TIP restores the latch at the first word start (evaluateHost:
    // setAsyncStore(true), then restoreAsyncLag()). The same fast burst is right.
    ChromeRig r(1000);
    r.s.restoreAsyncLag();
    CHECK(r.s.prefersComposition());
    CHECK(r.s.asyncStoreLagged());
    CHECK(!r.s.takeAsyncLagNews());  // already remembered: no second write
    CHECK_EQ(r.type("vieetj tooi "), std::string("việt tôi "));
    CHECK(!r.s.contextFellBack());
    refocus(r);  // later fields of that launch too
    CHECK(r.s.prefersComposition());
    CHECK_EQ(r.type("OOngs "), std::string("việt tôi Ống "));
}

TEST(chromium_store_remembered_lag_leaves_sync_stores_in_place) {
    // The same app's classic (sync) fields keep in-place: the latch steers async stores only,
    // whatever order the TIP calls setAsyncStore / restoreAsyncLag in.
    ChromeRig r(0);
    r.s.setAsyncStore(false);
    r.s.restoreAsyncLag();
    CHECK(!r.s.prefersComposition());
    r.s.resetContext();
    r.s.setAsyncStore(false);
    CHECK(!r.s.prefersComposition());
    r.s.resetContext();
    r.s.setAsyncStore(true);  // a web field later in that run
    CHECK(r.s.prefersComposition());
}

TEST(chromium_store_unreadable_context_is_no_lag_news) {
    // "cannot read the text around the caret" in an async store composes that app's web
    // fields for this run (as before) but is not lag: nothing is remembered for later runs.
    struct Unreadable : ChromiumLaggingStore {
        bool canReadContext() override { return false; }
    };
    Settings settings;
    TypingSession s;
    s.setOutputMode(OutputMode::InPlace);
    SessionOptions o;
    o.engineFlags = settings.engineFlags();
    s.configure(o);
    s.setAsyncStore(true);
    Unreadable doc;
    KeyInput k;
    k.kind = KeyKind::Char;
    k.ch = U'a';
    s.handleKey(k, doc);
    CHECK(s.asyncStoreLagged());
    CHECK(!s.takeAsyncLagNews());
}

// Field report 2026-11 (Windows 11 Start search, Telex): the FIRST word lost its tone key
// after "aa" ("taafng" -> "tâfng", "taangf taangf" -> "tângf tầng"); later words were fine.
// Modelled as Chromium's store: the replace "a" -> "â" reaches the page as delete + insert,
// and the next renderer report carries the state between the two (the view goes "back").
// The next key that needs an edit then goes through as typed (no letter lost, never an
// edit from a stale view) and the field composes from the next word on (#139 path).
namespace {
std::vector<std::string>* g_lines = nullptr;
void captureLog(const char* m) {
    if (g_lines) g_lines->push_back(m);
}
void settle(ChromeRig& r) {
    r.doc.catchUp();
    if (!r.doc.comp) r.s.verifyScreen(r.doc);
}
// Types `keys`; the renderer reports after each key, except: after key `halfAfter` (our
// replace) the report shows the page between its deletion and its insertion, and no
// further report arrives until the word ends (a space).
std::string searchWord(ChromeRig& r, const char* keys, int halfAfter) {
    bool held = false;
    for (int i = 0; keys[i]; ++i) {
        r.key(keys[i]);
        if (keys[i] == ' ') held = false;
        if (i == halfAfter) {
            r.doc.lag = 1;
            r.report();
            r.doc.lag = 1000;
            held = true;
        } else if (!held) {
            settle(r);
        }
    }
    return utf16ToUtf8(r.doc.page.text);
}
}  // namespace

TEST(start_search_first_word_report_reproduced_by_the_async_store_model) {
    {
        ChromeRig r(1000);
        CHECK_EQ(searchWord(r, "taafng ", 2), std::string("tâfng "));  // the reported first word
        CHECK(r.s.prefersComposition());
        CHECK(!r.s.contextFellBack());
        CHECK_EQ(searchWord(r, "taafng ", 2), std::string("tâfng tầng "));
    }
    {
        ChromeRig r(1000);
        CHECK_EQ(searchWord(r, "taangf ", 2), std::string("tângf "));
        CHECK_EQ(searchWord(r, "taangf", 2), std::string("tângf tầng"));
    }
}

TEST(start_search_async_box_composing_from_the_first_letter_keeps_the_first_word) {
    // What the TIP does for a shell search box on an async store (app_policy.h
    // shellSearchPrefersComposition): composition from the first letter, as the second
    // word of the report already did.
    struct Case {
        const char* keys;
        const char* want;
    };
    for (const Case& c : {Case{"taafng", "tầng tầng"}, Case{"taangf", "tầng tầng"}, Case{"huyeenf", "huyền huyền"},
                          Case{"tieenf", "tiền tiền"}}) {
        ChromeRig r(1000);
        r.s.setPreferComposition(true);
        searchWord(r, c.keys, 2);
        searchWord(r, " ", -1);
        CHECK_EQ(searchWord(r, c.keys, 2), std::string(c.want));
        CHECK(!r.s.contextFellBack());
    }
}

TEST(word_dropping_decisions_are_logged_without_text) {
    Settings st;
    SessionOptions o;
    o.engineFlags = st.engineFlags();
    o.autoRestore = st.autoRestore;
    o.reEditWord = st.reEditWord;
    o.log = captureLog;
    std::vector<std::string> lines;
    g_lines = &lines;
    {
        ChromeRig r(1000);
        r.s.configure(o);
        searchWord(r, "taaf", 2);
        // A sync field: a word the app changed under us is logged too.
        ChromeRig s(0);
        s.s.configure(o);
        s.s.setAsyncStore(false);
        s.type("vie");
        s.doc.page = s.doc.view = {u"x", 1};
        s.key('e');
        // A word dropped mid-way (a focus change) in an async store, then its tone key:
        // logged only with debug logging on (it costs a read).
        for (bool verbose : {false, true}) {
            ChromeRig f(0);
            SessionOptions v = o;
            v.verboseLog = verbose;
            f.s.configure(v);
            f.type("taa");
            f.s.resetContext();
            f.s.setAsyncStore(true);
            const size_t before = lines.size();
            f.key('f');
            CHECK_EQ(utf16ToUtf8(f.doc.page.text), std::string("tâf"));
            bool reEditOff = false;
            for (size_t i = before; i < lines.size(); ++i)
                if (lines[i].find("re-edit: a tone key right after a word, reaching back is off here (async store)") !=
                    std::string::npos)
                    reEditOff = true;
            CHECK(reEditOff == verbose);
        }
        // A tone key starting a word after a space is ordinary typing: never logged.
        ChromeRig sp(0);
        SessionOptions v = o;
        v.verboseLog = true;
        sp.s.configure(v);
        const size_t before = lines.size();
        sp.type("ta sao");
        for (size_t i = before; i < lines.size(); ++i) CHECK(lines[i].find("re-edit") == std::string::npos);
    }
    g_lines = nullptr;
    bool asyncDrop = false, syncDrop = false;
    for (const std::string& l : lines) {
        if (l.find("key needs an edit -> as typed, word dropped (read ") != std::string::npos) asyncDrop = true;
        if (l.find("text before the caret no longer ends with the word -> word dropped") != std::string::npos)
            syncDrop = true;
        CHECK(l.find("\xC3\xA2") == std::string::npos);  // never typed text ("â")
        CHECK(l.find("\xC3\xAA") == std::string::npos);  // ("ê")
    }
    CHECK(asyncDrop);
    CHECK(syncDrop);
}

TEST(chromium_store_issue227_composing_field_fresh_page_trace) {
    // 2.0.1 live check, Edge, a page just opened (this app's web fields compose from the first
    // letter: "web store lagged in an earlier run"), keys ~50 ms apart: the first try gave
    // "thâys", five more gave "thấy". Debug log of the miss:
    //   re-edit: a tone key right after a word, reaching back is off here (async store) -> new word
    //   re-edit: skipped (no word right before the caret) -> new word
    // The model gives exactly those two lines when the store's view is two renderer reports
    // behind the page: the stray "s" still sees "thây" with no Space (line 1, a note only), the
    // final "s" still sees the Space (line 2) — the keystream vouches for the caret, the view
    // does not show the word yet, so the key is the plain letter (never an edit on a stale
    // view). With the view in step the same keys give "thấy".
    for (int lag : {0, 2}) {
        std::vector<std::string> lines;
        g_lines = &lines;
        ChromeRig r(0);
        SessionOptions o;
        o.engineFlags = r.settings.engineFlags();
        o.autoRestore = r.settings.autoRestore;
        o.reEditWord = r.settings.reEditWord;
        o.log = captureLog;
        o.verboseLog = true;
        r.s.configure(o);
        r.s.restoreAsyncLag();
        r.type("ddepj quas. ");
        r.doc.lag = lag;
        r.type("thaay s");
        backspace(r);
        backspace(r);
        r.key('s');
        g_lines = nullptr;
        std::vector<std::string> reEdit;
        for (const std::string& l : lines)
            if (l.compare(0, 8, "re-edit:") == 0) reEdit.push_back(l);
        if (lag == 0) {
            CHECK_EQ(page(r), std::string("\xc4\x91\xe1\xba\xb9p qu\xc3\xa1. th\xe1\xba\xa5y"));  // "đẹp quá. thấy"
        } else {
            CHECK_EQ(page(r), std::string("\xc4\x91\xe1\xba\xb9p qu\xc3\xa1. th\xc3\xa2ys"));  // "đẹp quá. thâys"
            CHECK_EQ(reEdit.size(), static_cast<size_t>(2));
            if (reEdit.size() == 2) {
                CHECK_EQ(reEdit[0], std::string("re-edit: a tone key right after a word, reaching back is off here "
                                                "(async store) -> new word"));
                CHECK_EQ(reEdit[1], std::string("re-edit: skipped (no word right before the caret) -> new word"));
            }
        }
    }
}

// #225 (2026-12, Edge on the test machine): a tone key, a mouse click that moved the caret,
// then a key 326 ms later. The open word was no longer before the caret and the key came
// "soon" (< kAsyncSettleMs): read as store lag — "in-place: the store lags the page ->
// composition for this field", the app latched, and the latch stored for every later run.
// The TIP now tells the session that a mouse button was pressed since the previous key
// (setKeyAfterPointer, PointerWatch): the word is dropped, nothing latches.
TEST(chromium_store_issue225_click_then_key_is_no_store_lag) {
    for (int sawClick = 0; sawClick < 2; ++sawClick) {
        ChromeRig r(0);
        r.type("tieengs hoc");  // "hoc" is open
        clickAt(r, 5);          // "tiếng| hoc": the user clicks after the first word
        r.s.setKeyAfterPause(false);  // the key comes right after
        r.s.setKeyAfterPointer(sawClick != 0);
        r.key('f');
        // Either way the key goes as typed: no re-edit so soon after a key.
        CHECK_EQ(utf16ToUtf8(r.doc.page.text), std::string("tiếngf hoc"));
        if (sawClick) {
            CHECK(!r.s.prefersComposition());
            CHECK(!r.s.asyncStoreLagged());
            CHECK(!r.s.takeAsyncLagNews());  // nothing for the TIP to count
            // The field goes on in place.
            clickAt(r, r.doc.page.text.size());
            r.s.setKeyAfterPointer(true);
            CHECK_EQ(r.type(" vieetj"), std::string("tiếngf hoc việt"));
            CHECK(!r.s.asyncStoreLagged());
        } else {
            // No button seen (touch, pen, a page script): the old caution stands.
            CHECK(r.s.asyncStoreLagged());
            CHECK(r.s.takeAsyncLagNews());
        }
    }
}

TEST(chromium_store_issue225_a_click_does_not_hide_a_store_that_really_lags) {
    // The click excuses ONE key. A store that never catches up is found out at the next.
    ChromeRig r(1000);
    r.key('v');
    r.s.setKeyAfterPointer(true);
    r.key('i');
    CHECK(!r.s.asyncStoreLagged());
    r.type("eetj");
    CHECK(r.s.asyncStoreLagged());
    CHECK(r.s.takeAsyncLagNews());
    CHECK(noLetterLost(r.doc.page.text, "việt"));
}

TEST(chromium_store_issue225_the_click_flag_ends_with_its_key) {
    ChromeRig r(0);
    r.s.setKeyAfterPointer(true);
    r.type("tieengs hoc");  // the flag was for 't' only
    clickAt(r, 5);
    r.s.setKeyAfterPause(false);
    r.key('f');  // no button reported for THIS key
    CHECK(r.s.asyncStoreLagged());
}

TEST(pointer_watch_reports_a_button_change_between_two_keys) {
    PointerWatch w;
    CHECK(!w.key(0));        // the first sample has nothing to differ from
    CHECK(!w.key(0));
    CHECK(w.key(0b000001));  // left pressed and released: its toggle bit flipped
    CHECK(!w.key(0b000001)); // once
    CHECK(w.key(0b001000));   // pressed again and still held: toggle back, down bit set
    // A click seen at the store's caret report, then undone by a second click before the
    // key (toggle back): still reported.
    PointerWatch d;
    CHECK(!d.key(0));
    d.sample(0b000001);
    d.sample(0);
    CHECK(d.key(0));
    CHECK(!d.key(0));
    // Right and middle buttons count too.
    PointerWatch m;
    CHECK(!m.key(0b000010));  // first sample
    CHECK(m.key(0b000110));
    CHECK(m.key(0b000100));
    // A sample before any key (the first report after focus) is not a click.
    PointerWatch f;
    f.sample(0b000001);
    CHECK(!f.key(0b000001));
}
