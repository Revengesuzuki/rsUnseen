// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string_view>
#include <utility>
#include <vector>

namespace rsu {

// True for the lock files and Xcode workspaces whose format is known here.
bool lock_file_name(std::string_view path);

// True when such a file holds what its name says and nothing else. False when
// the content is not understood.
bool plain_lock_file(std::string_view path, std::string_view data);

// True when one of the removed files, given with path and content, was a lock
// file itself, or when at least half of its words are in the new file.
bool replaces_any(const std::vector<std::pair<std::string_view, std::string_view>>& removed, std::string_view data);

}  // namespace rsu
