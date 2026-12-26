// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <string_view>

namespace rsu {

// What the page does with a file goes by the ending of its name.
enum class Form { Lines, Svg, Picture, Tiff, Never };

Form form(std::string_view path);

// True when the content starts like a picture that the page draws. It goes by the
// content then, and a PNG picture called a.jpg is drawn as well (#38).
bool is_picture(std::string_view data);

// Git LFS keeps such a text in place of a file.
bool is_pointer(std::string_view data);

// True when a file whose lines the page does not print starts like its name
// says, or is a Git LFS pointer.
bool fits_name(std::string_view path, std::string_view data);

// The parts of an SVG file that are no tags: comments, text and instructions.
// The first line of an XML file does not count.
std::string outside_tags(std::string_view data);

// False when so many control characters are in it that nobody wrote it by hand.
bool is_mostly_text(std::string_view data);

}  // namespace rsu
