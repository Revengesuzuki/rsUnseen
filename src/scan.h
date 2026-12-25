// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <vector>

#include "git.h"

namespace rsu {

enum class Kind { Generated, Large, Binary, Deleted, Submodule, Executable, FileType };

enum class Shown {
    Closed,    // the page shows a "Load diff" button or no content
    MayClose,  // depends on what else is in the pull request
    Partly,    // the page shows something, but not this
    Unknown,   // not measured on GitHub
};

struct Item {
    Kind kind;
    Shown shown;
    std::string path;
    std::string old_path;  // set when the file was renamed
    long added = 0, removed = 0;
    std::string proof;
    bool hidden_here = false;  // existed before, was open before, this change closes it
};

struct Report {
    std::string base, head;  // full commit ids that were compared
    size_t files = 0;
    std::vector<Item> items;
    size_t unseen_files = 0;  // files with at least one item

    size_t hidden_here() const;
};

// Compares two commits. Throws CheckError when a part cannot be checked.
Report scan(const Git& git, const std::string& base, const std::string& head);

const char* name(Kind k);
const char* name(Shown s);

// Limits seen on github.com. See docs/display-rules.md.
inline constexpr long kOpenLines = 400;
inline constexpr long kOpenBytes = 15000;
inline constexpr long kMaxLines = 20000;
inline constexpr long kMaxBytes = 500000;

}  // namespace rsu
