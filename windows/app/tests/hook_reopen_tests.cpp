// ⌫ re-open for the keyboard hook (core/hook_reopen.h): the hook's per-key glue around the
// TypingSession, replayed against a fake app screen that only the keys and the hook's
// injected edits change (nothing is ever read back, like SendInput).
#include <viettelex/vtx_engine.h>

#include <string>

#include "direct_policy.h"
#include "hook_reopen.h"
#include "keymap.h"
#include "session.h"
#include "settings.h"
#include "test.h"

using namespace vtx;
using namespace vtx::app;

namespace {

// An app's text field: text + caret. Keys the hook lets through are typed at the caret by
// the app; the hook's edits are VK_BACKs + Unicode text at the caret.
struct Screen {
    std::u16string text;
    size_t caret = 0;
    void insert(const std::u16string& t) {
        text.insert(caret, t);
        caret += t.size();
    }
    void backspace() {
        if (caret == 0) return;
        text.erase(caret - 1, 1);
        --caret;
    }
};

class InjectSink final : public TextSink {
public:
    explicit InjectSink(Screen& s) : s_(s) {}
    bool blind() override { return true; }
    std::u16string textBeforeCaret(int) override { return {}; }
    char16_t charAfterCaret() override { return 0; }
    bool hasSelection() override { return false; }
    bool replaceBeforeCaret(const std::u16string& expect, const std::u16string& insert) override {
        for (size_t i = 0; i < expect.size(); ++i) s_.backspace();
        s_.insert(insert);
        sent = true;
        return true;
    }
    bool compositionActive() override { return false; }
    bool setComposition(const std::u16string&, int, bool) override { return false; }
    void endComposition(const std::u16string&) override {}
    void endCompositionAsIs() override {}
    bool sent = false;

private:
    Screen& s_;
};

constexpr char kLeft = '\x01', kRight = '\x02', kHome = '\x03', kEnd = '\x04', kDelete = '\x05';
constexpr char kCtrlV = '\x06', kEnter = '\n', kTab = '\t', kEsc = '\x1b', kF2 = '\x07';

// The hook (hook_fallback.cpp keyboardProc / mouseProc / commands), minus Win32.
struct HookRig {
    Settings st;
    TypingSession s;
    ReopenTrail trail;
    Screen screen;
    bool english = false;  // Việt/Anh state of the foreground app
    int reopens = 0;
    bool injected = false;  // the last key made the hook send an edit (SendInput)

    explicit HookRig(bool vni = false) {
        st.vniMode = vni;
        configure();
        s.setOutputMode(OutputMode::InPlace);
    }
    void configure() {  // hook_fallback.cpp configureSession
        SessionOptions o;
        o.engineFlags = st.engineFlags() & ~static_cast<uint32_t>(VTX_RETRO_ENGLISH);
        o.autoRestore = st.autoRestore;
        o.reEditWord = false;
        o.shortcuts = &st.shortcuts;
        s.configure(o);
        trail.setEnabled(st.reEditWord);
        trail.invalidate();
    }
    // The app's own handling of a key that reached it.
    void appKey(const KeyInput& k, char c) {
        switch (k.kind) {
            case KeyKind::Char: screen.insert(std::u16string(1, static_cast<char16_t>(k.ch))); break;
            case KeyKind::Backspace: screen.backspace(); break;
            case KeyKind::Boundary:
                if (c == kEnter) screen.insert(u"\n");
                if (c == kTab) screen.insert(u"\t");
                break;
            case KeyKind::Navigation:
                if (c == kLeft && screen.caret) --screen.caret;
                if (c == kRight && screen.caret < screen.text.size()) ++screen.caret;
                if (c == kHome) screen.caret = 0;
                if (c == kEnd) screen.caret = screen.text.size();
                if (c == kDelete && screen.caret < screen.text.size()) screen.text.erase(screen.caret, 1);
                break;
            case KeyKind::Chord:
                if (c == kCtrlV) screen.insert(u"xyz");  // paste
                break;
            default: break;
        }
    }
    void send(const KeyInput& k, char c) {
        injected = false;
        if (k.kind == KeyKind::Modifier || k.kind == KeyKind::Other) {
            if (k.kind == KeyKind::Other) trail.invalidate();
            return;
        }
        if (!s.wordActive() && english) {  // not typed by us
            trail.invalidate();
            appKey(k, c);
            return;
        }
        switch (trail.before(k, s)) {
            case ReopenTrail::Before::Reopened:
                ++reopens;
                appKey(k, c);
                return;
            case ReopenTrail::Before::Popped:
                s.noteKeyPassedBy(k);
                appKey(k, c);
                return;
            case ReopenTrail::Before::Normal: break;
        }
        if (!s.wantsKey(k)) {
            s.noteKeyPassedBy(k);
            trail.after(k, s, false, false, false);
            appKey(k, c);
            return;
        }
        InjectSink sink(screen);
        const bool eaten = s.handleKey(k, sink);
        if (!eaten) appKey(k, c);  // passed, or replayed at the end of the batch
        trail.after(k, s, true, eaten, sink.sent);
        injected = sink.sent;
    }
    static KeyInput classify(char c) {
        KeyInput k;
        switch (c) {
            case '\b': k.kind = KeyKind::Backspace; break;
            case kEnter: case kTab: case kEsc: k.kind = KeyKind::Boundary; break;
            case kLeft: case kRight: case kHome: case kEnd: case kDelete: k.kind = KeyKind::Navigation; break;
            case kCtrlV: k.kind = KeyKind::Chord; break;
            case kF2: k.kind = KeyKind::Other; break;
            default: k.kind = KeyKind::Char; k.ch = static_cast<unsigned char>(c); break;
        }
        return k;
    }
    void key(char c) { send(classify(c), c); }
    // A key the hook lets through untouched (CallNextHookEx): only the app sees it.
    void passToApp(char c) { appKey(classify(c), c); }
    void type(const char* keys) {
        for (const char* p = keys; *p; ++p) key(*p);
    }
    // A modifier pressed and released alone.
    void modifier(uint32_t vkCode) {
        if (modifierDropsTrail(vkCode)) trail.invalidate();
    }
    // mouseProc: a click (caret somewhere else, here: where it was).
    void click() {
        s.reset();
        trail.invalidate();
    }
    // kCmdForeground / applyWanted: another window or field, back again.
    void focusChange() {
        trail.invalidate();
        s.resetContext();
    }
    // Someone else's injected key (LLKHF_INJECTED): passes, the word is dropped.
    void foreignInjected(char16_t c) {
        s.reset();
        trail.invalidate();
        screen.insert(std::u16string(1, c));
    }
    std::string text() const { return utf16ToUtf8(screen.text); }
};

// What the same keys give when typed fresh (no ⌫ trick): the reopened word must behave alike.
std::string fresh(const char* keys, bool vni = false) {
    HookRig r(vni);
    r.type(keys);
    return r.text();
}

}  // namespace

TEST(hook_reopen_separators) {
    for (char32_t c : {U' ', U'.', U',', U';', U':', U'!', U'?'}) CHECK(isTrailSeparator(c));
    for (char32_t c : {U'(', U')', U'"', U'\'', U'-', U'1', U'a', U'\n', U'\t', U'`', U'~', U'^'})
        CHECK(!isTrailSeparator(c));
    for (uint32_t v : {vk::Menu, vk::LMenu, vk::RMenu, vk::LWin, vk::RWin}) CHECK(modifierDropsTrail(v));
    for (uint32_t v : {vk::Shift, vk::LShift, vk::RShift, vk::Control, vk::LControl, vk::RControl, vk::Capital})
        CHECK(!modifierDropsTrail(v));
}

// "toan␣ ⌫ s" -> "toán": the ⌫ deletes the space (the app does it), the word is back in the
// engine, the tone key edits it.
TEST(hook_reopen_basic) {
    HookRig r;
    r.type("toan ");
    CHECK_EQ(r.text(), std::string("toan "));
    CHECK_EQ(r.trail.words(), 1);
    r.type("\b");
    CHECK_EQ(r.reopens, 1);
    CHECK_EQ(r.text(), std::string("toan"));
    CHECK(r.s.wordActive());
    r.type("s");
    CHECK_EQ(r.text(), std::string("toán"));
    // Keeps editing like a word never left: change the tone, commit again, reopen again.
    r.type("f");
    CHECK_EQ(r.text(), fresh("toansf"));
    r.type(" \bx ");
    CHECK_EQ(r.text(), fresh("toansfx "));
    CHECK_EQ(r.reopens, 2);
    // Plain letters after a reopen continue the word.
    HookRig l;
    l.type("vie \betj");
    CHECK_EQ(l.text(), fresh("vieetj"));
    CHECK_EQ(l.text(), std::string("việt"));
}

TEST(hook_reopen_after_space_and_punctuation) {
    HookRig r;
    r.type("toan, ");
    CHECK_EQ(r.trail.separatorsAfterLast(), 2);
    r.type("\b");  // deletes " ": still one separator after the word
    CHECK_EQ(r.reopens, 0);
    CHECK_EQ(r.text(), std::string("toan,"));
    r.type("\b");  // deletes ",": the word is back
    CHECK_EQ(r.reopens, 1);
    r.type("s");
    CHECK_EQ(r.text(), std::string("toán"));

    for (const char* keys : {"toan. \b\bs", "toan! \b\bs", "toan? \b\bs", "toan: \b\bs", "toan; \b\bs"}) {
        HookRig p;
        p.type(keys);
        CHECK_EQ(p.text(), std::string("toán"));
    }
    // A punctuation key right after the word, no space.
    HookRig q;
    q.type("toan.\bs");
    CHECK_EQ(q.text(), std::string("toán"));
    // More separators than the trail keeps: not followed.
    HookRig m;
    m.type("toan.... \b\b\b\b\bs");
    CHECK_EQ(m.reopens, 0);
    CHECK_EQ(m.text(), std::string("toans"));
    // A separator the trail does not follow (brackets, quotes: auto-paired / dead keys).
    for (const char* keys : {"toan( \b\bs", "toan\" \b\bs", "toan' \b\bs", "toan1 \b\bs"}) {
        HookRig n;
        n.type(keys);
        CHECK_EQ(n.reopens, 0);
        CHECK_EQ(n.text(), std::string("toans"));
    }
}

// ⌫ past the start of the reopened word walks into the word before it; past the first word
// the trail knows nothing more and ⌫ is a plain ⌫.
TEST(hook_reopen_backspace_past_word_start) {
    HookRig r;
    r.type("toan viet ");
    r.type("\b");  // reopens "viet"
    CHECK_EQ(r.reopens, 1);
    r.type("\b\b\b\b");  // erases it letter by letter
    CHECK_EQ(r.text(), std::string("toan "));
    CHECK(!r.s.wordActive());
    r.type("\b");  // the space after "toan": reopens it
    CHECK_EQ(r.reopens, 2);
    r.type("s");
    CHECK_EQ(r.text(), std::string("toán"));

    // Erase the first word too: what is before it is unknown — no more reopening.
    HookRig f;
    f.screen.insert(u"ab");  // text that was there before the hook saw anything
    f.type("toan ");
    f.type("\b\b\b\b\b");  // space (reopen), then n a o t
    CHECK_EQ(f.text(), std::string("ab"));
    f.type("\bs");  // a plain ⌫ deletes "b"
    CHECK_EQ(f.reopens, 1);
    CHECK_EQ(f.text(), std::string("as"));

    // Partly erased reopened word: same result as typing what is left.
    HookRig p;
    p.type("toan \b\bs");
    CHECK_EQ(p.text(), fresh("toas"));

    // A new word typed after the separator and erased again: back after the separator.
    HookRig n;
    n.type("toan ab\b\b\bs");
    CHECK_EQ(n.text(), std::string("toán"));
    CHECK_EQ(n.reopens, 1);

    // Only the last kMaxWords words are kept.
    HookRig w;
    w.type("mot hai ba bon ");
    CHECK_EQ(w.trail.words(), ReopenTrail::kMaxWords);
}

// #227 (macOS report, cross-checked here): Space a key too early, the tone key after it, both
// taken back, the tone key again. The trail already accounts for a word typed after the
// separator and erased again — pinned with the reported keys.
TEST(hook_reopen_issue227_stray_tone_key_after_space) {
    HookRig r;
    r.type("thaay s");
    CHECK_EQ(r.text(), std::string("thây s"));
    r.type("\b\b");
    CHECK_EQ(r.text(), std::string("thây"));
    CHECK_EQ(r.reopens, 1);
    r.type("s");
    CHECK_EQ(r.text(), std::string("thấy"));
    HookRig a;
    a.type("toan aa\b\bs");  // two keys, one character ("â"), one ⌫
    CHECK_EQ(a.text(), std::string("toán"));
    // Only one ⌫: the caret is still after the space, the tone key starts a word.
    HookRig o;
    o.type("thaay s\bs");
    CHECK_EQ(o.text(), std::string("thây s"));
    CHECK_EQ(o.reopens, 0);
    // A click in between: plain ⌫, plain letter.
    HookRig c;
    c.type("thaay s\b");
    c.click();
    c.type("\bs");
    CHECK_EQ(c.text(), std::string("thâys"));
    CHECK_EQ(c.reopens, 0);
}

// Each uncertain event in between drops the trail: the ⌫ is a plain ⌫, the tone key a
// letter ("toans"), never an edit of characters the hook can no longer vouch for.
TEST(hook_reopen_invalidated_by_uncertainty) {
    struct Case {
        const char* name;
        void (*between)(HookRig&);
        const char* want;
    };
    const Case cases[] = {
        {"click", [](HookRig& r) { r.click(); }, "toans"},
        {"left+right arrows", [](HookRig& r) { r.type("\x01\x02"); }, "toans"},
        {"home+end", [](HookRig& r) { r.type("\x03\x04"); }, "toans"},
        {"delete key", [](HookRig& r) { r.type("\x05"); }, "toans"},
        {"focus change", [](HookRig& r) { r.focusChange(); }, "toans"},
        {"enter", [](HookRig& r) { r.type("\n\b"); }, "toans"},
        {"tab", [](HookRig& r) { r.type("\t\b"); }, "toans"},
        {"esc", [](HookRig& r) { r.type("\x1b"); }, "toans"},
        {"paste (ctrl+v)", [](HookRig& r) { r.type("\x06\b\b\b"); }, "toans"},
        {"alt alone", [](HookRig& r) { r.modifier(vk::LMenu); }, "toans"},
        {"win alone (start, win+space)", [](HookRig& r) { r.modifier(vk::LWin); }, "toans"},
        {"other key (F2)", [](HookRig& r) { r.type("\x07"); }, "toans"},
        {"foreign injected key", [](HookRig& r) { r.foreignInjected(u'q'); r.screen.backspace(); }, "toans"},
        {"english mode keys", [](HookRig& r) { r.english = true; r.type("x\b"); r.english = false; }, "toans"},
        {"settings change", [](HookRig& r) { r.configure(); }, "toans"},
    };
    for (const Case& c : cases) {
        HookRig r;
        r.type("toan ");
        c.between(r);
        r.type("\bs");
        if (r.text() != c.want) std::printf("  case: %s\n", c.name);
        CHECK_EQ(r.text(), std::string(c.want));
        CHECK_EQ(r.reopens, 0);
    }
    // Shift / Ctrl / Caps Lock alone keep it (Shift is how "!" "?" are typed).
    HookRig k;
    k.type("toan ");
    k.modifier(vk::LShift);
    k.modifier(vk::LControl);
    k.modifier(vk::Capital);
    k.type("\bs");
    CHECK_EQ(k.text(), std::string("toán"));
    // English mode toggled and back without typing anything: nothing changed, still reopens.
    HookRig e;
    e.type("toan ");
    e.english = true;
    e.english = false;
    e.type("\bs");
    CHECK_EQ(e.text(), std::string("toán"));
    // "Sửa dấu từ đã gõ" off: never.
    HookRig off;
    off.st.reEditWord = false;
    off.configure();
    off.type("toan \bs");
    CHECK_EQ(off.text(), std::string("toans"));
    CHECK_EQ(off.reopens, 0);
    CHECK(!off.trail.enabled());
}

// Words whose screen text is not what their keys compose (English restore, shortcut
// expansion) are never reopened.
TEST(hook_reopen_only_composed_words) {
    HookRig g;
    g.type("dduoc ");  // not a syllable: restored to the keys at the space
    CHECK_EQ(g.text(), std::string("dduoc "));
    g.type("\bs");
    CHECK_EQ(g.reopens, 0);
    CHECK_EQ(g.text(), std::string("dduocs"));
    // A word the engine already shows as typed while composing (eager English restore) IS
    // its keys' composition: reopening it gives what typing on would have.
    HookRig e;
    e.type("google \bs");
    CHECK_EQ(e.text(), fresh("googles"));
    HookRig k;
    k.st.shortcuts[u"ko"] = u"không";
    k.configure();
    k.type("ko ");
    CHECK_EQ(k.text(), std::string("không "));
    k.type("\bs");
    CHECK_EQ(k.reopens, 0);
    CHECK_EQ(k.text(), std::string("khôngs"));
}

TEST(hook_reopen_vni) {
    HookRig r(true);
    r.type("toan \b1");
    CHECK_EQ(r.reopens, 1);
    CHECK_EQ(r.text(), std::string("toán"));
    HookRig p(true);
    p.type("chao, \b\b2");
    CHECK_EQ(p.text(), fresh("chao2", true));
    CHECK_EQ(p.text(), std::string("chào"));
    // Not a syllable yet ("viêt" needs its tone): restored to the keys, never reopened.
    HookRig v(true);
    v.type("vie6t \b5");
    CHECK_EQ(v.reopens, 0);
    CHECK_EQ(v.text(), std::string("vie6t5"));
    // Walk back over two words.
    HookRig w(true);
    w.type("toan viet ");
    w.type("\b\b\b\b\b\b1");
    CHECK_EQ(w.reopens, 2);
    CHECK_EQ(w.text(), std::string("toán"));
    // Change the tone of the reopened word.
    HookRig t(true);
    t.type("toan1 \b2");
    CHECK_EQ(t.text(), fresh("toan12", true));
    // Invalidation works the same.
    HookRig c(true);
    c.type("toan ");
    c.click();
    c.type("\b1");
    CHECK_EQ(c.text(), std::string("toan1"));
}

// 2026-11 audit (portable build): "ba" in Notepad, Win, "w" in Start search typed one
// backspace + "ă" into the search box — kCmdForeground kept the word when the hook was
// already installed for the old window. Another window now drops the word and the context.
TEST(hook_foreground_switch_between_hooked_windows_starts_a_new_word) {
    const uintptr_t notepad = 0x1010, search = 0x2020;
    for (int fixed = 0; fixed < 2; ++fixed) {
        HookRig r;
        r.type("ba");
        CHECK_EQ(r.text(), std::string("ba"));
        r.modifier(0x5B);  // VK_LWIN
        const ForegroundUpdate up = foregroundUpdate(notepad, true, search);
        CHECK(up.resetWord && !up.keepArming);
        r.screen = Screen();  // the Start search box: empty
        if (fixed) {          // hook_fallback.cpp kCmdForeground
            r.s.reset();
            r.trail.invalidate();
            r.s.resetContext();
        }
        r.type("w");
        // Fixed: "w" starts a new word there (Telex: ư). The old bug: "ba" went on, the
        // hook sent backspaces + "ă" into the search box.
        if (fixed) CHECK_EQ(r.text(), std::string("ư"));
        else CHECK(r.text().find("ă") != std::string::npos);
    }
    // The same window (a mid-focus re-publish, a TIP handover): keep its state.
    const ForegroundUpdate same = foregroundUpdate(notepad, true, notepad);
    CHECK(!same.resetWord && same.keepArming);
    // Not hooked before: no arming to keep, nothing to drop in that window.
    const ForegroundUpdate first = foregroundUpdate(notepad, false, notepad);
    CHECK(!first.resetWord && !first.keepArming);
    CHECK(foregroundUpdate(0, false, notepad).resetWord);
}

// ---- #225 (portable): the hook's window is not the window in front ------------------------
// Field log (2.0.3, 2.0.5): after a quick taskbar -> browser switch the log says "-> hook",
// then EVERY edit is "foreground changed before injection: edit dropped" until the next
// foreground change; "pha62n" stays as typed. The hook thread held a window that was not
// the one in front and nothing ever put it right. keyboardProc's foreground checks and the
// settle check around the rig: `heal` = the fix (the hook asks for the real window to be
// evaluated, direct_policy.h ForegroundResync); without it, the behaviour up to 2.0.6.
namespace {
struct FrontRig {
    HookRig r{true};  // VNI, as in the report
    uintptr_t hookWindow = 0, front = 0;
    bool heal = true;
    ForegroundResync resync;
    HookArming arming;
    uint32_t now = 1000;
    int asks = 0, dropped = 0;

    // A foreground update just reached the hook thread: `hook` is its window, `inFront` the
    // window really in front.
    FrontRig(uintptr_t hook, uintptr_t inFront, bool fix) : hookWindow(hook), front(inFront), heal(fix) {
        arming.engaged(true);  // a foreground change: armed at once
        resync.foregroundChanged();
    }
    void ask() {
        if (heal && resync.ask(front, hookWindow, now)) ++asks;
    }
    // kSettleTimer: some time after the update, before the user types.
    void settle() {
        now += kForegroundSettleMs[0];
        ask();
    }
    void key(char c) {
        now += 100;
        const bool boundary = c == ' ' || c == kEnter;
        resync.key(boundary);
        // No word in progress: the hook's window must be the one in front.
        if (heal && !r.s.wordActive() && ForegroundResync::differs(front, hookWindow)) {
            ask();
            r.click();  // dropWord
            if (!boundary) arming.engaged(false);  // a letter went by unseen
            r.passToApp(c);
            return;
        }
        if (!arming.key(boundary)) {  // engaged mid-word: nothing until a boundary
            r.trail.invalidate();
            r.passToApp(c);
            return;
        }
        const Screen before = r.screen;
        r.key(c);
        if (!r.injected) return;
        if (injectionAllowed(front, hookWindow, false)) return;
        // The edit is for another window: never sent. The key goes through, the word is reset.
        r.screen = before;
        ++dropped;
        r.click();
        r.passToApp(c);
        ask();
    }
    void type(const char* keys) {
        for (const char* p = keys; *p; ++p) key(*p);
    }
    // The UI thread answers (hookForegroundResync -> kCmdForeground, marked as a resync): the
    // window in front is the hook's now; another window = the word and the context go.
    void answer() {
        if (hookWindow != front) {
            r.click();
            r.focusChange();
            arming.engaged(false);  // not a foreground change: a word may be half typed there
            if (resync.typesAtOnce()) arming.armNow();
        }
        hookWindow = front;
    }
    std::string text() const { return r.text(); }
};
}  // namespace

TEST(hook_window_not_in_front_heals_itself) {
    const uintptr_t passing = 0x10488, browser = 0x30a12;
    const std::string word = fresh("pha62n ", true);
    CHECK_EQ(word, std::string("phần "));

    // Up to 2.0.6: every edit dropped, word after word, for as long as the user stays there.
    FrontRig old(passing, browser, false);
    old.settle();
    old.type("pha62n pha62n pha62n ");
    CHECK_EQ(old.text(), std::string("pha62n pha62n pha62n "));
    CHECK(old.dropped >= 3);  // each word's first edit; the rest of the word is then plain keys
    CHECK_EQ(old.asks, 0);

    // Fixed, the usual case: the check after the update sees it before the first key — the
    // answer finds nothing mid-word, the first word is typed.
    FrontRig s(passing, browser, true);
    s.settle();
    CHECK_EQ(s.asks, 1);
    s.answer();
    s.type("pha62n pha62n ");
    CHECK_EQ(s.text(), word + word);
    CHECK_EQ(s.dropped, 0);
    CHECK_EQ(s.asks, 1);

    // A letter typed before that check: the key asks; its word stays as typed (the engine
    // never saw its first letter — typing the rest could mark the wrong letter), the next
    // word is typed.
    FrontRig a(passing, browser, true);
    a.type("p");
    CHECK_EQ(a.asks, 1);
    a.answer();
    a.type("ha62n pha62n ");
    CHECK_EQ(a.text(), "pha62n " + word);
    CHECK_EQ(a.dropped, 0);
    CHECK_EQ(a.asks, 1);

    // A boundary first (space, Enter): nothing is mid-word, the first word is typed.
    FrontRig b(passing, browser, true);
    b.type("\n");
    b.answer();
    b.type("pha62n ");
    CHECK_EQ(b.text(), "\n" + word);

    // The UI thread is busy (no answer yet): keys go through as typed, one request, no edit
    // for the wrong window — then typed from the first boundary after the answer.
    FrontRig c(passing, browser, true);
    c.type("pha62n pha");
    CHECK_EQ(c.asks, 1);
    CHECK_EQ(c.dropped, 0);
    c.answer();
    c.type("62n pha62n ");
    CHECK_EQ(c.text(), "pha62n pha62n " + word);

    // The window in front for a moment only was the hook's again when the answer came (an
    // activation on its way): the letter that went by keeps its word as typed all the same.
    FrontRig t(browser, passing, true);
    t.type("p");
    t.front = browser;
    t.answer();
    t.type("ha62n pha62n ");
    CHECK_EQ(t.text(), "pha62n " + word);

    // The foreground changed under a word in progress (no update reached the hook): the edit
    // for the old window's word is still never sent to the new one; the words after it are.
    FrontRig d(browser, browser, true);
    d.type("pha");
    d.front = passing;
    d.type("6");
    CHECK_EQ(d.dropped, 1);
    CHECK_EQ(d.asks, 1);
    CHECK_EQ(d.text(), std::string("pha6"));
    d.answer();
    d.type("2n pha62n ");
    CHECK_EQ(d.text(), "pha62n " + word);

    // Nothing wrong: nothing asked, nothing changed.
    FrontRig e(browser, browser, true);
    e.settle();
    e.type("pha62n pha62n ");
    CHECK_EQ(e.text(), word + word);
    CHECK_EQ(e.asks, 0);
}
