// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace rsu {

// True for the lock files and Xcode workspaces whose format is known here.
bool lock_file_name(std::string_view path);

// True when such a file holds what its name says and nothing else. False when
// the content is not understood.
bool plain_lock_file(std::string_view path, std::string_view data);

// The files that a change removes, given with path and content. Both have to
// stay in memory.
class RemovedFiles {
public:
    explicit RemovedFiles(const std::vector<std::pair<std::string_view, std::string_view>>& files);

    // True when data has at least half of the words of one of them. Files with
    // fewer different words than the least number do not count.
    bool words_in(std::string_view data, size_t least = 1) const;

    // The same, or one of them was a lock file itself, or is not UTF-8, because
    // the lock file may have the same words in other bytes.
    bool replaced_by_lock_file(std::string_view data) const { return lock_ || other_bytes_ || words_in(data); }

private:
    std::vector<std::set<std::string_view>> words_;
    std::set<std::string_view> all_;
    bool lock_ = false, other_bytes_ = false;
};

}  // namespace rsu
