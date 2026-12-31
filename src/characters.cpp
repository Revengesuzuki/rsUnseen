// SPDX-License-Identifier: GPL-3.0-or-later
#include "characters.h"

#include <algorithm>
#include <cstdio>
#include <iterator>

namespace rsu {
namespace {

struct Range {
    unsigned from, to;
};

template <size_t N>
bool in(const Range (&list)[N], unsigned u) {
    return std::any_of(list, list + N, [&](const Range& r) { return u >= r.from && u <= r.to; });
}

// Seen in pull request #46, together with those that the page warns about. A form feed is
// one as well, but old source files have it between their parts and it is only a space.
constexpr Range kNoRoom[] = {{0x0D, 0x0D}, {0x1D, 0x1D}, {0xAD, 0xAD}, {0x34F, 0x34F}, {0x61C, 0x61C}, {0x115F, 0x1160}, {0x17B4, 0x17B5},
                             {0x180B, 0x180F}, {0x200B, 0x200F}, {0x2028, 0x202E}, {0x2060, 0x206F}, {0x3164, 0x3164}, {0xFE00, 0xFE0F},
                             {0xFEFF, 0xFEFF}, {0xFFA0, 0xFFA0}, {0xFFF0, 0xFFF8}, {0x1D173, 0x1D17A}, {0xE0000, 0xE0FFF}};
constexpr Range kWarned[] = {{0x202A, 0x202E}, {0x2066, 0x2069}, {0xE0001, 0xE0001}, {0xE007F, 0xE007F}};

constexpr Range kRightToLeft[] = {{0x590, 0x8FF}, {0xFB1D, 0xFDFF}, {0xFE70, 0xFEFC}, {0x10800, 0x10FFF}, {0x1E800, 0x1EFFF}};
constexpr Range kJoined[] = {{0x590, 0x109F}, {0x1700, 0x1CFF}, {0xA800, 0xABFF}, {0xFB1D, 0xFDFF}, {0xFE70, 0xFEFC}, {0x10800, 0x11FFF}, {0x1E800, 0x1EFFF}};
constexpr Range kNoSpaces[] = {{0xE00, 0x109F}, {0x1780, 0x17FF}, {0x1950, 0x1AAF}, {0xA9E0, 0xAADF}};  // Thai, Khmer and others
constexpr Range kIdeographs[] = {{0x3400, 0x9FFF}, {0xF900, 0xFAFF}, {0x20000, 0x3FFFF}};
constexpr Range kSymbols[] = {{0x2190, 0x2BFF}, {0x1F000, 0x1FAFF}};

// Where a run of GB18030 characters with four bytes starts, counted from 81 30 81 30, and
// its first character. Shorter runs between them are left out, and a character there comes
// out as another one of the same kind. The ones in kNoRoom are always right.
struct Run {
    unsigned index, character;
};
constexpr Run kRuns[] = {{0, 0x80}, {38, 0xA9}, {675, 0x34F}, {820, 0x452}, {7935, 0x2028}, {7950, 0x203C}, {8062, 0x20AD}, {8262, 0x2194}, {9219, 0x2643}, {11736, 0x312A},
                         {12439, 0x3400}, {19043, 0x9FA6}, {33469, 0xE76C}, {37801, 0xF900}, {38078, 0xFA2A}, {39116, 0xFE6C}, {39265, 0xFF5F}, {39394, 0xFFE6}};
constexpr unsigned kRunsEnd = 39420, kPlanes = 189000;  // the first index of U+10000

// Quotes, dashes, the space without a break and other signs in Windows-1250 to 1254, and the Polish, Czech and other letters below C0 there.
constexpr Range kWindowsSigns[] = {{0x80, 0x80}, {0x82, 0x82}, {0x84, 0x85}, {0x91, 0x97}, {0x99, 0x99}, {0xA0, 0xA0}, {0xA7, 0xA7}, {0xA9, 0xA9}, {0xAB, 0xAB}, {0xAE, 0xAE}, {0xB0, 0xB0}, {0xB7, 0xB7}, {0xBB, 0xBB}};
constexpr Range kWindowsLetters[] = {{0x9A, 0x9A}, {0x9C, 0x9F}, {0xB3, 0xB3}, {0xB9, 0xB9}, {0xBE, 0xBF}};

constexpr unsigned kBlackFlag = 0x1F3F4, kLastTag = 0xE007F, kKeycap = 0x20E3;

// True when u stands where a script or an emoji needs it. before and after are its
// neighbors, or 0.
bool belongs(unsigned u, unsigned before, unsigned after, bool right_to_left) {
    const bool alone = !in(kNoRoom, before);
    const auto next_to = [&](const auto& letters) { return alone && (in(letters, before) || in(letters, after)); };
    if (u >= 0xFE00 && u <= 0xFE0F) {
        if (u == 0xFE0F && after == kKeycap && before < 0x80) return std::string_view("#*0123456789").find(char(before)) != std::string_view::npos;
        return alone && (before >= 0x1000 || before == 0xA9 || before == 0xAE);
    }
    if (u >= 0xE0100 && u <= 0xE01EF) return in(kIdeographs, before);
    if (u >= 0x180B && u <= 0x180F) return before >= 0x1820 && before <= 0x18AF;
    switch (u) {
        case 0x200B: return next_to(kNoSpaces);
        case 0x200C: return next_to(kJoined);
        case 0x200D: return next_to(kJoined) || ((in(kSymbols, before) || before == 0xFE0F) && in(kSymbols, after));
        case 0x200E: case 0x200F: case 0x61C: return alone && right_to_left;
        case 0x115F: return after >= 0x1161 && after <= 0x11A7;
        case 0x1160: return before >= 0x1100 && before <= 0x115E;
        case 0x17B4: case 0x17B5: return before >= 0x1780 && before <= 0x17B3;
    }
    return false;
}

// Bytes of the tag letters after a black flag that name a region such as Wales.
template <class Read>
size_t flag(std::string_view line, size_t i, const Read& read_character) {
    const size_t start = i;
    for (int letters = 0; letters <= 6; ++letters) {
        unsigned u = 0;
        const size_t n = i < line.size() ? read_character(line, i, u) : 0;
        i += n;
        if (n && u == kLastTag) return i - start;
        if (!n || !((u >= 0xE0030 && u <= 0xE0039) || (u >= 0xE0061 && u <= 0xE007A))) break;
    }
    return 0;
}

template <class Read>
std::vector<std::pair<size_t, unsigned>> search(std::string_view line, bool first, const Read& read_character) {
    std::vector<std::pair<size_t, unsigned>> found;
    while (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    const auto read = [&](size_t i, unsigned& u) {
        const size_t n = read_character(line, i, u);
        if (!n) u = 0;
        return std::max<size_t>(n, 1);
    };
    int right_to_left = -1;  // not known yet
    unsigned before = 0;
    for (size_t i = 0; i < line.size();) {
        unsigned u = 0;
        const size_t n = read(i, u);
        if (in(kNoRoom, u) && !in(kWarned, u) && !(first && i == 0 && u == 0xFEFF)) {
            if (right_to_left < 0) {
                right_to_left = 0;
                unsigned other = 0;
                for (size_t k = 0; k < line.size() && !right_to_left; k += read(k, other), right_to_left = in(kRightToLeft, other) && !in(kNoRoom, other)) {}
            }
            unsigned after = 0;
            if (i + n < line.size()) read(i + n, after);
            if (!belongs(u, before, after, right_to_left == 1)) found.emplace_back(i, u);
        }
        i += n;
        before = u;
        if (u == kBlackFlag) i += flag(line, i, read_character);
    }
    return found;
}

}  // namespace

size_t character(std::string_view s, size_t i, unsigned& value) {
    const auto byte = [&](size_t k) { return static_cast<unsigned char>(s[k]); };
    const unsigned c = value = byte(i);
    if (c < 0x80) return 1;
    const size_t n = c >= 0xC2 && c <= 0xDF ? 2 : (c & 0xF0) == 0xE0 ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
    if (n == 0 || i + n > s.size()) return 0;
    unsigned u = c & (0x7Fu >> n);
    for (size_t k = 1; k < n; ++k) {
        if ((byte(i + k) & 0xC0) != 0x80) return 0;
        u = u << 6 | (byte(i + k) & 0x3Fu);
    }
    if ((n == 3 && u < 0x800) || (u >= 0xD800 && u <= 0xDFFF) || (n == 4 && u < 0x10000) || u > 0x10FFFF) return 0;
    value = u;
    return n;
}

size_t gb18030_character(std::string_view s, size_t i, unsigned& value) {
    const auto byte = [&](size_t k) { return k < s.size() ? static_cast<unsigned char>(s[k]) : 0u; };
    const unsigned a = value = byte(i), b = byte(i + 1), c = byte(i + 2), d = byte(i + 3);
    if (a < 0x80) return 1;
    if (a == 0x80 || a == 0xFF) return 0;
    if (b >= 0x40 && b != 0x7F && b != 0xFF) {
        const bool chinese = a <= 0xA0 || (a >= 0xAA && b <= 0xA0) || (a >= 0xB0 && a <= 0xF7 && b >= 0xA1);
        const bool symbol = a == 0xA1 || (a == 0xA8 && b <= 0xA0);  // such as U+2642 and U+2196
        value = chinese ? 0x4E00 : symbol ? 0x2642 : a >= 0xA6 && a <= 0xA8 ? 0x3B1 : 0x3001;  // Greek and other letters, or anything else
        return 2;
    }
    if (b < '0' || b > '9' || c < 0x81 || c > 0xFE || d < '0' || d > '9') return 0;
    const unsigned index = (a - 0x81) * 12600 + (b - '0') * 1260 + (c - 0x81) * 10 + (d - '0');
    if (index >= kPlanes && index - kPlanes < 0x100000) {
        value = 0x10000 + index - kPlanes;
        return 4;
    }
    if (index >= kRunsEnd) return 0;
    const Run& run = *std::find_if(std::rbegin(kRuns), std::rend(kRuns), [&](const Run& r) { return r.index <= index; });
    value = run.character + index - run.index;
    return 4;
}

std::vector<std::pair<size_t, unsigned>> not_shown(std::string_view line, bool first, Encoding encoding) {
    return encoding == Encoding::Utf8 ? search(line, first, character) : search(line, first, gb18030_character);
}

bool may_hide(std::string_view line, bool first) {
    if (is_utf8(line)) return false;
    // U+00AD is the only one with a byte in Windows-1252. In other encodings that byte is a part of a letter, next to more of them.
    if (std::all_of(line.begin(), line.end(), [](char c) { return c == '\xAD' || !(c & 0x80); })) return true;
    return !not_shown(line, first, Encoding::Gb18030).empty();
}

Guess guess(std::string_view text) {
    // Counts the file as if each letter had two bytes. A letter with one byte often has a space or a sign behind it.
    size_t letters = 0, alone = 0, bytes = 0, upper = 0, hangul = 0, kana = 0;
    const auto count = [&](unsigned c) {
        if (c >= 0x80 && c != 0xAD && !in(kWindowsSigns, c)) ++bytes, upper += c >= 0xC0 || in(kWindowsLetters, c);
    };
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned a = static_cast<unsigned char>(text[i]), b = i + 1 < text.size() ? static_cast<unsigned char>(text[i + 1]) : 0;
        if (a < 0x80) continue;
        ++letters;
        count(a);
        if (b < 0x40) { ++alone; continue; }
        count(b);
        ++i;
        hangul += a >= 0xB0 && a <= 0xC8 && b >= 0xA1;
        kana += (a == 0xA4 || a == 0xA5) && b != 0xD4;
    }
    if (letters <= 10) return Guess::Few;
    // Windows-1250 to 1254 have nearly all of their other letters from C0 on.
    if (alone * 20 > letters) return upper * 10 >= bytes * 9 ? Guess::OneByte : Guess::Other;
    return hangul * 2 > letters && kana * 20 < letters ? Guess::Korean : Guess::Other;
}

bool may_hide(std::string_view line, Guess guess) {
    if (guess == Guess::OneByte) return line.find('\xAD') != std::string_view::npos;
    bool letter = false;  // the byte before belongs to one
    for (size_t i = 0; i < line.size(); ++i) {
        const bool high = line[i] & 0x80, soft = line[i] == '\xAD';
        if (guess == Guess::Few) {
            if (soft && !letter) return true;
            letter = high && !soft;
        } else if (guess == Guess::Korean && high) {
            if (const std::string_view two = line.substr(i++, 2); two == "\xA4\xD4" || two == "\xA1\xA9") return true;  // U+3164, U+00AD
        }
    }
    return false;
}

bool is_utf8(std::string_view text) {
    unsigned u = 0;
    for (size_t i = 0, n = 0; i < text.size(); i += n)
        if (!(n = character(text, i, u))) return false;
    return true;
}

std::string code_point(unsigned u) {
    char b[16];
    std::snprintf(b, sizeof b, "U+%04X", u);
    return b;
}

}  // namespace rsu
