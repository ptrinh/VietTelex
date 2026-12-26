// settings_search.h — "Tìm cài đặt" (the box at the top of the Settings navigation column):
// which settings match what was typed. Pure and unit-tested; the texts come from
// app/src/settings_text.h, the window from app/src/settings_window.cpp. Nothing is indexed or
// kept: ~45 rows are compared when the box changes, only while the window is open.
#pragma once
#include <string>
#include <vector>

namespace vtx::app {

// Lower case, no Vietnamese tones or marks (đ -> d), punctuation as single spaces:
// "Khởi động cùng Windows" -> "khoi dong cung windows". Composed and decomposed text alike.
std::wstring foldForSearch(const std::wstring& s);

// The words of one setting, every field in every UI language (joined with a space).
struct SearchText {
    std::wstring title, keywords, description;
};
// 0 = no match. Every word typed must start some word of the setting; the better the place
// (title from its start > title > keywords > description), the higher.
int searchScore(const std::wstring& foldedQuery, const SearchText& folded);

// Indexes of the matches, best first, ties in the order given (page order). Matches in the
// caption alone count only when nothing matches by title or keyword.
std::vector<size_t> searchMatches(const std::wstring& query, const std::vector<SearchText>& texts);

}  // namespace vtx::app
