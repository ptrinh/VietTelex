// "Chuyển mã" (core/charset_convert.h, GitHub #235): text between Unicode, TCVN3 (ABC) and
// VNI Windows — the tables against their published descriptions, every letter both ways,
// decomposed input, what passes through, the wrong source, and size.
#include <chrono>
#include <cstdio>
#include <initializer_list>

#include "charset_convert.h"
#include "tcvn3.h"
#include "test.h"

using namespace vtx;
using vtx::charset::Encoding;

namespace {

constexpr Encoding kUni = Encoding::Unicode, kTcvn = Encoding::Tcvn3, kVni = Encoding::VniWindows;
constexpr Encoding kAll[] = {kUni, kTcvn, kVni};

std::u16string conv(const std::u16string& s, Encoding from, Encoding to) { return charset::convert(s, from, to); }

std::u16string codes(std::initializer_list<int> units) {
    std::u16string s;
    for (int u : units) s.push_back(static_cast<char16_t>(u));
    return s;
}

// The 134 Vietnamese letters with a mark: 67 lowercase, their capitals in the same order.
const char16_t kLower[] = u"àảãáạăằẳẵắặâầẩẫấậđèẻẽéẹêềểễếệìỉĩíịòỏõóọôồổỗốộơờởỡớợùủũúụưừửữứựỳỷỹýỵ";
const char16_t kUpper[] = u"ÀẢÃÁẠĂẰẲẴẮẶÂẦẨẪẤẬĐÈẺẼÉẸÊỀỂỄẾỆÌỈĨÍỊÒỎÕÓỌÔỒỔỖỐỘƠỜỞỠỚỢÙỦŨÚỤƯỪỬỮỨỰỲỶỸÝỴ";
constexpr size_t kLetterCount = 67;

// VNI Windows, every letter: {Unicode, the one or two codes}. Written out from the decimal
// column "VNI ANSI (Win/Unix)" of the charset reference cited by the Wikipedia chart
// (core/charset_convert.cpp names both) — NOT from the converter: the two must agree.
struct VniEntry {
    char16_t letter;
    uint8_t code[2];
};
constexpr VniEntry kVniTable[] = {
    {0x00C1, {0x41, 0xD9}},  // Á
    {0x00C0, {0x41, 0xD8}},  // À
    {0x1EA2, {0x41, 0xDB}},  // Ả
    {0x00C3, {0x41, 0xD5}},  // Ã
    {0x1EA0, {0x41, 0xCF}},  // Ạ
    {0x0102, {0x41, 0xCA}},  // Ă
    {0x1EAE, {0x41, 0xC9}},  // Ắ
    {0x1EB0, {0x41, 0xC8}},  // Ằ
    {0x1EB2, {0x41, 0xDA}},  // Ẳ
    {0x1EB4, {0x41, 0xDC}},  // Ẵ
    {0x1EB6, {0x41, 0xCB}},  // Ặ
    {0x00C2, {0x41, 0xC2}},  // Â
    {0x1EA4, {0x41, 0xC1}},  // Ấ
    {0x1EA6, {0x41, 0xC0}},  // Ầ
    {0x1EA8, {0x41, 0xC5}},  // Ẩ
    {0x1EAA, {0x41, 0xC3}},  // Ẫ
    {0x1EAC, {0x41, 0xC4}},  // Ậ
    {0x0110, {0xD1, 0}},  // Đ
    {0x00C9, {0x45, 0xD9}},  // É
    {0x00C8, {0x45, 0xD8}},  // È
    {0x1EBA, {0x45, 0xDB}},  // Ẻ
    {0x1EBC, {0x45, 0xD5}},  // Ẽ
    {0x1EB8, {0x45, 0xCF}},  // Ẹ
    {0x00CA, {0x45, 0xC2}},  // Ê
    {0x1EBE, {0x45, 0xC1}},  // Ế
    {0x1EC0, {0x45, 0xC0}},  // Ề
    {0x1EC2, {0x45, 0xC5}},  // Ể
    {0x1EC4, {0x45, 0xC3}},  // Ễ
    {0x1EC6, {0x45, 0xC4}},  // Ệ
    {0x00CD, {0xCD, 0}},  // Í
    {0x00CC, {0xCC, 0}},  // Ì
    {0x1EC8, {0xC6, 0}},  // Ỉ
    {0x0128, {0xD3, 0}},  // Ĩ
    {0x1ECA, {0xD2, 0}},  // Ị
    {0x00D3, {0x4F, 0xD9}},  // Ó
    {0x00D2, {0x4F, 0xD8}},  // Ò
    {0x1ECE, {0x4F, 0xDB}},  // Ỏ
    {0x00D5, {0x4F, 0xD5}},  // Õ
    {0x1ECC, {0x4F, 0xCF}},  // Ọ
    {0x00D4, {0x4F, 0xC2}},  // Ô
    {0x1ED0, {0x4F, 0xC1}},  // Ố
    {0x1ED2, {0x4F, 0xC0}},  // Ồ
    {0x1ED4, {0x4F, 0xC5}},  // Ổ
    {0x1ED6, {0x4F, 0xC3}},  // Ỗ
    {0x1ED8, {0x4F, 0xC4}},  // Ộ
    {0x01A0, {0xD4, 0}},  // Ơ
    {0x1EDA, {0xD4, 0xD9}},  // Ớ
    {0x1EDC, {0xD4, 0xD8}},  // Ờ
    {0x1EDE, {0xD4, 0xDB}},  // Ở
    {0x1EE0, {0xD4, 0xD5}},  // Ỡ
    {0x1EE2, {0xD4, 0xCF}},  // Ợ
    {0x00DA, {0x55, 0xD9}},  // Ú
    {0x00D9, {0x55, 0xD8}},  // Ù
    {0x1EE6, {0x55, 0xDB}},  // Ủ
    {0x0168, {0x55, 0xD5}},  // Ũ
    {0x1EE4, {0x55, 0xCF}},  // Ụ
    {0x01AF, {0xD6, 0}},  // Ư
    {0x1EE8, {0xD6, 0xD9}},  // Ứ
    {0x1EEA, {0xD6, 0xD8}},  // Ừ
    {0x1EEC, {0xD6, 0xDB}},  // Ử
    {0x1EEE, {0xD6, 0xD5}},  // Ữ
    {0x1EF0, {0xD6, 0xCF}},  // Ự
    {0x00DD, {0x59, 0xD9}},  // Ý
    {0x1EF2, {0x59, 0xD8}},  // Ỳ
    {0x1EF6, {0x59, 0xDB}},  // Ỷ
    {0x1EF8, {0x59, 0xD5}},  // Ỹ
    {0x1EF4, {0x59, 0xCF}},  // Ỵ (the list prints it as CE)
    {0x00E1, {0x61, 0xF9}},  // á
    {0x00E0, {0x61, 0xF8}},  // à
    {0x1EA3, {0x61, 0xFB}},  // ả
    {0x00E3, {0x61, 0xF5}},  // ã
    {0x1EA1, {0x61, 0xEF}},  // ạ
    {0x0103, {0x61, 0xEA}},  // ă
    {0x1EAF, {0x61, 0xE9}},  // ắ
    {0x1EB1, {0x61, 0xE8}},  // ằ
    {0x1EB3, {0x61, 0xFA}},  // ẳ
    {0x1EB5, {0x61, 0xFC}},  // ẵ
    {0x1EB7, {0x61, 0xEB}},  // ặ
    {0x00E2, {0x61, 0xE2}},  // â
    {0x1EA5, {0x61, 0xE1}},  // ấ
    {0x1EA7, {0x61, 0xE0}},  // ầ
    {0x1EA9, {0x61, 0xE5}},  // ẩ
    {0x1EAB, {0x61, 0xE3}},  // ẫ
    {0x1EAD, {0x61, 0xE4}},  // ậ
    {0x0111, {0xF1, 0}},  // đ
    {0x00E9, {0x65, 0xF9}},  // é
    {0x00E8, {0x65, 0xF8}},  // è
    {0x1EBB, {0x65, 0xFB}},  // ẻ
    {0x1EBD, {0x65, 0xF5}},  // ẽ
    {0x1EB9, {0x65, 0xEF}},  // ẹ
    {0x00EA, {0x65, 0xE2}},  // ê
    {0x1EBF, {0x65, 0xE1}},  // ế
    {0x1EC1, {0x65, 0xE0}},  // ề
    {0x1EC3, {0x65, 0xE5}},  // ể
    {0x1EC5, {0x65, 0xE3}},  // ễ
    {0x1EC7, {0x65, 0xE4}},  // ệ
    {0x00ED, {0xED, 0}},  // í
    {0x00EC, {0xEC, 0}},  // ì
    {0x1EC9, {0xE6, 0}},  // ỉ
    {0x0129, {0xF3, 0}},  // ĩ
    {0x1ECB, {0xF2, 0}},  // ị
    {0x00F3, {0x6F, 0xF9}},  // ó
    {0x00F2, {0x6F, 0xF8}},  // ò
    {0x1ECF, {0x6F, 0xFB}},  // ỏ
    {0x00F5, {0x6F, 0xF5}},  // õ
    {0x1ECD, {0x6F, 0xEF}},  // ọ
    {0x00F4, {0x6F, 0xE2}},  // ô
    {0x1ED1, {0x6F, 0xE1}},  // ố
    {0x1ED3, {0x6F, 0xE0}},  // ồ
    {0x1ED5, {0x6F, 0xE5}},  // ổ
    {0x1ED7, {0x6F, 0xE3}},  // ỗ
    {0x1ED9, {0x6F, 0xE4}},  // ộ
    {0x01A1, {0xF4, 0}},  // ơ
    {0x1EDB, {0xF4, 0xF9}},  // ớ
    {0x1EDD, {0xF4, 0xF8}},  // ờ
    {0x1EDF, {0xF4, 0xFB}},  // ở
    {0x1EE1, {0xF4, 0xF5}},  // ỡ
    {0x1EE3, {0xF4, 0xEF}},  // ợ
    {0x00FA, {0x75, 0xF9}},  // ú
    {0x00F9, {0x75, 0xF8}},  // ù
    {0x1EE7, {0x75, 0xFB}},  // ủ
    {0x0169, {0x75, 0xF5}},  // ũ
    {0x1EE5, {0x75, 0xEF}},  // ụ
    {0x01B0, {0xF6, 0}},  // ư
    {0x1EE9, {0xF6, 0xF9}},  // ứ
    {0x1EEB, {0xF6, 0xF8}},  // ừ
    {0x1EED, {0xF6, 0xFB}},  // ử
    {0x1EEF, {0xF6, 0xF5}},  // ữ
    {0x1EF1, {0xF6, 0xEF}},  // ự
    {0x00FD, {0x79, 0xF9}},  // ý
    {0x1EF3, {0x79, 0xF8}},  // ỳ
    {0x1EF7, {0x79, 0xFB}},  // ỷ
    {0x1EF9, {0x79, 0xF5}},  // ỹ
    {0x1EF5, {0x79, 0xEF}},  // ỵ (the list prints it as EE)
};

// Canonical decomposition (NFD) of the 132 vowels with a mark, from the Unicode Character
// Database: {letter, base + combining marks in canonical order}.
struct NfdEntry {
    char16_t letter;
    char16_t nfd[3];
};
constexpr NfdEntry kNfd[] = {
    {0x00E0, {0x0061, 0x0300, 0}},  // à
    {0x1EA3, {0x0061, 0x0309, 0}},  // ả
    {0x00E3, {0x0061, 0x0303, 0}},  // ã
    {0x00E1, {0x0061, 0x0301, 0}},  // á
    {0x1EA1, {0x0061, 0x0323, 0}},  // ạ
    {0x0103, {0x0061, 0x0306, 0}},  // ă
    {0x1EB1, {0x0061, 0x0306, 0x0300}},  // ằ
    {0x1EB3, {0x0061, 0x0306, 0x0309}},  // ẳ
    {0x1EB5, {0x0061, 0x0306, 0x0303}},  // ẵ
    {0x1EAF, {0x0061, 0x0306, 0x0301}},  // ắ
    {0x1EB7, {0x0061, 0x0323, 0x0306}},  // ặ
    {0x00E2, {0x0061, 0x0302, 0}},  // â
    {0x1EA7, {0x0061, 0x0302, 0x0300}},  // ầ
    {0x1EA9, {0x0061, 0x0302, 0x0309}},  // ẩ
    {0x1EAB, {0x0061, 0x0302, 0x0303}},  // ẫ
    {0x1EA5, {0x0061, 0x0302, 0x0301}},  // ấ
    {0x1EAD, {0x0061, 0x0323, 0x0302}},  // ậ
    {0x00E8, {0x0065, 0x0300, 0}},  // è
    {0x1EBB, {0x0065, 0x0309, 0}},  // ẻ
    {0x1EBD, {0x0065, 0x0303, 0}},  // ẽ
    {0x00E9, {0x0065, 0x0301, 0}},  // é
    {0x1EB9, {0x0065, 0x0323, 0}},  // ẹ
    {0x00EA, {0x0065, 0x0302, 0}},  // ê
    {0x1EC1, {0x0065, 0x0302, 0x0300}},  // ề
    {0x1EC3, {0x0065, 0x0302, 0x0309}},  // ể
    {0x1EC5, {0x0065, 0x0302, 0x0303}},  // ễ
    {0x1EBF, {0x0065, 0x0302, 0x0301}},  // ế
    {0x1EC7, {0x0065, 0x0323, 0x0302}},  // ệ
    {0x00EC, {0x0069, 0x0300, 0}},  // ì
    {0x1EC9, {0x0069, 0x0309, 0}},  // ỉ
    {0x0129, {0x0069, 0x0303, 0}},  // ĩ
    {0x00ED, {0x0069, 0x0301, 0}},  // í
    {0x1ECB, {0x0069, 0x0323, 0}},  // ị
    {0x00F2, {0x006F, 0x0300, 0}},  // ò
    {0x1ECF, {0x006F, 0x0309, 0}},  // ỏ
    {0x00F5, {0x006F, 0x0303, 0}},  // õ
    {0x00F3, {0x006F, 0x0301, 0}},  // ó
    {0x1ECD, {0x006F, 0x0323, 0}},  // ọ
    {0x00F4, {0x006F, 0x0302, 0}},  // ô
    {0x1ED3, {0x006F, 0x0302, 0x0300}},  // ồ
    {0x1ED5, {0x006F, 0x0302, 0x0309}},  // ổ
    {0x1ED7, {0x006F, 0x0302, 0x0303}},  // ỗ
    {0x1ED1, {0x006F, 0x0302, 0x0301}},  // ố
    {0x1ED9, {0x006F, 0x0323, 0x0302}},  // ộ
    {0x01A1, {0x006F, 0x031B, 0}},  // ơ
    {0x1EDD, {0x006F, 0x031B, 0x0300}},  // ờ
    {0x1EDF, {0x006F, 0x031B, 0x0309}},  // ở
    {0x1EE1, {0x006F, 0x031B, 0x0303}},  // ỡ
    {0x1EDB, {0x006F, 0x031B, 0x0301}},  // ớ
    {0x1EE3, {0x006F, 0x031B, 0x0323}},  // ợ
    {0x00F9, {0x0075, 0x0300, 0}},  // ù
    {0x1EE7, {0x0075, 0x0309, 0}},  // ủ
    {0x0169, {0x0075, 0x0303, 0}},  // ũ
    {0x00FA, {0x0075, 0x0301, 0}},  // ú
    {0x1EE5, {0x0075, 0x0323, 0}},  // ụ
    {0x01B0, {0x0075, 0x031B, 0}},  // ư
    {0x1EEB, {0x0075, 0x031B, 0x0300}},  // ừ
    {0x1EED, {0x0075, 0x031B, 0x0309}},  // ử
    {0x1EEF, {0x0075, 0x031B, 0x0303}},  // ữ
    {0x1EE9, {0x0075, 0x031B, 0x0301}},  // ứ
    {0x1EF1, {0x0075, 0x031B, 0x0323}},  // ự
    {0x1EF3, {0x0079, 0x0300, 0}},  // ỳ
    {0x1EF7, {0x0079, 0x0309, 0}},  // ỷ
    {0x1EF9, {0x0079, 0x0303, 0}},  // ỹ
    {0x00FD, {0x0079, 0x0301, 0}},  // ý
    {0x1EF5, {0x0079, 0x0323, 0}},  // ỵ
    {0x00C0, {0x0041, 0x0300, 0}},  // À
    {0x1EA2, {0x0041, 0x0309, 0}},  // Ả
    {0x00C3, {0x0041, 0x0303, 0}},  // Ã
    {0x00C1, {0x0041, 0x0301, 0}},  // Á
    {0x1EA0, {0x0041, 0x0323, 0}},  // Ạ
    {0x0102, {0x0041, 0x0306, 0}},  // Ă
    {0x1EB0, {0x0041, 0x0306, 0x0300}},  // Ằ
    {0x1EB2, {0x0041, 0x0306, 0x0309}},  // Ẳ
    {0x1EB4, {0x0041, 0x0306, 0x0303}},  // Ẵ
    {0x1EAE, {0x0041, 0x0306, 0x0301}},  // Ắ
    {0x1EB6, {0x0041, 0x0323, 0x0306}},  // Ặ
    {0x00C2, {0x0041, 0x0302, 0}},  // Â
    {0x1EA6, {0x0041, 0x0302, 0x0300}},  // Ầ
    {0x1EA8, {0x0041, 0x0302, 0x0309}},  // Ẩ
    {0x1EAA, {0x0041, 0x0302, 0x0303}},  // Ẫ
    {0x1EA4, {0x0041, 0x0302, 0x0301}},  // Ấ
    {0x1EAC, {0x0041, 0x0323, 0x0302}},  // Ậ
    {0x00C8, {0x0045, 0x0300, 0}},  // È
    {0x1EBA, {0x0045, 0x0309, 0}},  // Ẻ
    {0x1EBC, {0x0045, 0x0303, 0}},  // Ẽ
    {0x00C9, {0x0045, 0x0301, 0}},  // É
    {0x1EB8, {0x0045, 0x0323, 0}},  // Ẹ
    {0x00CA, {0x0045, 0x0302, 0}},  // Ê
    {0x1EC0, {0x0045, 0x0302, 0x0300}},  // Ề
    {0x1EC2, {0x0045, 0x0302, 0x0309}},  // Ể
    {0x1EC4, {0x0045, 0x0302, 0x0303}},  // Ễ
    {0x1EBE, {0x0045, 0x0302, 0x0301}},  // Ế
    {0x1EC6, {0x0045, 0x0323, 0x0302}},  // Ệ
    {0x00CC, {0x0049, 0x0300, 0}},  // Ì
    {0x1EC8, {0x0049, 0x0309, 0}},  // Ỉ
    {0x0128, {0x0049, 0x0303, 0}},  // Ĩ
    {0x00CD, {0x0049, 0x0301, 0}},  // Í
    {0x1ECA, {0x0049, 0x0323, 0}},  // Ị
    {0x00D2, {0x004F, 0x0300, 0}},  // Ò
    {0x1ECE, {0x004F, 0x0309, 0}},  // Ỏ
    {0x00D5, {0x004F, 0x0303, 0}},  // Õ
    {0x00D3, {0x004F, 0x0301, 0}},  // Ó
    {0x1ECC, {0x004F, 0x0323, 0}},  // Ọ
    {0x00D4, {0x004F, 0x0302, 0}},  // Ô
    {0x1ED2, {0x004F, 0x0302, 0x0300}},  // Ồ
    {0x1ED4, {0x004F, 0x0302, 0x0309}},  // Ổ
    {0x1ED6, {0x004F, 0x0302, 0x0303}},  // Ỗ
    {0x1ED0, {0x004F, 0x0302, 0x0301}},  // Ố
    {0x1ED8, {0x004F, 0x0323, 0x0302}},  // Ộ
    {0x01A0, {0x004F, 0x031B, 0}},  // Ơ
    {0x1EDC, {0x004F, 0x031B, 0x0300}},  // Ờ
    {0x1EDE, {0x004F, 0x031B, 0x0309}},  // Ở
    {0x1EE0, {0x004F, 0x031B, 0x0303}},  // Ỡ
    {0x1EDA, {0x004F, 0x031B, 0x0301}},  // Ớ
    {0x1EE2, {0x004F, 0x031B, 0x0323}},  // Ợ
    {0x00D9, {0x0055, 0x0300, 0}},  // Ù
    {0x1EE6, {0x0055, 0x0309, 0}},  // Ủ
    {0x0168, {0x0055, 0x0303, 0}},  // Ũ
    {0x00DA, {0x0055, 0x0301, 0}},  // Ú
    {0x1EE4, {0x0055, 0x0323, 0}},  // Ụ
    {0x01AF, {0x0055, 0x031B, 0}},  // Ư
    {0x1EEA, {0x0055, 0x031B, 0x0300}},  // Ừ
    {0x1EEC, {0x0055, 0x031B, 0x0309}},  // Ử
    {0x1EEE, {0x0055, 0x031B, 0x0303}},  // Ữ
    {0x1EE8, {0x0055, 0x031B, 0x0301}},  // Ứ
    {0x1EF0, {0x0055, 0x031B, 0x0323}},  // Ự
    {0x1EF2, {0x0059, 0x0300, 0}},  // Ỳ
    {0x1EF6, {0x0059, 0x0309, 0}},  // Ỷ
    {0x1EF8, {0x0059, 0x0303, 0}},  // Ỹ
    {0x00DD, {0x0059, 0x0301, 0}},  // Ý
    {0x1EF4, {0x0059, 0x0323, 0}},  // Ỵ
};

std::u16string vniOf(const VniEntry& e) {
    std::u16string s(1, static_cast<char16_t>(e.code[0]));
    if (e.code[1]) s.push_back(static_cast<char16_t>(e.code[1]));
    return s;
}

char16_t lowerOf(char16_t upper) {
    for (size_t i = 0; i < kLetterCount; ++i)
        if (kUpper[i] == upper) return kLower[i];
    return upper;
}

// What a letter reads back as after TCVN3: a capital with a tone mark has no code of its own.
char16_t tcvn3Back(char16_t c) { return tcvn3::foldUnit(c); }

const char16_t* const kSentences[] = {
    u"Cộng hòa xã hội chủ nghĩa Việt Nam",
    u"Độc lập - Tự do - Hạnh phúc",
    u"Trường Đại học Bách khoa Hà Nội, số 1 Đại Cồ Việt",
    u"Mặt bằng kết cấu tầng 2 (tỷ lệ 1:100) – xem bản vẽ KC-05",
    u"Thép chờ Ø16a200, bê tông mác 300; cốt ±0.000 ứng với +5.250 m",
    u"Quỵ luỵ, khuỷu tay, nguyễn, ưỡn ẹo, ỉ ôi, ĩ, ỷ lại",
};

}  // namespace

// ---------------------------------------------------------------- VNI Windows: the table
TEST(charset_vni_table_matches_the_reference) {
    CHECK_EQ(sizeof(kVniTable) / sizeof(kVniTable[0]), size_t{134});
    for (const VniEntry& e : kVniTable) {
        const std::u16string letter(1, e.letter), listed = vniOf(e);
        // Ỵ / ỵ: the reference list writes Y + dot and prints the character of its own; the
        // code chart has that character (0xCE / 0xEE). Written as the single code, both read.
        const bool yDot = e.letter == 0x1EF4 || e.letter == 0x1EF5;
        const std::u16string want = yDot ? std::u16string(1, e.letter == 0x1EF4 ? char16_t(0xCE) : char16_t(0xEE)) : listed;
        CHECK_EQ(conv(letter, kUni, kVni), want);
        CHECK_EQ(conv(listed, kVni, kUni), letter);
        CHECK_EQ(conv(want, kVni, kUni), letter);
        char16_t out[2] = {};
        const int n = charset::vniEncodeLetter(e.letter, out);
        CHECK_EQ(std::u16string(out, static_cast<size_t>(n)), want);
    }
    // Every one of the 134 letters (đ and Đ among them) is in the list exactly once.
    for (const char16_t* set : {kLower, kUpper})
        for (size_t i = 0; i < kLetterCount; ++i) {
            int found = 0;
            for (const VniEntry& e : kVniTable)
                if (e.letter == set[i]) ++found;
            CHECK_EQ(found, 1);
        }
}

// The code chart itself (Wikipedia "VNI 'ANSI' Encoding (Windows/Unix)"): each mark code with
// the marks it stands for, capital block 0xC0…0xDC and lowercase block 0xE0…0xFC, and the
// letters with a code of their own.
TEST(charset_vni_chart_codes) {
    struct Mark {
        int code;
        const char16_t* onA;  // the capital A with that mark; u"" = the base cannot take it
        const char16_t* onO;
    };
    const Mark kMarks[] = {
        {0xC0, u"Ầ", u"Ồ"}, {0xC1, u"Ấ", u"Ố"}, {0xC2, u"Â", u"Ô"}, {0xC3, u"Ẫ", u"Ỗ"}, {0xC4, u"Ậ", u"Ộ"},
        {0xC5, u"Ẩ", u"Ổ"}, {0xC8, u"Ằ", u""},  {0xC9, u"Ắ", u""},  {0xCA, u"Ă", u""},  {0xCB, u"Ặ", u""},
        {0xCF, u"Ạ", u"Ọ"}, {0xD5, u"Ã", u"Õ"}, {0xD8, u"À", u"Ò"}, {0xD9, u"Á", u"Ó"}, {0xDA, u"Ẳ", u""},
        {0xDB, u"Ả", u"Ỏ"}, {0xDC, u"Ẵ", u""},
    };
    for (const Mark& m : kMarks) {
        CHECK_EQ(conv(codes({'A', m.code}), kVni, kUni), std::u16string(m.onA));
        CHECK_EQ(conv(std::u16string(m.onA), kUni, kVni), codes({'A', m.code}));
        // lowercase: the same mark + 0x20 after the lowercase base
        const std::u16string lower = conv(codes({'a', m.code + 0x20}), kVni, kUni);
        CHECK_EQ(lower.size(), size_t{1});
        CHECK_EQ(conv(lower, kUni, kVni), codes({'a', m.code + 0x20}));
        CHECK_EQ(lower, std::u16string(1, lowerOf(m.onA[0])));
        if (m.onO[0]) {
            CHECK_EQ(conv(codes({'O', m.code}), kVni, kUni), std::u16string(m.onO));
        } else {
            // o + a breve mark is not a letter: both characters stay as they are
            CHECK_EQ(conv(codes({'O', m.code}), kVni, kUni), codes({'O', m.code}));
        }
    }
    // Letters that are one character.
    CHECK_EQ(conv(codes({0xD1, 0xF1, 0xD4, 0xF4, 0xD6, 0xF6}), kVni, kUni), std::u16string(u"ĐđƠơƯư"));
    CHECK_EQ(conv(codes({0xCC, 0xCD, 0xC6, 0xD3, 0xD2, 0xEC, 0xED, 0xE6, 0xF3, 0xF2}), kVni, kUni),
             std::u16string(u"ÌÍỈĨỊìíỉĩị"));
    CHECK_EQ(conv(codes({0xCE, 0xEE}), kVni, kUni), std::u16string(u"Ỵỵ"));
    // ơ / ư are bases of the tone-only marks: ớ = F4 F9, Ự = D6 CF.
    CHECK_EQ(conv(codes({0xF4, 0xF9, 0xD6, 0xCF}), kVni, kUni), std::u16string(u"ớỰ"));
    // …and never take a circumflex or a breve: nothing is composed, nothing is lost.
    CHECK_EQ(conv(codes({0xF4, 0xE2}), kVni, kUni), std::u16string(u"ơ") + codes({0xE2}));
    // A mark with nothing to sit on, i + a mark, a mark at the very end: left alone.
    CHECK_EQ(conv(codes({0xD9, ' ', 'i', 0xF9, 'b', 0xF9}), kVni, kUni), codes({0xD9, ' ', 'i', 0xF9, 'b', 0xF9}));
    // The mark's case does not decide the letter's: the base does.
    CHECK_EQ(conv(codes({'A', 0xF9, 'a', 0xD9}), kVni, kUni), std::u16string(u"Áá"));
}

TEST(charset_vni_known_text) {
    struct Pair {
        const char16_t* unicode;
        std::u16string vni;
    };
    const Pair kPairs[] = {
        // "Vieät Nam"
        {u"Việt Nam", codes({'V', 'i', 'e', 0xE4, 't', ' ', 'N', 'a', 'm'})},
        // "tieáng Vieät"
        {u"tiếng Việt", codes({'t', 'i', 'e', 0xE1, 'n', 'g', ' ', 'V', 'i', 'e', 0xE4, 't'})},
        // "Tröôøng Ñaïi hoïc"
        {u"Trường Đại học",
         codes({'T', 'r', 0xF6, 0xF4, 0xF8, 'n', 'g', ' ', 0xD1, 'a', 0xEF, 'i', ' ', 'h', 'o', 0xEF, 'c'})},
        // "ÑOÄC LAÄP - TÖÏ DO - HAÏNH PHUÙC"
        {u"ĐỘC LẬP - TỰ DO - HẠNH PHÚC",
         codes({0xD1, 'O', 0xC4, 'C', ' ', 'L', 'A', 0xC4, 'P', ' ', '-', ' ', 'T', 0xD6, 0xCF, ' ', 'D', 'O', ' ', '-',
                ' ', 'H', 'A', 0xCF, 'N', 'H', ' ', 'P', 'H', 'U', 0xD9, 'C'})},
        // "chuû nghóa", "kyõ thuaät", "chæ thò", "quî"
        {u"chủ nghĩa", codes({'c', 'h', 'u', 0xFB, ' ', 'n', 'g', 'h', 0xF3, 'a'})},
        {u"kỹ thuật", codes({'k', 'y', 0xF5, ' ', 't', 'h', 'u', 'a', 0xE4, 't'})},
        {u"chỉ thị", codes({'c', 'h', 0xE6, ' ', 't', 'h', 0xF2})},
        {u"quỵ", codes({'q', 'u', 0xEE})},
        {u"Ăn Ở Ư", codes({'A', 0xCA, 'n', ' ', 0xD4, 0xDB, ' ', 0xD6})},
    };
    for (const Pair& p : kPairs) {
        CHECK_EQ(conv(p.unicode, kUni, kVni), p.vni);
        CHECK_EQ(conv(p.vni, kVni, kUni), std::u16string(p.unicode));
    }
}

// ---------------------------------------------------------------- TCVN3: the typing table
TEST(charset_tcvn3_is_the_typing_table) {
    // To TCVN3 = what typing with "Bảng mã: TCVN3 (ABC)" sends, letter by letter.
    for (const char16_t* set : {kLower, kUpper})
        for (size_t i = 0; i < kLetterCount; ++i) {
            const std::u16string letter(1, set[i]);
            CHECK_EQ(conv(letter, kUni, kTcvn), tcvn3::encode(letter));
            CHECK(tcvn3::codeOf(set[i]) != 0);
            CHECK_EQ(conv(tcvn3::encode(letter), kTcvn, kUni), std::u16string(1, tcvn3Back(set[i])));
        }
    for (const char16_t* s : kSentences) CHECK_EQ(conv(s, kUni, kTcvn), tcvn3::encode(s));
}

TEST(charset_tcvn3_known_text) {
    // "ViÖt Nam", "§­êng", "Céng hoµ x· héi chñ nghÜa" as a .VnTime document holds them.
    CHECK_EQ(conv(u"Việt Nam", kUni, kTcvn), codes({'V', 'i', 0xD6, 't', ' ', 'N', 'a', 'm'}));
    CHECK_EQ(conv(u"Đường", kUni, kTcvn), codes({0xA7, 0xAD, 0xEA, 'n', 'g'}));
    CHECK_EQ(conv(u"Cộng hoà xã hội chủ nghĩa", kUni, kTcvn),
             codes({'C', 0xE9, 'n', 'g', ' ', 'h', 'o', 0xB5, ' ', 'x', 0xB7, ' ', 'h', 0xE9, 'i', ' ', 'c', 'h', 0xF1, ' ',
                    'n', 'g', 'h', 0xDC, 'a'}));
    CHECK_EQ(conv(codes({'V', 'i', 0xD6, 't', ' ', 'N', 'a', 'm'}), kTcvn, kUni), std::u16string(u"Việt Nam"));
    CHECK_EQ(conv(codes({0xA7, 0xAD, 0xEA, 'n', 'g'}), kTcvn, kUni), std::u16string(u"Đường"));
    CHECK_EQ(conv(codes({0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE}), kTcvn, kUni),
             std::u16string(u"ĂÂÊÔƠƯĐăâêôơưđ"));
}

// A capital with a tone mark has no TCVN3 code: it takes its lowercase letter's (as typing
// does) and reads back lowercase. Ă Â Ê Ô Ơ Ư Đ keep their case.
TEST(charset_tcvn3_capitals) {
    CHECK_EQ(conv(u"VIỆT", kUni, kTcvn), codes({'V', 'I', 0xD6, 'T'}));
    CHECK_EQ(conv(u"việt", kUni, kTcvn), codes({'v', 'i', 0xD6, 't'}));
    CHECK_EQ(conv(conv(u"VIỆT NAM", kUni, kTcvn), kTcvn, kUni), std::u16string(u"VIệT NAM"));
    CHECK_EQ(conv(conv(u"ĐƯỜNG ÂU CƠ", kUni, kTcvn), kTcvn, kUni), std::u16string(u"ĐƯờNG ÂU CƠ"));
    int shared = 0;
    for (size_t i = 0; i < kLetterCount; ++i) {
        const std::u16string back = conv(conv(std::u16string(1, kUpper[i]), kUni, kTcvn), kTcvn, kUni);
        if (tcvn3::sharesLowercaseCode(kUpper[i])) {
            CHECK_EQ(back, std::u16string(1, kLower[i]));
            ++shared;
        } else {
            CHECK_EQ(back, std::u16string(1, kUpper[i]));
        }
    }
    CHECK_EQ(shared, 60);
    // VNI has every capital: nothing is folded there.
    CHECK_EQ(conv(conv(u"VIỆT NAM", kUni, kVni), kVni, kUni), std::u16string(u"VIỆT NAM"));
}

// ---------------------------------------------------------------- round trips
TEST(charset_round_trip_every_letter) {
    for (const char16_t* set : {kLower, kUpper})
        for (size_t i = 0; i < kLetterCount; ++i) {
            const std::u16string letter(1, set[i]);
            // VNI: both cases, exactly.
            const std::u16string vni = conv(letter, kUni, kVni);
            CHECK(vni != letter || set[i] == u'Ì' || set[i] == u'Í' || set[i] == u'ì' || set[i] == u'í');
            CHECK(vni.size() == 1 || vni.size() == 2);
            for (char16_t c : vni) CHECK(c < 0x0100);  // a legacy font's code
            CHECK_EQ(conv(vni, kVni, kUni), letter);
            // TCVN3: one code per letter; exact unless the capital shares its lowercase code.
            const std::u16string tcvn = conv(letter, kUni, kTcvn);
            CHECK_EQ(tcvn.size(), size_t{1});
            CHECK(tcvn[0] >= 0x00A1 && tcvn[0] <= 0x00FE);
            CHECK_EQ(conv(tcvn, kTcvn, kUni), std::u16string(1, tcvn3Back(set[i])));
            // Legacy to legacy goes through Unicode.
            CHECK_EQ(conv(vni, kVni, kTcvn), tcvn);
            CHECK_EQ(conv(tcvn, kTcvn, kVni), conv(std::u16string(1, tcvn3Back(set[i])), kUni, kVni));
        }
    // All of them in one string, with ASCII in between.
    std::u16string all;
    for (size_t i = 0; i < kLetterCount; ++i) {
        all += kLower[i];
        all += u'x';
        all += kUpper[i];
        all += u' ';
    }
    CHECK_EQ(conv(conv(all, kUni, kVni), kVni, kUni), all);
    CHECK_EQ(conv(conv(all, kUni, kTcvn), kTcvn, kUni), tcvn3::fold(all));
}

TEST(charset_round_trip_sentences) {
    for (const char16_t* s : kSentences) {
        const std::u16string text(s);
        CHECK_EQ(conv(conv(text, kUni, kVni), kVni, kUni), text);
        CHECK_EQ(conv(conv(text, kUni, kTcvn), kTcvn, kUni), tcvn3::fold(text));
        // None of these has a capital with a tone mark, so TCVN3 is exact too — except what
        // is not a Vietnamese letter yet sits on a TCVN3 code ("Ø", "±", "–" stay; see below).
        CHECK_EQ(conv(conv(conv(text, kUni, kTcvn), kTcvn, kVni), kVni, kUni), tcvn3::fold(text));
        CHECK_EQ(conv(conv(conv(text, kUni, kVni), kVni, kTcvn), kTcvn, kUni), tcvn3::fold(text));
    }
    CHECK_EQ(conv(conv(u"Cộng hòa xã hội chủ nghĩa Việt Nam", kUni, kTcvn), kTcvn, kUni),
             std::u16string(u"Cộng hòa xã hội chủ nghĩa Việt Nam"));
    CHECK_EQ(conv(codes({0xA7, 0xAD, 0xEA, 'n', 'g'}), kTcvn, kVni), codes({0xD1, 0xF6, 0xF4, 0xF8, 'n', 'g'}));
    CHECK_EQ(conv(codes({0xD1, 0xF6, 0xF4, 0xF8, 'n', 'g'}), kVni, kTcvn), codes({0xA7, 0xAD, 0xEA, 'n', 'g'}));
}

// ---------------------------------------------------------------- decomposed Unicode
TEST(charset_decomposed_input) {
    CHECK_EQ(sizeof(kNfd) / sizeof(kNfd[0]), size_t{132});
    std::u16string composed, decomposed;
    for (const NfdEntry& e : kNfd) {
        std::u16string nfd;
        for (char16_t c : e.nfd)
            if (c) nfd.push_back(c);
        const std::u16string letter(1, e.letter);
        CHECK_EQ(charset::composeVietnamese(nfd), letter);
        CHECK_EQ(conv(nfd, kUni, kVni), conv(letter, kUni, kVni));
        CHECK_EQ(conv(nfd, kUni, kTcvn), conv(letter, kUni, kTcvn));
        composed += letter + u"n ";
        decomposed += nfd + u"n ";
    }
    CHECK_EQ(charset::composeVietnamese(decomposed), composed);
    CHECK_EQ(charset::composeVietnamese(composed), composed);
    // Other ways the same letter is written: marks in the other order, a precomposed vowel
    // followed by its tone (how Windows-1258 text arrives), a toned vowel followed by its shape.
    CHECK_EQ(charset::composeVietnamese(u"e\u0302\u0323"), std::u16string(u"ệ"));
    CHECK_EQ(charset::composeVietnamese(u"e\u0323\u0302"), std::u16string(u"ệ"));
    CHECK_EQ(charset::composeVietnamese(u"\u00EA\u0323"), std::u16string(u"ệ"));
    CHECK_EQ(charset::composeVietnamese(u"\u1EB9\u0302"), std::u16string(u"ệ"));
    CHECK_EQ(charset::composeVietnamese(u"o\u031B\u0301 U\u0301\u031B \u01A1\u0300"), std::u16string(u"ớ Ứ ờ"));
    CHECK_EQ(charset::composeVietnamese(u"A\u0306\u0309"), std::u16string(u"Ẳ"));
    CHECK_EQ(conv(u"Vie\u0323\u0302t Nam", kUni, kVni), conv(u"Việt Nam", kUni, kVni));
    CHECK_EQ(conv(u"Vie\u0323\u0302t Nam", kUni, kTcvn), conv(u"Việt Nam", kUni, kTcvn));
    // Not a Vietnamese letter: nothing is composed and nothing is lost.
    for (const char16_t* s : {u"e\u0306", u"y\u0302", u"n\u0303", u"a\u0308", u"\u0301a", u"x\u0323",
                              u"\u00E2\u0306", u"\u01B0\u031B", u"i\u0307"}) {
        CHECK_EQ(charset::composeVietnamese(s), std::u16string(s));
        CHECK_EQ(conv(s, kUni, kTcvn).size(), std::u16string(s).size());
    }
    // A second tone stops the letter where it is complete; the rest stays.
    CHECK_EQ(charset::composeVietnamese(u"a\u0302\u0301\u0300"), std::u16string(u"ấ\u0300"));
}

// ---------------------------------------------------------------- what is never changed
TEST(charset_ascii_and_other_text_pass_through) {
    std::u16string ascii;
    for (int c = 0; c < 0x80; ++c) ascii.push_back(static_cast<char16_t>(c));
    const std::u16string mixed = u"Line 1:\t3.14 x 2 = 6,28 (ok?) [a|b] {c} <d> #1 & 100% \"q\" 'r' ~`^_\\/\r\nLine 2\n\n\tend";
    const std::u16string other = u"日本語 Ελληνικά кириллица 😀 \U0001F1FB\U0001F1F3 \u200B\uFEFF";
    for (Encoding from : kAll)
        for (Encoding to : kAll) {
            CHECK_EQ(conv(ascii, from, to), ascii);
            CHECK_EQ(conv(mixed, from, to), mixed);
            CHECK_EQ(conv(u"", from, to), std::u16string());
            CHECK_EQ(conv(other, from, to), other);  // surrogate pairs included
            charset::Stats st;
            st.letters = 99;
            charset::convert(mixed, from, to, &st);
            CHECK_EQ(st.letters, size_t{0});
        }
    // Only the letters change; digits, punctuation, tabs and line breaks stay where they are.
    const std::u16string text = u"1.\tĐường số 5,\r\n2.\t(Việt) – ok!\n";
    CHECK_EQ(conv(text, kUni, kVni), u"1.\t" + codes({0xD1, 0xF6, 0xF4, 0xF8}) + u"ng so" + codes({0xE1}) +
                                         u" 5,\r\n2.\t(Vie" + codes({0xE4}) + u"t) – ok!\n");
    CHECK_EQ(conv(text, kUni, kTcvn), u"1.\t" + codes({0xA7, 0xAD, 0xEA}) + u"ng s" + codes({0xE8}) +
                                          u" 5,\r\n2.\t(Vi" + codes({0xD6}) + u"t) – ok!\n");
    // The same encoding on both sides: the text itself, decomposed or not.
    CHECK_EQ(conv(u"e\u0323\u0302", kUni, kUni), std::u16string(u"e\u0323\u0302"));
    // No code in the target: unchanged (a legacy font then draws its own glyph for that code).
    const std::u16string symbols = u"©°±²Ø½çñüß";
    CHECK_EQ(conv(symbols, kUni, kTcvn), symbols);
    CHECK_EQ(conv(symbols, kUni, kVni), symbols);
}

TEST(charset_stats_count_the_letters) {
    charset::Stats st;
    charset::convert(u"Việt Nam", kUni, kVni, &st);
    CHECK_EQ(st.letters, size_t{1});
    charset::convert(u"Trường Đại học", kUni, kTcvn, &st);
    CHECK_EQ(st.letters, size_t{5});
    CHECK_EQ(st.unicodeLines, size_t{0});
    charset::convert(codes({0xA7, 0xAD, 0xEA, 'n', 'g'}), kTcvn, kUni, &st);
    CHECK_EQ(st.letters, size_t{3});
    charset::convert(codes({0xA7, 0xAD, 0xEA, 'n', 'g'}), kTcvn, kVni, &st);
    CHECK_EQ(st.letters, size_t{3});
    charset::convert(codes({0xD1, 0xF6, 0xF4, 0xF8, 'n', 'g'}), kVni, kUni, &st);
    CHECK_EQ(st.letters, size_t{3});
    charset::convert(u"plain text 123", kUni, kVni, &st);
    CHECK_EQ(st.letters, size_t{0});
    charset::convert(u"e\u0323\u0302", kUni, kUni, &st);
    CHECK_EQ(st.letters, size_t{0});
}

// ---------------------------------------------------------------- the wrong source
TEST(charset_unicode_text_is_not_converted_twice) {
    CHECK(charset::isUnicodeOnlyVietnamese(u'ệ') && charset::isUnicodeOnlyVietnamese(u'Đ') &&
          charset::isUnicodeOnlyVietnamese(u'ư') && charset::isUnicodeOnlyVietnamese(u'Ũ') &&
          charset::isUnicodeOnlyVietnamese(0x0323) && charset::isUnicodeOnlyVietnamese(0x031B));
    for (char16_t c : std::u16string(u"aÀàâÊôýÝzZ09 \n©ÿ\u00A0\u0100\u0112\u0130\u0308\u1E9E\u1EFA\u2013日"))
        CHECK(!charset::isUnicodeOnlyVietnamese(c));
    // Unicode Vietnamese given as legacy text: every line with a letter only Unicode has is
    // left exactly as it is.
    for (Encoding from : {kTcvn, kVni})
        for (const char16_t* s : kSentences) {
            charset::Stats st;
            CHECK_EQ(charset::convert(s, from, kUni, &st), std::u16string(s));
            CHECK_EQ(st.letters, size_t{0});
            CHECK_EQ(st.unicodeLines, size_t{1});
            CHECK_EQ(conv(s, from, from == kTcvn ? kVni : kTcvn), std::u16string(s));
        }
    // Decomposed Unicode too (a combining tone mark is in no legacy encoding).
    CHECK_EQ(conv(u"Vie\u0323\u0302t", kVni, kUni), std::u16string(u"Vie\u0323\u0302t"));
    // Line by line: the legacy lines of a mixed text are converted, the Unicode ones kept.
    charset::Stats st;
    const std::u16string mixed = u"Đường\r\n" + codes({0xA7, 0xAD, 0xEA, 'n', 'g'}) + u"\r\nabc\r\nViệt";
    CHECK_EQ(charset::convert(mixed, kTcvn, kUni, &st), std::u16string(u"Đường\r\nĐường\r\nabc\r\nViệt"));
    CHECK_EQ(st.unicodeLines, size_t{2});
    CHECK_EQ(st.letters, size_t{3});
    // A line with nothing that only Unicode has cannot be told from legacy text: it is
    // converted — wrong ("có" is "cú" as TCVN3, "cĩ" as VNI) but complete.
    CHECK_EQ(conv(u"có", kTcvn, kUni), std::u16string(u"cú"));
    CHECK_EQ(conv(u"có", kVni, kUni), std::u16string(u"cĩ"));
    // Legacy text converted "from Unicode": garbage in, nothing lost.
    CHECK_EQ(conv(codes({'V', 'i', 0xD6, 't'}), kUni, kVni).size(), size_t{4});
}

// Any input, any direction: no crash, and what is not a letter is all still there, in order.
TEST(charset_never_drops_text) {
    uint32_t seed = 0x235u;
    auto next = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    };
    auto kept = [](const std::u16string& s) {  // digits, punctuation, spaces, line breaks
        std::u16string k;
        for (char16_t c : s)
            if (c < u'A') k.push_back(c);
        return k;
    };
    for (int round = 0; round < 60; ++round) {
        std::u16string in;
        const size_t n = 1 + next() % 400;
        for (size_t i = 0; i < n; ++i) {
            const uint32_t r = next();
            char16_t c;
            switch (r % 7) {
                case 0: c = static_cast<char16_t>(0x20 + next() % 0x5F); break;       // ASCII
                case 1: c = static_cast<char16_t>(0xA0 + next() % 0x60); break;       // legacy codes
                case 2: c = static_cast<char16_t>(0x1EA0 + next() % 0x5A); break;     // Vietnamese
                case 3: c = static_cast<char16_t>(0x0300 + next() % 0x24); break;     // combining
                case 4: c = static_cast<char16_t>(next() % 0x10000); break;           // anything, lone surrogates too
                case 5: c = u"aeiouyAEIOUY\n\r\t"[next() % 15]; break;                // bases, line breaks
                default: c = static_cast<char16_t>(0xC0 + next() % 0x3D); break;      // VNI marks
            }
            in.push_back(c);
        }
        for (Encoding from : kAll)
            for (Encoding to : kAll) {
                charset::Stats st;
                const std::u16string out = charset::convert(in, from, to, &st);
                CHECK_EQ(kept(out), kept(in));
                CHECK(out.size() * 3 >= in.size());   // at most three units (a letter + two marks) become one
                CHECK(out.size() <= in.size() * 2);   // at most one becomes two
                CHECK(st.letters <= in.size());
                if (from == to) CHECK_EQ(out, in);
            }
    }
}

// ---------------------------------------------------------------- size
TEST(charset_one_megabyte_is_fast) {
    const std::u16string line = u"Cộng hòa xã hội chủ nghĩa Việt Nam — Độc lập, Tự do, Hạnh phúc; kỹ thuật số 1234567890.\r\n";
    std::u16string big;
    big.reserve((1u << 20) + line.size());
    while (big.size() < (1u << 20)) big += line;  // 1 M UTF-16 units = 2 MB of clipboard text
    const auto t0 = std::chrono::steady_clock::now();
    const std::u16string vni = conv(big, kUni, kVni), tcvn = conv(big, kUni, kTcvn);
    const std::u16string fromVni = conv(vni, kVni, kUni), fromTcvn = conv(tcvn, kTcvn, kUni);
    const std::u16string across = conv(vni, kVni, kTcvn), acrossBack = conv(tcvn, kTcvn, kVni);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    CHECK_EQ(fromVni.size(), big.size());
    CHECK(fromVni == big);
    CHECK(fromTcvn == big);  // no capital with a tone mark in the line
    CHECK(across == tcvn);
    CHECK(acrossBack == vni);
    CHECK(vni.size() > big.size() && tcvn.size() == big.size());
    std::printf("  charset: six conversions of %zu units in %lld ms\n", big.size(), static_cast<long long>(ms));
    CHECK(ms < 3000);  // ~20 ms on a desktop; the bound only catches something quadratic
    // One very long line (no line break at all) is no different.
    std::u16string oneLine;
    while (oneLine.size() < (1u << 20)) oneLine += u"Thép chờ, bê tông mác 300. ";
    CHECK(conv(conv(oneLine, kUni, kVni), kVni, kUni) == oneLine);
}
