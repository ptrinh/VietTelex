// #207, Edge address bar: re-editing a word already typed ("tieng| viet" + e s -> "tiếng viet")
// after an arrow, a click or a focus change. The address bar is typed by the hook (#173), which
// cannot read the field; 1.3.49 fixed web pages only (the TIP re-edits there), the address bar
// still gave "tiengé viet". Now the TIP publishes its view of the field around the caret,
// stamped with the input the browser was handling (ime/core/screen_view.h), and the hook
// re-edits from it at a word start when that stamp is its own last input.
//
// The rig replays hook_fallback.cpp keyboardProc / mouseProc over a model of the address bar
// (text + caret, the browser handling inputs in order, possibly late) and the TIP's OnEndEdit
// (text_service.cpp publishAddressBarView: the view written after each input the browser
// handled, stamped with that input's message time; our injected edits carry their own time).
#include <viettelex/vtx_engine.h>

#include <deque>
#include <map>
#include <string>
#include <vector>

#include "direct_policy.h"
#include "keymap.h"
#include "screen_view.h"
#include "session.h"
#include "settings.h"
#include "test.h"

using namespace vtx;

namespace {

// The window properties of the focus root (GetPropW / SetPropW).
struct Props {
    std::map<std::wstring, uint32_t> v;
    uint32_t get(const wchar_t* n) const {
        auto it = v.find(n);
        return it == v.end() ? 0 : it->second;
    }
    void set(const wchar_t* n, uint32_t x) { v[n] = x; }
};

// HookSink with the view (hook_fallback.cpp): blind, edits collected as DirectKeyEvents.
class ViewSink final : public TextSink {
public:
    const ScreenView* view = nullptr;
    std::vector<DirectKeyEvent> batch;
    bool blind() override { return true; }
    bool reEditContext() override { return view != nullptr; }
    std::u16string textBeforeCaret(int max) override {
        if (!view || max <= 0) return {};
        const std::u16string& b = view->before;
        return b.size() <= static_cast<size_t>(max) ? b : b.substr(b.size() - static_cast<size_t>(max));
    }
    char16_t charAfterCaret() override { return view ? view->after : 0; }
    bool hasSelection() override { return view && view->selection; }
    bool replaceBeforeCaret(const std::u16string& expect, const std::u16string& insert) override {
        const std::vector<DirectKeyEvent> ev = directEditEvents(static_cast<unsigned>(expect.size()), insert, true);
        batch.insert(batch.end(), ev.begin(), ev.end());
        return true;
    }
    bool compositionActive() override { return false; }
    bool setComposition(const std::u16string&, int, bool) override { return false; }
    void endComposition(const std::u16string&) override {}
    void endCompositionAsIs() override {}
};

enum class In { Char, Left, Right, End, ClickDown, ClickUp, Injected };
struct Input {
    In kind;
    uint32_t time;
    char16_t ch = 0;
    size_t pos = 0;                    // click position
    std::vector<DirectKeyEvent> batch;  // Injected
};

struct OmniboxRig {
    Settings st;
    TypingSession s;
    InputMoment input;
    Props props;
    uint32_t gen = 0;
    uint32_t clock = 1000;
    // The field (browser side).
    std::u16string text;
    size_t caret = 0;
    std::deque<Input> pending;  // inputs the browser has not handled yet
    bool tipPublishes = true;   // the TIP's view (reEditWord on / a TIP with #207)
    bool hookReadsView = true;  // the hook side of #207
    int reEdits = 0;

    OmniboxRig() {
        SessionOptions o;  // hook_fallback.cpp configureSession
        o.engineFlags = st.engineFlags() & ~static_cast<uint32_t>(VTX_RETRO_ENGLISH);
        o.autoRestore = st.autoRestore;
        o.reEditWord = false;
        o.shortcuts = &st.shortcuts;
        s.configure(o);
        s.setOutputMode(OutputMode::InPlace);
    }

    // ---- browser: handles one input, then the TIP's OnEndEdit publishes the view.
    void handle(const Input& in) {
        switch (in.kind) {
            case In::Char:
                text.insert(caret, 1, in.ch);
                ++caret;
                break;
            case In::Left:
                if (caret) --caret;
                break;
            case In::Right:
                if (caret < text.size()) ++caret;
                break;
            case In::End: caret = text.size(); break;
            case In::ClickDown: caret = in.pos < text.size() ? in.pos : text.size(); break;
            case In::ClickUp: return;  // no caret move: no OnEndEdit
            case In::Injected:
                for (const DirectKeyEvent& e : in.batch) {
                    if (e.up) continue;
                    if (e.unicode) {
                        text.insert(caret, 1, static_cast<char16_t>(e.unit));
                        ++caret;
                    } else if (e.vk == kVkBack && caret) {
                        text.erase(--caret, 1);
                    }
                }
                break;
        }
        if (!tipPublishes) return;
        ScreenView v;
        const size_t from = caret > static_cast<size_t>(kScreenViewMaxBefore) ? caret - kScreenViewMaxBefore : 0;
        v.before = text.substr(from, caret - from);
        v.after = caret < text.size() ? text[caret] : 0;
        writeScreenView([this](const wchar_t* n, uint32_t x) { props.set(n, x); }, v, ++gen, in.time);
    }
    void deliver(Input in, bool late) {
        pending.push_back(std::move(in));
        if (!late) settle();
    }
    void settle() {
        while (!pending.empty()) {
            const Input in = pending.front();
            pending.pop_front();
            handle(in);
        }
    }

    // ---- hook: keyboardProc for a letter / space.
    void key(char c, bool late = false) {
        const uint32_t t = ++clock;
        const InputMoment before = input;
        input.key(t);
        KeyInput k;
        k.kind = KeyKind::Char;
        k.ch = static_cast<unsigned char>(c);
        ViewSink sink;
        ScreenView view;
        uint32_t stamp = 0;
        if (hookReadsView && !s.wordActive() &&
            readScreenView([this](const wchar_t* n) { return props.get(n); }, stamp, view) &&
            before.viewIsCurrent(stamp))
            sink.view = &view;
        bool eaten = false;
        if (!s.wantsKey(k)) s.noteKeyPassedBy(k);
        else eaten = s.handleKey(k, sink);
        if (sink.view && s.wordActive() && s.shown().size() > 1) ++reEdits;
        if (sink.batch.empty()) {
            if (!eaten) deliver({In::Char, t, static_cast<char16_t>(k.ch)}, late);
            return;
        }
        if (!eaten) {  // replayed after the edits
            const std::vector<DirectKeyEvent> ev = directEditEvents(0, std::u16string(1, static_cast<char16_t>(k.ch)));
            sink.batch.insert(sink.batch.end(), ev.begin(), ev.end());
        }
        Input inj{In::Injected, ++clock};
        inj.batch = sink.batch;
        deliver(std::move(inj), late);
    }
    void type(const char* keys) {
        for (const char* p = keys; *p; ++p) key(*p);
    }
    void nav(In kind, bool late = false) {
        const uint32_t t = ++clock;
        input.key(t);
        KeyInput k;
        k.kind = KeyKind::Navigation;
        ViewSink sink;
        if (!s.wantsKey(k)) s.noteKeyPassedBy(k);
        else s.handleKey(k, sink);
        deliver({kind, t}, late);
    }
    void click(size_t pos) {
        const uint32_t down = ++clock;
        input.buttonDown(down);
        s.reset();  // mouseProc dropWord
        Input in{In::ClickDown, down};
        in.pos = pos;
        deliver(in, false);
        const uint32_t up = ++clock;
        input.buttonUp(up);
        deliver({In::ClickUp, up}, false);
    }
    // A focus change and back: the TIP released the hook, offered it again at the first caret
    // move (offerAddressBarEarly); the hook engaged after it — nothing seen since.
    void refocusWithClick(size_t pos) {
        s.resetContext();
        input.reset();
        Input in{In::ClickDown, ++clock};
        in.pos = pos;
        handle(in);  // the click reached the browser before the hook was in (no mouse hook)
        input.reset();  // kCmdForeground: engaged mid-focus
    }
    std::string shown() const { return utf16ToUtf8(text); }
};

}  // namespace

TEST(screen_view_round_trips_through_32_bit_props) {
    ScreenView v;
    v.before = u"tiếng Việt";
    v.after = u' ';
    v.selection = true;
    const ScreenViewProps p = encodeScreenView(v, 5);
    ScreenView back;
    CHECK(decodeScreenView(p, back));
    CHECK(back == v);
    // Longer than 13 units: the last 13 (tryReEdit reads kMaxReEditWord + 1).
    v.before = u"https://example.com/abc";
    v.selection = false;
    v.after = 0;
    CHECK(decodeScreenView(encodeScreenView(v, 6), back));
    CHECK_EQ(utf16ToUtf8(back.before), std::string("ample.com/abc"));
    CHECK_EQ(back.before.size(), static_cast<size_t>(kScreenViewMaxBefore));
    CHECK(back.after == 0);
    // Empty view (caret at the start of the field).
    CHECK(decodeScreenView(encodeScreenView(ScreenView(), 7), back));
    CHECK(back.before.empty());
}

TEST(screen_view_read_rejects_a_torn_or_missing_write) {
    Props props;
    ScreenView v, out;
    uint32_t stamp = 0;
    CHECK(!readScreenView([&](const wchar_t* n) { return props.get(n); }, stamp, out));  // none
    v.before = u"tieng";
    writeScreenView([&](const wchar_t* n, uint32_t x) { props.set(n, x); }, v, 1, 4242);
    CHECK(readScreenView([&](const wchar_t* n) { return props.get(n); }, stamp, out));
    CHECK_EQ(stamp, 4242u);
    CHECK_EQ(utf16ToUtf8(out.before), std::string("tieng"));
    // The TIP writes again while the hook reads: after the hook read the first header, the
    // whole new view lands (new counter) -> the second header differs -> rejected.
    ScreenView w;
    w.before = u"viet";
    int reads = 0;
    CHECK(!readScreenView(
        [&](const wchar_t* n) {
            if (++reads == 3) writeScreenView([&](const wchar_t* m, uint32_t x) { props.set(m, x); }, w, 2, 4242);
            return props.get(n);
        },
        stamp, out));
    // Mid-write (stamp still 0 at the second read) -> rejected.
    reads = 0;
    CHECK(!readScreenView(
        [&](const wchar_t* n) {
            if (++reads == 3) props.set(kScreenViewStampProp, 0);
            return props.get(n);
        },
        stamp, out));
}

TEST(input_moment_takes_only_a_view_of_the_last_input) {
    InputMoment m;
    CHECK(!m.viewIsCurrent(0));
    CHECK(m.viewIsCurrent(77));  // nothing seen since the hook engaged: the TIP's latest view
    m.key(100);
    CHECK(m.viewIsCurrent(100));
    CHECK(!m.viewIsCurrent(99));  // made before the arrow was handled
    m.buttonDown(200);
    m.buttonUp(205);
    CHECK(m.viewIsCurrent(200));  // the press moved the caret
    CHECK(m.viewIsCurrent(205));  // the release did (select-all on a focusing click)
    CHECK(!m.viewIsCurrent(100));
    m.reset();
    CHECK(!m.seen());
    m.buttonUp(300);  // a release whose press came before the hook engaged
    CHECK(m.viewIsCurrent(300));
    CHECK(!m.viewIsCurrent(299));
}

// The report, before the fix: the hook starts a new word after the arrows.
TEST(omnibox_reedit_after_arrows_reproduces_the_report_without_the_view) {
    OmniboxRig r;
    r.hookReadsView = false;
    r.type("tieng viet");
    for (int i = 0; i < 5; ++i) r.nav(In::Left);
    r.type("es");
    CHECK_EQ(r.shown(), std::string("tiengé viet"));
}

TEST(omnibox_reedit_after_arrows) {
    OmniboxRig r;
    r.type("tieng viet");
    CHECK_EQ(r.shown(), std::string("tieng viet"));
    for (int i = 0; i < 5; ++i) r.nav(In::Left);
    r.type("es");
    CHECK_EQ(r.shown(), std::string("tiếng viet"));
    CHECK_EQ(r.reEdits, 1);
    // The word goes on as usual; a space ends it.
    r.nav(In::End);
    r.type("ej");
    CHECK_EQ(r.shown(), std::string("tiếng việt"));
}

TEST(omnibox_reedit_after_a_click) {
    OmniboxRig r;
    r.type("tieng viet");
    r.click(5);
    r.type("es");
    CHECK_EQ(r.shown(), std::string("tiếng viet"));
}

TEST(omnibox_reedit_after_switching_windows_and_clicking_back) {
    OmniboxRig r;
    r.type("tieng viet");
    r.refocusWithClick(5);
    r.type("es");
    CHECK_EQ(r.shown(), std::string("tiếng viet"));
}

TEST(omnibox_reedit_plain_word_without_suggestion) {
    OmniboxRig r;
    r.type("hoc");
    r.nav(In::Left);
    r.nav(In::Right);
    r.type("j");
    CHECK_EQ(r.shown(), std::string("học"));
    // a / e / o add the circumflex when the word stays Vietnamese (#169).
    OmniboxRig o;
    o.type("to");
    o.nav(In::Left);
    o.nav(In::Right);
    o.type("o");
    CHECK_EQ(o.shown(), std::string("tô"));
}

// The browser has not handled the arrows when the tone key reaches the hook: the view still
// shows the caret after "viet". Taking it would edit the wrong word; the key starts a new one.
TEST(omnibox_view_older_than_the_last_arrow_is_not_used) {
    OmniboxRig r;
    r.type("tieng viet");
    for (int i = 0; i < 5; ++i) r.nav(In::Left, true);
    r.key('s', true);
    r.settle();
    CHECK_EQ(r.reEdits, 0);
    CHECK_EQ(r.shown(), std::string("tiengs viet"));  // "viet" untouched
}

TEST(omnibox_no_reedit_inside_a_word_or_after_a_space) {
    OmniboxRig r;
    r.type("tieng viet");
    for (int i = 0; i < 7; ++i) r.nav(In::Left);  // tie|ng
    r.type("s");
    CHECK_EQ(r.shown(), std::string("ties" "ng viet"));
    OmniboxRig sp;
    sp.type("tieng viet");
    for (int i = 0; i < 4; ++i) sp.nav(In::Left);  // "tieng |viet"
    sp.type("s");
    CHECK_EQ(sp.shown(), std::string("tieng sviet"));
    CHECK_EQ(sp.reEdits, 0);
}

// "Sửa dấu từ đã gõ" off: the TIP publishes nothing — the old behaviour.
TEST(omnibox_reedit_off_publishes_nothing) {
    OmniboxRig r;
    r.tipPublishes = false;
    r.type("tieng viet");
    for (int i = 0; i < 5; ++i) r.nav(In::Left);
    r.type("es");
    CHECK_EQ(r.shown(), std::string("tiengé viet"));
}
