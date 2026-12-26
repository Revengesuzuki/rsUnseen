// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace rsu {

// True for the lock files and Xcode workspaces whose format is known here.
bool lock_file_name(std::string_view path);

// True when such a file holds what its name says and nothing else. False when
// the content is not understood.
bool plain_lock_file(std::string_view path, std::string_view data);

// The words of the files that a change removes.
class RemovedFiles {
public:
    void add(std::string_view path, std::string_view data);

    // True when data has at least half of the words of one of them. Files with
    // fewer different words than the least number do not count.
    bool words_in(std::string_view data, size_t least = 1) const;

    // The same, or one of them was a lock file itself, or is not UTF-8, because
    // the lock file may have the same words in other bytes.
    bool replaced_by_lock_file(std::string_view data) const { return lock_ || other_bytes_ || words_in(data); }

private:
    std::map<std::string, std::vector<size_t>, std::less<>> files_;  // for each word the files that have it
    std::vector<size_t> sizes_;                                      // how many words each file has
    bool lock_ = false, other_bytes_ = false;
};

}  // namespace rsu
