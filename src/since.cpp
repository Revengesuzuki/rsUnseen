// SPDX-License-Identifier: GPL-3.0-or-later
#include "since.h"

#include <algorithm>
#include <map>
#include <set>

namespace rsu {

Since since(const Git& git, const std::string& version, const std::string& base, const Report& r) {
    Since s;
    s.version = version;
    s.all = git.names(version, r.head).size();
    s.moved = base != r.base;
    // The older version on the present state of the base branch. What is different in the new one came from the author.
    const Carried old = s.moved ? git.carried(version, base, r.base, r.head) : Carried{};
    s.small = old.git;
    if (s.moved && !s.small) return s;
    std::map<std::string, std::vector<const Item*>> items;
    for (const Item& i : r.items) items[i.path].push_back(&i);
    for (Change& c : s.small ? s.small->changes(old.before, old.now, &s.patch) : git.changes(version, r.head, &s.patch)) {
        Since::File f;
        f.both = old.both.count(c.new_path) || old.both.count(c.old_path);
        if (const auto at = items.find(c.new_path); at != items.end()) f.items = at->second;
        f.change = std::move(c);
        s.files.push_back(std::move(f));
    }
    s.elsewhere = size_t(std::count_if(r.items.begin(), r.items.end(), [&](const Item& i) {
        return i.hidden_here && std::none_of(s.files.begin(), s.files.end(), [&](const Since::File& f) { return f.change.new_path == i.path; });
    }));
    // The ones that the page does not show come first.
    std::stable_sort(s.files.begin(), s.files.end(), [](const Since::File& a, const Since::File& b) { return !a.items.empty() && b.items.empty(); });
    return s;
}

}  // namespace rsu
