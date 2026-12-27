// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rsu {

// Bytes of the UTF-8 character at i, or 0 when there is none and value is the byte.
size_t character(std::string_view s, size_t i, unsigned& value);

// The same for GB18030. A character with two bytes only gives one of the same kind.
size_t gb18030_character(std::string_view s, size_t i, unsigned& value);

enum class Encoding { Utf8, Gb18030 };

// The characters of a line, or of a file name, that take no room on the page or look
// like a space, with their places. Leaves out those that the page warns about, and
// those that an emoji or the letters next to them need. A byte order mark belongs
// to the first line of a file.
std::vector<std::pair<size_t, unsigned>> not_shown(std::string_view line, bool first = false, Encoding encoding = Encoding::Utf8);

// True when a line that is not in UTF-8 has such a character if the page reads it as
// GB18030 or, in a line that is ASCII otherwise, as Windows-1252.
bool may_hide(std::string_view line, bool first = false);

// How the page may read a file that is not in UTF-8 and has bytes that are such a character
// in one encoding and a part of a letter in another. Few is a file with few other letters.
enum class Guess { Few, OneByte, Korean, Other };
constexpr size_t kGuesses = 3;  // without Other
Guess guess(std::string_view text);

// True when a line of a file like that has one of these bytes.
bool may_hide(std::string_view line, Guess guess);

// False when a byte belongs to no UTF-8 character.
bool is_utf8(std::string_view text);

// U+200B
std::string code_point(unsigned u);

}  // namespace rsu
