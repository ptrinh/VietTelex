// #225 (2026-12): the portable build (no TIP) in a Chromium address bar with an inline
// autocomplete suggestion showing. Field report, typed at a person's speed: VNI "tuoi6" ->
// "tuoôi", "tuoi3" -> "tuoỏi"; Telex "tuooir" -> "tuoổi" — the hook's first Backspace only
// removed the suggestion. The hook now guesses the address bar from the user's clicks and
// keys (omnibox_guess.h) and types there like the address bar the TIP hands over (#173).
#include <viettelex/vtx_engine.h>

#include <string>
#include <vector>

#include "direct_policy.h"
#include "keymap.h"
#include "omnibox_guess.h"
#include "session.h"
#include "settings.h"
#include "test.h"

using namespace vtx;
using namespace vtx::app;

namespace {

// A Chromium address bar: typing replaces the selected suggestion, Backspace with a
// suggestion removes only the suggestion (omnibox_direct_tests.cpp has the same model).
struct Bar {
    std::u16string typed, suggestion;
    std::vector<std::u16string> history;
    bool inlineSuggestions = true;  // false: a page field (no suggestion ever)
    bool refusesPlaceholder = false;  // a page field that drops U+202F (filter, full maxlength)
    void autocomplete() {
        suggestion.clear();
        if (!inlineSuggestions) return;
        for (const std::u16string& h : history)
            if (!typed.empty() && h.size() > typed.size() && h.compare(0, typed.size(), typed) == 0) {
                suggestion = h.substr(typed.size());
                return;
            }
    }
    void typeChar(char16_t c) {
        if (c == kAutocompletePlaceholder && refusesPlaceholder) return;
        suggestion.clear();
        typed.push_back(c);
        autocomplete();
    }
    void backspace() {
        if (!suggestion.empty()) {
            suggestion.clear();
            return;
        }
        if (!typed.empty()) typed.pop_back();
    }
};

class Sink final : public TextSink {
public:
    explicit Sink(bool addressBar) : addressBar_(addressBar) {}
    bool blind() override { return true; }
    std::u16string textBeforeCaret(int) override { return {}; }
    char16_t charAfterCaret() override { return 0; }
    bool hasSelection() override { return false; }
    bool replaceBeforeCaret(const std::u16string& expect, const std::u16string& insert) override {
        const std::vector<DirectKeyEvent> ev =
            directEditEvents(static_cast<unsigned>(expect.size()), insert, addressBar_);
        batch.insert(batch.end(), ev.begin(), ev.end());
        return true;
    }
    bool compositionActive() override { return false; }
    bool setComposition(const std::u16string&, int, bool) override { return false; }
    void endComposition(const std::u16string&) override {}
    void endCompositionAsIs() override {}
    std::vector<DirectKeyEvent> batch;

private:
    bool addressBar_;
};

// The hook with no TIP behind it (hook_fallback.cpp keyboardProc, the parts that matter
// here) over a browser window: toolbar strip on top, web content below.
struct PortableRig {
    Settings st;
    TypingSession s;
    OmniboxGuess guess;
    Bar bar;   // the address bar
    Bar page;  // a field in the page
    bool focusInBar = false;
    // Screen layout, in pixels: window 1000 x 800 at (100, 50); content starts 90 px down.
    PxRect window{100, 50, 1100, 850};
    PxRect content[1] = {{100, 140, 1100, 850}};

    explicit PortableRig(bool vni) {
        st.vniMode = vni;
        SessionOptions o;  // hook_fallback.cpp configureSession
        o.engineFlags = st.engineFlags() & ~static_cast<uint32_t>(VTX_RETRO_ENGLISH);
        o.autoRestore = st.autoRestore;
        o.reEditWord = false;
        o.shortcuts = &st.shortcuts;
        s.configure(o);
        s.setOutputMode(OutputMode::InPlace);
        bar.history = {u"tuoitre.vn", u"thế giới"};
        page.inlineSuggestions = false;
    }
    Bar& field() { return focusInBar ? bar : page; }
    // mouseProc: a press at `p`; `ibeam`: the pointer the browser shows there.
    void click(Px p, bool ibeam) {
        s.caretMoved();
        guess.press(onBrowserUi(window, content, 1, p), ibeam, p);
        // The browser's side: a click on the address bar focuses it, one in the page leaves it.
        if (content[0].has(p)) focusInBar = false;
        else if (ibeam) focusInBar = true;
    }
    void clickAddressBar() { click({400, 110}, true); }
    void clickPage() { click({400, 400}, true); }  // a page text field shows the I-beam too
    // keyboardProc for a key the session may want.
    void key(char c) {
        Modifiers m;
        const uint32_t vkCode = c == '\b'   ? vk::Back
                                : c == '\n' ? vk::Return
                                : (c >= 'a' && c <= 'z') ? static_cast<uint32_t>(c - 'a' + 'A')
                                                         : static_cast<uint32_t>(c);
        guess.key(omniboxKeyEffect(vkCode, m), true);
        KeyInput k = classifyKey(vkCode, m);
        Bar& f = field();
        if (k.kind == KeyKind::Backspace && userBackspaceDropsWord(guess.on())) {
            s.caretMoved();
            f.backspace();
            return;
        }
        Sink sink(guess.on());
        bool eaten = false;
        if (!s.wantsKey(k)) s.noteKeyPassedBy(k);
        else eaten = s.handleKey(k, sink);
        if (!eaten && k.kind == KeyKind::Char) {
            const std::vector<DirectKeyEvent> ev = directEditEvents(0, std::u16string(1, static_cast<char16_t>(k.ch)));
            sink.batch.insert(sink.batch.end(), ev.begin(), ev.end());
        }
        if (!eaten && k.kind == KeyKind::Backspace) f.backspace();
        if (k.kind == KeyKind::Boundary && c == '\n') focusInBar = false;  // Enter: the page loads
        for (const DirectKeyEvent& e : sink.batch) {
            if (e.up) continue;
            if (e.unicode) f.typeChar(static_cast<char16_t>(e.unit));
            else if (e.vk == kVkBack) f.backspace();
        }
    }
    void type(const char* keys) {
        for (; *keys; ++keys) key(*keys);
    }
    std::string barText() const { return utf16ToUtf8(bar.typed); }
    std::string pageText() const { return utf16ToUtf8(page.typed); }
};

}  // namespace

TEST(issue225_portable_address_bar_report_reproduced_and_fixed) {
    struct Case {
        bool vni;
        const char* keys;
        const char* want;
        const char* wasWrong;
    };
    const Case cases[] = {
        {true, "tuoi6", "tuôi", "tuoôi"},
        {true, "tuoi3", "tuỏi", "tuoỏi"},
        {false, "tuooir", "tuổi", "tuoổi"},
    };
    for (const Case& c : cases) {
        // Before: the hook did not know the field (the guess never on).
        PortableRig old(c.vni);
        old.focusInBar = true;
        old.type(c.keys);
        CHECK_EQ(old.barText(), std::string(c.wasWrong));  // exactly the reported text
        // Now: the user clicked the address bar (text pointer, on the browser's own UI).
        PortableRig r(c.vni);
        r.clickAddressBar();
        CHECK(r.guess.on());
        r.type(c.keys);
        CHECK_EQ(r.barText(), std::string(c.want));
    }
}

TEST(issue225_address_bar_guess_leaves_page_fields_as_before) {
    // A click in the page: plain Backspaces, as ever — also in a field that refuses the
    // placeholder character.
    for (int refuses = 0; refuses < 2; ++refuses) {
        PortableRig r(false);
        r.page.refusesPlaceholder = refuses != 0;
        r.clickPage();
        CHECK(!r.guess.on());
        r.type("tuooir tre");
        CHECK_EQ(r.pageText(), std::string("tuổi tre"));
    }
    // Address bar, Enter (the page loads), then a page field: the guess ended at Enter.
    PortableRig r(false);
    r.page.refusesPlaceholder = true;
    r.clickAddressBar();
    r.type("tuooir");
    CHECK_EQ(r.barText(), std::string("tuổi"));
    r.key('\n');
    CHECK(!r.guess.on());
    r.type("vieetj");
    CHECK_EQ(r.pageText(), std::string("việt"));
    // Address bar, then a click in the page.
    PortableRig c(false);
    c.page.refusesPlaceholder = true;
    c.clickAddressBar();
    c.clickPage();
    CHECK(!c.guess.on());
    c.type("vieetj");
    CHECK_EQ(c.pageText(), std::string("việt"));
}

TEST(issue225_address_bar_guess_user_backspace_drops_the_word) {
    // Like the address bar the TIP hands over: the user's ⌫ may only remove the suggestion.
    PortableRig r(false);
    r.clickAddressBar();
    r.type("tuoi");
    CHECK(!r.bar.suggestion.empty());
    r.key('\b');
    CHECK_EQ(r.barText(), std::string("tuoi"));
    CHECK(!r.s.wordActive());
    CHECK(r.guess.on());  // still in the address bar
}

TEST(omnibox_guess_mouse_press) {
    const PxRect window{0, 0, 1000, 800};
    const PxRect content[2] = {{0, 90, 700, 800}, {700, 90, 1000, 800}};  // page + side panel
    CHECK(onBrowserUi(window, content, 2, {300, 60}));    // toolbar
    CHECK(!onBrowserUi(window, content, 2, {300, 300}));  // page
    CHECK(!onBrowserUi(window, content, 2, {800, 300}));  // side panel
    CHECK(!onBrowserUi(window, content, 2, {300, 900}));  // outside the window
    CHECK(!onBrowserUi(window, nullptr, 0, {300, 60}));   // no web content: not a browser window we know
    const PxRect none[1] = {{0, 0, 0, 0}};
    CHECK(!onBrowserUi(window, none, 1, {300, 60}));

    OmniboxGuess g;
    CHECK(!g.on());
    g.press(true, true, {300, 60});   // text pointer on the browser's own UI
    CHECK(g.on());
    g.press(true, false, {300, 20});  // a tab, a button
    CHECK(!g.on());
    g.press(true, true, {300, 60});
    g.press(false, true, {300, 300});  // a page text field: I-beam, but in the web content
    CHECK(!g.on());
    CHECK(!g.wantsPointer());
}

TEST(omnibox_guess_press_before_the_pointer_changed_is_judged_at_the_first_key) {
    // Pointer moved onto the address bar and pressed at once (or the press brought the
    // window to the front): the I-beam shows only after the browser handled it.
    OmniboxGuess g;
    g.press(true, false, {300, 60});
    CHECK(!g.on());
    CHECK(g.wantsPointer());
    g.pointerAtFirstKey(true, {302, 61});
    CHECK(g.on());
    CHECK(!g.wantsPointer());
    // Still an arrow at the first key (a tab was clicked): off.
    OmniboxGuess t;
    t.press(true, false, {300, 20});
    t.pointerAtFirstKey(false, {300, 20});
    CHECK(!t.on());
    // The pointer went elsewhere meanwhile (now over a page text field): off.
    OmniboxGuess m;
    m.press(true, false, {300, 60});
    m.pointerAtFirstKey(true, {300, 60 + OmniboxGuess::kPressSlopPx + 1});
    CHECK(!m.on());
    // Asked once: a later I-beam changes nothing.
    m.pointerAtFirstKey(true, {300, 60});
    CHECK(!m.on());
    // A key that leaves (Enter) before any pointer check ends the wait too.
    OmniboxGuess e;
    e.press(true, false, {300, 60});
    e.key(OmniboxKey::Leave, true);
    CHECK(!e.wantsPointer());
    // The press that activated the window: only a recent one.
    CHECK(pressActivatedWindow(1000, 1200, true));
    CHECK(pressActivatedWindow(1000, 1000 + kActivationPressMs, true));
    CHECK(!pressActivatedWindow(1000, 1001 + kActivationPressMs, true));
    CHECK(pressActivatedWindow(0xFFFFFF00u, 0x00000010u, true));  // tick count wrapped
    // Seen on the test machine: the press that closed a window lying over the browser's tab
    // strip was taken for the one that brought the browser to the front. It was on the other
    // window.
    CHECK(!pressActivatedWindow(1000, 1200, false));
}

TEST(omnibox_guess_keys) {
    Modifiers none, ctrl, alt, shift, ctrlShift, win, altGr;
    ctrl.ctrl = true;
    alt.alt = true;
    shift.shift = true;
    ctrlShift.ctrl = ctrlShift.shift = true;
    win.win = true;
    altGr.ctrl = altGr.alt = true;
    // Typing, editing, moving: stay.
    CHECK(omniboxKeyEffect('A', none) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect('6', none) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect('A', shift) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect(vk::Space, none) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect(vk::Back, none) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect(vk::Left, none) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect(vk::Down, none) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect(vk::Delete, none) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect(vk::Shift, none) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect(vk::LControl, none) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect(vk::Capital, none) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect('A', ctrl) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect('V', ctrl) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect('Z', ctrlShift) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect(vk::Left, ctrlShift) == OmniboxKey::Keep);
    CHECK(omniboxKeyEffect(vk::Back, ctrl) == OmniboxKey::Keep);
    // The address bar shortcuts.
    CHECK(omniboxKeyEffect('L', ctrl) == OmniboxKey::Focus);
    CHECK(omniboxKeyEffect('D', alt) == OmniboxKey::Focus);
    CHECK(omniboxKeyEffect('L', ctrlShift) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect('D', ctrl) == OmniboxKey::Leave);  // bookmark this page
    // Everything that may move the focus.
    CHECK(omniboxKeyEffect(vk::Return, none) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect(vk::Tab, none) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect(vk::Escape, none) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect(0x75 /* F6 */, none) == OmniboxKey::Leave);
    // Ctrl+T: the new tab starts in the address bar (seen on the test machine in Edge and
    // Cent Browser: "tuoi6" right after Ctrl+T still came out "tuoôi"). Ctrl+Shift+T reopens
    // a closed tab: its page gets the focus.
    CHECK(omniboxKeyEffect('T', ctrl) == OmniboxKey::Focus);
    CHECK(omniboxKeyEffect('T', ctrlShift) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect('T', alt) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect('N', ctrl) == OmniboxKey::Leave);  // another window: no evidence carried over
    CHECK(omniboxKeyEffect('W', ctrl) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect('F', ctrl) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect('K', ctrl) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect(vk::Tab, ctrl) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect(vk::Left, alt) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect(vk::Return, alt) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect('E', win) == OmniboxKey::Leave);
    CHECK(omniboxKeyEffect('L', altGr) == OmniboxKey::Leave);

    OmniboxGuess g;
    g.key(OmniboxKey::Focus, true);
    CHECK(g.on());
    g.key(OmniboxKey::Keep, false);
    CHECK(g.on());
    g.key(OmniboxKey::Leave, true);
    CHECK(!g.on());
    // Ctrl+L in a window with no toolbar strip (an installed web app, fullscreen): the key
    // went to the page.
    g.key(OmniboxKey::Focus, false);
    CHECK(!g.on());
    g.press(true, true, {1, 1});
    g.clear();  // another window in front
    CHECK(!g.on());
}

TEST(omnibox_guess_toolbar_strip) {
    const PxRect window{100, 50, 1100, 850};
    const PxRect tabbed[2] = {{100, 140, 800, 850}, {800, 150, 1100, 850}};
    CHECK_EQ(toolbarStripPx(window, tabbed, 2), 90L);
    const PxRect fullscreen[1] = {{100, 50, 1100, 850}};
    CHECK_EQ(toolbarStripPx(window, fullscreen, 1), 0L);
    CHECK_EQ(toolbarStripPx(window, nullptr, 0), 0L);
    CHECK(hasToolbarStrip(90, 96));
    CHECK(hasToolbarStrip(kMinToolbarStripDip, 96));
    CHECK(!hasToolbarStrip(kMinToolbarStripDip - 1, 96));
    CHECK(!hasToolbarStrip(40, 96));    // an installed web app's title bar
    CHECK(!hasToolbarStrip(80, 192));   // the same 40 DIP at 200 %
    CHECK(hasToolbarStrip(180, 192));
    CHECK(!hasToolbarStrip(90, 0));
    CHECK(isChromiumBrowserWindowClass("Chrome_WidgetWin_1"));
    CHECK(isChromiumBrowserWindowClass("Chrome_WidgetWin_0"));
    CHECK(!isChromiumBrowserWindowClass("Chrome_RenderWidgetHostHWND"));
    CHECK(!isChromiumBrowserWindowClass("MozillaWindowClass"));
    CHECK(!isChromiumBrowserWindowClass(""));
    CHECK(!isChromiumBrowserWindowClass(nullptr));
}
