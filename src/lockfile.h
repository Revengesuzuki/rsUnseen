// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace rsu {

inline constexpr size_t kFewWords = 10;  // many files have half of so few words by chance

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

    // The files, counted in the order of add(), that a new closed file may have come from. A quarter of the
    // words of the smaller one are in the other, as they are or read backwards, and words like "return" do
    // not count. With fewer than ten words the same ending is enough, or else it takes half of them and at
    // least two. All files when data is not UTF-8 or mostly encoded, and always those that are not UTF-8.
    std::vector<size_t> sources(std::string_view path, std::string_view data) const;

    // The same as words_in, or one of them was a lock file itself, or is not UTF-8, because
    // the lock file may have the same words in other bytes.
    bool replaced_by_lock_file(std::string_view data) const { return lock_ || other_bytes_ || words_in(data); }

private:
    std::map<std::string, std::vector<size_t>, std::less<>> files_;  // for each word the files that have it
    std::vector<size_t> sizes_;                                      // how many words each file has
    std::vector<size_t> rare_;                                       // the same without the common ones
    std::vector<std::string> endings_;
    std::vector<bool> odd_;                                          // not UTF-8
    bool lock_ = false, other_bytes_ = false;
};

}  // namespace rsu
