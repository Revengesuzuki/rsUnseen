// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "git.h"
#include "scan.h"

namespace rsu {

// What the author changed since an older version of the pull request.
struct Since {
    std::string version;  // the older one
    bool moved = false;   // the pull request starts from another commit of the base branch now
    size_t all = 0;       // files that differ between the two versions, also those from the base branch
    struct File {
        Change change;
        bool both = false;                // the base branch changed the same place
        std::vector<const Item*> items;  // what the page leaves out of this file, from the report
    };
    std::vector<File> files;
    size_t elsewhere = 0;  // errors in files that are the same as before
    std::string patch;
    std::shared_ptr<const Git> small;  // where the changes come from, when it is not the repository itself
};

// base is where the older version started, r the report of the whole pull request now. Files point into r.
Since since(const Git& git, const std::string& version, const std::string& base, const Report& r);

}  // namespace rsu
