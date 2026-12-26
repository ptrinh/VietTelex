// "Gõ như người thật" cho phiên gõ TypingSession (docs/REGRESSION.md): phát lại
// TelexCore/Corpus/typing-scripts.tsv — kịch bản do bộ mô phỏng Swift sinh (gõ nhầm rồi sửa, ⌫ qua
// dấu cách, con trỏ nhảy, bật/tắt giữa câu…) — ở cả hai chế độ xuất chữ. Sau MỖI phím:
//   • chữ trước con trỏ đúng là từ phiên đang giữ;
//   • chữ ngoài vùng phím đó được phép đụng tới không đổi (từ đang gõ; sửa ngược / hoàn tác chỉ khi
//     phiên tự báo, và không bao giờ qua chỗ con trỏ nhảy lần cuối).
// Hết kịch bản: văn bản giống hệt engine Swift.
#include <cstdlib>
#include <fstream>
#include <vector>

#include "fake_document.h"
#include "session.h"
#include "settings.h"
#include "test.h"

using namespace vtx;
using vtx::test::FakeDocument;

namespace {

struct Person {
    Settings settings;
    TypingSession s;
    FakeDocument doc;
    bool vietnamese = true;
    size_t segment = 0;     // con trỏ nhảy tới đây lần cuối: sửa ngược không được qua
    size_t undoFrom = 0;    // đầu đoạn mà ⌫ kế tiếp được hoàn tác
    std::string broken;     // điều bị vi phạm đầu tiên

    Person(OutputMode m, const std::string& config, bool teencode) {
        settings.teencode = teencode;
        settings.vniMode = config == "vni";
        settings.contextualEnglish = config != "no-context";
        settings.retroactiveEnglish = config == "retro" || config == "retro-freq";
        settings.englishByFrequency = config == "freq" || config == "retro-freq";
        SessionOptions o;
        o.engineFlags = settings.engineFlags();
        o.autoRestore = settings.autoRestore;
        o.reEditWord = settings.reEditWord;
        o.retroOffer = retro::modeFor(settings.contextualEnglish, settings.retroactiveEnglish) == retro::Mode::Offer;
        s.setOutputMode(m);
        s.configure(o);
    }

    void fail(const std::string& what) {
        if (broken.empty()) broken = what;
    }

    size_t wordsBack(size_t from, int words) const {
        size_t i = from;
        for (int w = 0; w < words; ++w) {
            while (i > 0 && doc.text[i - 1] == u' ') --i;
            while (i > 0 && doc.text[i - 1] != u' ' && doc.text[i - 1] != u'\n') --i;
        }
        return i;
    }

    void send(const KeyInput& k) {
        const std::u16string before = doc.text;
        const size_t caret = doc.caret, tail = before.size() - caret;
        const bool active = s.wordActive(), undo = s.retroUndoArmed();
        size_t floor = active ? caret - s.shown().size() : caret;
        if (!active && k.kind == KeyKind::Backspace) floor = undo ? undoFrom : caret ? caret - 1 : 0;
        if (!active && k.kind == KeyKind::Char && k.ch < 0x80)
            while (floor > 0 && caret - floor < 12 && isWordCharForReEdit(before[floor - 1])) --floor;

        const bool wanted = s.wantsKey(k);
        if (!wanted) s.noteKeyPassedBy(k);
        const bool eaten = wanted && s.handleKey(k, doc);
        if (wanted && s.lastRetroWords() > 0) {
            const size_t phrase = wordsBack(doc.caret, 7);  // engine nhớ 6 từ + từ vừa chốt
            floor = phrase > segment ? phrase : segment;
        }
        if (s.retroUndoArmed()) undoFrom = floor;
        if (!eaten) {
            if (doc.comp) fail("phím tới app khi composition còn mở");
            switch (k.kind) {
                case KeyKind::Char: doc.appInsert(static_cast<char16_t>(k.ch)); break;
                case KeyKind::Backspace: doc.appBackspace(); break;
                case KeyKind::Boundary: doc.appInsert(u'\n'); break;
                default: break;
            }
        }
        if (doc.text.size() < tail || doc.text.compare(doc.text.size() - tail, tail, before, caret, tail) != 0)
            fail("chữ sau con trỏ bị đổi");
        if (doc.text.size() < floor || doc.text.compare(0, floor, before, 0, floor) != 0)
            fail("chữ trước vùng được phép bị đổi");
        if (doc.caret < segment) segment = doc.caret;
        checkWord();
    }

    void checkWord() {
        const std::u16string& w = s.shown();
        if (!s.wordActive() || w.empty()) return;
        if (doc.caret < w.size() || doc.text.compare(doc.caret - w.size(), w.size(), w) != 0)
            fail("màn hình khác từ phiên đang giữ");
    }

    // TIP: vùng chọn đổi mà không phải do mình ⇒ bỏ từ dở, chữ để nguyên.
    void moveCaret(size_t to) {
        if (doc.comp) doc.endCompositionAsIs();
        doc.caret = doc.anchor = to;
        if (vietnamese) s.reset();
        segment = to;
    }

    void arrows(int n, bool right) {
        for (int i = 0; i < n; ++i) {
            KeyInput k;
            k.kind = KeyKind::Navigation;
            if (vietnamese) send(k);
            if (right) moveCaret(doc.caret < doc.text.size() ? doc.caret + 1 : doc.caret);
            else moveCaret(doc.caret ? doc.caret - 1 : 0);
        }
    }

    void key(char32_t c) {
        KeyInput k;
        k.kind = KeyKind::Char;
        k.ch = c;
        if (vietnamese) send(k);
        else doc.appInsert(static_cast<char16_t>(c));
    }

    void action(const std::string& name, int n) {
        KeyInput k;
        if (name == "bs") {
            k.kind = KeyKind::Backspace;
            if (vietnamese) send(k);
            else doc.appBackspace();
        } else if (name == "enter") {
            k.kind = KeyKind::Boundary;
            if (vietnamese) send(k);
            else doc.appInsert(u'\n');
            segment = doc.caret;
        } else if (name == "left" || name == "right") {
            arrows(n, name == "right");
        } else if (name == "click") {
            const size_t end = doc.text.size(), back = static_cast<size_t>(n);
            moveCaret(back < end ? end - back : 0);
        } else if (name == "toggle") {
            if (vietnamese) s.flush(doc);
            else s.resetContext();
            vietnamese = !vietnamese;
            segment = doc.caret;
        } else {
            fail("không hiểu thao tác {" + name + "}");
        }
    }

    // Cú pháp của TypingEvent.text (Swift): ký tự để nguyên, thao tác trong ngoặc nhọn.
    void type(const std::u16string& script) {
        for (size_t i = 0; i < script.size() && broken.empty(); ++i) {
            if (script[i] != u'{') {
                key(script[i]);
            } else {
                const size_t close = script.find(u'}', i);
                if (close == std::u16string::npos) return fail("thiếu ngoặc đóng");
                const std::string body = utf16ToUtf8(script.substr(i + 1, close - i - 1));
                const size_t sp = body.find(' ');
                action(body.substr(0, sp), sp == std::string::npos ? 1 : std::atoi(body.c_str() + sp + 1));
                i = close;
            }
            if (!broken.empty())
                broken += " — sau: " + utf16ToUtf8(script.substr(0, i + 1)) + "\n    màn hình: " + utf16ToUtf8(doc.text);
        }
    }

    std::string text() const {
        std::string out;
        for (char c : utf16ToUtf8(doc.text)) {
            if (c == '\n') out += "{enter}";
            else out += c;
        }
        return out;
    }
};

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> out(1);
    for (char c : line) {
        if (c == '\t') out.emplace_back();
        else out.back() += c;
    }
    return out;
}

// Kịch bản mà phiên C++ ra khác engine Swift, có lý do. Khớp CHÍNH XÁC kết quả; dòng nào không còn
// xảy ra thì test fail — bỏ nó đi.
struct Known {
    const char* config;
    const char* got;
    const char* why;
    int seen;
};
Known known[] = {
    {"freq", "we hasd a really gôd time{enter}", "chủ đích: con trỏ giữa từ (ha|d) thì phiên C++ không sửa từ", 0},
    // "fo" + r = "for": phím không đổi chữ nào ⇒ phiên C++ coi "r" là từ mới (tryReEdit), macOS nhận
    // lại cả từ "for"; "those" ngay sau vì thế không có từ Anh đứng trước.
    {"retro", "what did you pay for thóe shoes{enter}", "chủ đích: phím không đổi dấu thì không nhận lại từ", 0},
};

void same(const char* keys, const char* want, const char* config = "default") {
    for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
        Person p(m, config, false);
        p.type(utf8ToUtf16(keys));
        CHECK_EQ(p.broken, std::string());
        CHECK_EQ(p.text(), std::string(want));
    }
}

}  // namespace

TEST(session_person_typing_scripts) {
    std::ifstream in(VTX_TYPING_SCRIPTS, std::ios::binary);
    CHECK(in.good());
    std::string line;
    int scripts = 0, wrong = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> f = split(line);
        CHECK_EQ(f.size(), size_t(4));
        if (f.size() != 4) return;
        ++scripts;
        for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
            Person p(m, f[0], f[1] == "1");
            p.type(utf8ToUtf16(f[2]));
            if (p.broken.empty()) {
                if (p.text() == f[3]) continue;
                bool expected = false;
                for (Known& k : known)
                    if (f[0] == k.config && p.text() == k.got) { ++k.seen; expected = true; }
                if (expected) continue;
            }
            if (++wrong > 10) continue;
            std::printf("  [%s, %s] %s\n    %s\n    got:  %s\n    want: %s\n", f[0].c_str(),
                        m == OutputMode::InPlace ? "in-place" : "composition", f[2].c_str(), p.broken.c_str(),
                        p.text().c_str(), f[3].c_str());
        }
    }
    CHECK(scripts > 300);
    CHECK_EQ(wrong, 0);
    for (const Known& k : known) {
        if (k.seen != 2) std::printf("  không còn gặp (sửa rồi, hoặc file kịch bản đã sinh lại): %s\n", k.got);
        CHECK_EQ(k.seen, 2);
    }
}

// Dòng mới, hoặc ⌫ đã xoá vào chữ đã chốt: từ Anh đứng trước không còn quyết từ sau (như macOS).
TEST(session_english_context_ends_at_backspace_and_enter) {
    same("tooi an d{bs}{bs}s ", "tôi án ");
    same("he{enter}is ", "he{enter}í ");
    same("he {enter}is ", "he {enter}í ");
    same("he is ", "he is ");
    same("he, is ", "he, is ");
    same("he i{bs}is ", "he is ");  // ⌫ trong từ đang gõ thì từ đứng trước vẫn thế
}

// Chung với engine Swift (PersonTypingTests).
TEST(session_backspace_keeps_what_the_word_is_glued_to) {
    same("my_va {bs}r ", "my_var ");
    same("my_v{bs}car ", "my_car ");
    same("100e{bs}W ", "100W ");
    same("va {bs}r ", "vả ");
    same("my v{bs}car ", "my cả ");
    same("_{bs}vaf ", "và ");
    same("a _v{bs}{bs}vaf ", "a và ");
    same("5{bs}tw ", "tư ");
    same("Thi {bs}s ", "This ", "freq");
}

TEST(session_english_context_does_not_follow_the_caret) {
    same("tooi he {click 3}is ", "tôi í he ");
    same("tooi he {left 3}is ", "tôi í he ");
    // The TIP hears nothing of a click made with no word in progress: the text before the caret
    // tells (checkContextWord).
    for (OutputMode m : {OutputMode::Composition, OutputMode::InPlace}) {
        Person p(m, "default", false);
        p.type(u"tooi he ");
        p.doc.caret = p.doc.anchor = 4;
        p.type(u"is ");
        CHECK_EQ(p.text(), std::string("tôi í he "));
        // The editor capitalized the word itself: still the same word, still English.
        Person q(m, "default", false);
        q.type(u"he ");
        q.doc.text[0] = u'H';
        q.type(u"is ");
        CHECK_EQ(q.text(), std::string("He is "));
    }
}
