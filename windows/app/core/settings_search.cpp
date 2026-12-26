#include "settings_search.h"

#include <algorithm>

#include "viettelex/text_tools.hpp"

namespace vtx::app {

std::wstring foldForSearch(const std::wstring& s) {
    std::u32string u;
    u.reserve(s.size());
    for (wchar_t c : s) u.push_back(static_cast<char32_t>(c));  // the UI's text and typing are BMP
    std::wstring out;
    bool gap = false;
    for (char32_t c : text::apply(text::Tool::Lower, text::stripDiacritics(u))) {
        const bool word = (c >= U'0' && c <= U'9') || (c >= U'a' && c <= U'z') || (c > 0x7F && c < 0x2000 && c != 0xA0);
        if (!word) {
            gap = !out.empty();
            continue;
        }
        if (gap) out.push_back(L' ');
        gap = false;
        out.push_back(static_cast<wchar_t>(c));
    }
    return out;
}

namespace {

// `word` starts one of the words of `text`; the position, or npos.
size_t wordStart(const std::wstring& text, const std::wstring& word) {
    for (size_t at = text.find(word); at != std::wstring::npos; at = text.find(word, at + 1))
        if (at == 0 || text[at - 1] == L' ') return at;
    return std::wstring::npos;
}

}  // namespace

int searchScore(const std::wstring& q, const SearchText& t) {
    if (q.empty()) return 0;
    int worst = 100;
    for (size_t a = 0; a < q.size();) {
        const size_t b = std::min(q.find(L' ', a), q.size());
        const std::wstring word = q.substr(a, b - a);
        const int score = wordStart(t.title, word) != std::wstring::npos         ? 3
                          : wordStart(t.keywords, word) != std::wstring::npos    ? 2
                          : wordStart(t.description, word) != std::wstring::npos ? 1
                                                                                 : 0;
        if (!score) return 0;
        worst = std::min(worst, score);
        a = b + 1;
    }
    // The whole phrase as typed, in the title / at its start.
    const size_t phrase = wordStart(t.title, q);
    if (phrase != std::wstring::npos) return phrase == 0 ? 5 : 4;
    return worst;
}

std::vector<size_t> searchMatches(const std::wstring& query, const std::vector<SearchText>& texts) {
    const std::wstring q = foldForSearch(query);
    std::vector<std::pair<int, size_t>> hits;
    for (size_t i = 0; i < texts.size(); ++i) {
        const SearchText f = {foldForSearch(texts[i].title), foldForSearch(texts[i].keywords),
                              foldForSearch(texts[i].description)};
        if (const int score = searchScore(q, f)) hits.push_back({score, i});
    }
    // Found by name or keyword: what only mentions the word in its caption is noise.
    int best = 0;
    for (const auto& h : hits) best = std::max(best, h.first);
    if (best > 1) hits.erase(std::remove_if(hits.begin(), hits.end(), [](const auto& h) { return h.first == 1; }), hits.end());
    std::stable_sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<size_t> out;
    for (const auto& h : hits) out.push_back(h.second);
    return out;
}

}  // namespace vtx::app
