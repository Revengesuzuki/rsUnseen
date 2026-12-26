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

// The characters of a line, or of a file name, that take no room on the page or look
// like a space, with their places. Leaves out those that the page warns about, and
// those that an emoji or the letters next to them need. A byte order mark belongs
// to the first line of a file.
std::vector<std::pair<size_t, unsigned>> not_shown(std::string_view line, bool first = false);

// False when a byte belongs to no UTF-8 character.
bool is_utf8(std::string_view text);

// U+200B
std::string code_point(unsigned u);

}  // namespace rsu
