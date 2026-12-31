// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <vector>

#include "git.h"

namespace rsu {

enum class Kind { Generated, Large, Binary, Picture, Deleted, Submodule, Executable, Symlink, FileType, Lfs, Characters, PastLimit };

enum class Shown {
    Closed,    // the page shows a "Load diff" button or no content
    MayClose,  // closed, unless the page happens to load the file on its own
    Partly,    // the page shows something, but not this
};

struct Item {
    Kind kind;
    Shown shown;
    std::string path;
    std::string old_path;  // set when the file was renamed
    long added = 0, removed = 0;
    std::string proof;
    size_t line = 1;          // of the file, for an error on the page
    std::string mark_file{};  // the changed .gitattributes file that closes it, when hidden_here
    size_t mark_line = 0;
    bool hidden_here = false;  // existed before, was open before, this change closes it
    bool notice = false;       // new and closed or past the limit, and the change removes or moves a file that was open
    int likeness = 0;          // of a notice: how much its path is like the old one, 0 to 7
    size_t change = 0;         // its place among the changed files
};

struct Report {
    std::string base, head;  // full commit ids that were compared
    size_t files = 0;
    std::vector<Item> items;
    size_t unseen_files = 0;  // files with at least one item
    std::vector<Change> changes;  // these two only when they were asked for
    std::string patch;

    size_t hidden_here() const;
    std::vector<const Item*> notices() const;  // the most alike first
};

// Compares two commits. Throws CheckError when a part cannot be checked.
// With keep the report also has the changes themselves.
Report scan(const Git& git, const std::string& base, const std::string& head, bool keep = false);

// The same with a list of changes that was read before.
Report scan(const Git& git, const std::string& base, const std::string& head, const std::vector<Change>& changes);

const char* name(Kind k);
const char* name(Shown s);

// Limits measured on github.com. See docs/display-rules.md.
inline constexpr long kMaxLines = 20000;  // never drawn above this
inline constexpr size_t kGeneratedBytes = 512000;  // the rest of a file is not searched for signs of generated code
inline constexpr size_t kMaxFiles = 3000;  // the page lists no more than this

// True when the page closes a diff of this size in a pull request with this
// many files. It does not when it loads the file on its own.
bool too_large(long lines, long bytes, size_t files);

}  // namespace rsu
