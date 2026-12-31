// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "git.h"
#include "scan.h"

namespace rsu {

// What the pages of all merged changes left out, as far as it is in the project today.
struct Audit {
    std::string from, head;   // full commit ids. from is empty for the whole history
    std::vector<Step> steps;  // the newest first
    size_t unseen = 0;        // steps that had something the page does not show
    size_t gone = 0;          // files with something like that which are gone, or do not have it any more
    struct Seen {
        size_t step;
        Item item;
        std::string new_mode, new_id;  // of the file, after that step
    };
    struct File {
        std::string path;        // today
        std::vector<Seen> seen;  // the one that matters most, and then the others from the newest to the oldest
        size_t changes = 0;      // how many steps these are
        size_t oldest = 0;       // the first of them
        bool same = false;       // the file is still what it was after seen[0]
    };
    std::vector<File> files;  // the ones that matter most first
    std::map<std::string, std::string> subjects;  // of the commits that the report names
};

Audit audit(const Git& git, const std::string& from, const std::string& head);

// Goes through a history with a report for each step. The reports are those of scan(). The steps have to
// follow each other as Git::steps() gives them.
void scan_all(const Git& git, const std::vector<Step>& steps, const std::function<void(size_t step, const std::vector<Change>& changes, Report& report)>& found);

}  // namespace rsu
