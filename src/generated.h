// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include <string>
#include <string_view>

namespace rsu {

// Linguist release the rules in generated.cpp were ported from.
inline constexpr const char* kLinguistVersion = "9.8.2";

struct GeneratedHit {
    std::string rule;      // short name of the rule, empty when nothing matched
    int line = 0;          // 1-based line that decided it, 0 for a path rule
    std::string text;      // that line, or the path
    explicit operator bool() const { return !rule.empty(); }
};

// Checks the path only. Never needs the file.
GeneratedHit generated_by_path(std::string_view path);

// True when some content rule looks at files with this name.
bool has_content_rule(std::string_view path);

// Checks the content. Call it after generated_by_path found nothing.
GeneratedHit generated_by_content(std::string_view path, std::string_view data);

}  // namespace rsu
