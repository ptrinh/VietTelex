// tcvn3_sink.h — the TCVN3 (ABC) edge of a typing session (tcvn3.h): a TextSink in front of
// the real one. Everything the session writes is encoded, everything it reads is decoded, so
// the session itself works in (folded) Unicode whatever the field holds. One unit per letter
// both ways: counts and offsets pass through unchanged.
//
// TypingSession wraps the sink it is given itself (SessionOptions::tcvn3): the TIP's TSF
// sink, the hook's SendInput sink and the tests' fake document need no change.
#pragma once
#include "session.h"
#include "tcvn3.h"

namespace vtx {

class Tcvn3Sink final : public TextSink {
public:
    explicit Tcvn3Sink(TextSink& inner) : in_(inner) {}

    std::u16string textBeforeCaret(int max) override { return tcvn3::decode(in_.textBeforeCaret(max)); }
    char16_t charAfterCaret() override { return tcvn3::decodeUnit(in_.charAfterCaret()); }
    bool hasSelection() override { return in_.hasSelection(); }
    // `expect` is compared by the real sink in the field's own encoding: text the session
    // typed (or read through this sink) encodes back to exactly what is there. A Unicode
    // Vietnamese letter already in the field does not — the edit is refused, nothing changes.
    bool replaceBeforeCaret(const std::u16string& expect, const std::u16string& insert) override {
        return in_.replaceBeforeCaret(tcvn3::encode(expect), tcvn3::encode(insert));
    }
    bool compositionActive() override { return in_.compositionActive(); }
    bool setComposition(const std::u16string& text, int absorb, bool misspelled) override {
        return in_.setComposition(tcvn3::encode(text), absorb, misspelled);
    }
    void endComposition(const std::u16string& finalText) override { in_.endComposition(tcvn3::encode(finalText)); }
    void endCompositionAsIs() override { in_.endCompositionAsIs(); }
    bool canReadContext() override { return in_.canReadContext(); }
    bool blind() override { return in_.blind(); }
    bool reEditContext() override { return in_.reEditContext(); }
    bool compositionText(std::u16string& out) override {
        if (!in_.compositionText(out)) return false;
        tcvn3::decodeInPlace(out);
        return true;
    }
    AppView appTextEndsWith(const std::u16string& tail) override { return in_.appTextEndsWith(tcvn3::encode(tail)); }

private:
    TextSink& in_;
};

}  // namespace vtx
