// SPDX-License-Identifier: GPL-3.0-or-later
#include "audit.h"

#include <algorithm>
#include <set>
#include <string_view>
#include <unordered_map>

#include "characters.h"
#include "drawn.h"
#include "generated.h"

namespace rsu {
namespace {

using sv = std::string_view;

constexpr long kPointerLines = 13;                          // as in scan.cpp
constexpr unsigned long long kSmall = 1000000, kMany = 256000000;  // bytes that are read ahead of one file, and of all

bool is_file(sv mode) { return mode.starts_with("100"); }

bool is_attributes(sv path) { return path == ".gitattributes" || path.ends_with("/.gitattributes"); }

// Reads what scan() is going to ask about these steps with a few calls of git. It asks again for what is missing here,
// so this decides about the time and never about the report.
void read_ahead(const Git& git, const std::vector<Step>& steps, size_t first, const std::vector<Git::Changes>& lists, size_t& state, Known& known) {
    std::map<size_t, std::pair<std::string, std::set<std::string>>> asked;  // for each state of the marks, a commit and the paths
    std::set<std::string> ids, small;
    for (size_t k = 0; k < lists.size(); ++k) {
        const Step& step = steps[first + k];
        const size_t after = state;
        if (std::any_of(lists[k].begin(), lists[k].end(), [](const Change& c) { return is_attributes(c.new_path) || is_attributes(c.old_path); })) ++state;
        // The commit before this step is the one after the next step.
        known.states.emplace(step.after, after);
        known.states.emplace(step.before, state);
        auto &now = asked[after], &old = asked[state];
        now.first = step.after;
        old.first = step.before;
        for (const Change& c : lists[k]) {
            if (is_file(c.new_mode)) now.second.insert(c.new_path);
            if (is_file(c.old_mode)) old.second.insert(c.old_path);
            if (!is_file(c.new_mode) || c.old_id == c.new_id) continue;
            if (c.binary) {
                if (is_file(c.old_mode) && form(c.old_path) == Form::Lines) ids.insert(c.old_id);
                if (form(c.new_path) == Form::Picture) ids.insert(c.new_id);
                continue;
            }
            if (has_content_rule(c.new_path)) ids.insert(c.new_id);
            if (is_file(c.old_mode) && has_content_rule(c.old_path)) ids.insert(c.old_id);
            if (c.added > 0 && c.added <= kPointerLines && form(c.new_path) == Form::Lines) small.insert(c.new_id);
            if (c.hidden_lines || std::any_of(c.unsure.begin(), c.unsure.end(), [](const Change::Lines& l) { return l.count > 0; })) ids.insert(c.new_id);
        }
    }
    for (const auto& [number, question] : asked) known.marks[number] = git.marks(question.first, {question.second.begin(), question.second.end()});
    std::set<std::string> all = ids;
    all.insert(small.begin(), small.end());
    known.sizes = git.sizes(all);
    std::vector<std::string> read;
    unsigned long long sum = 0;
    for (const auto& [id, size] : known.sizes)
        if ((ids.count(id) ? size <= kSmall : size < 1024) && sum + size <= kMany) read.push_back(id), sum += size;
    known.files = git.blobs(read);
}

// A lower number matters more.
int rank(const Item& i) {
    if (i.hidden_here) return 0;
    if (i.kind == Kind::PastLimit) return 14;  // one large change can have thousands of them
    if (i.notice) return 1;
    switch (i.kind) {
        case Kind::Characters: return 2;
        case Kind::Executable: return 3;
        case Kind::FileType: return 4;
        case Kind::Symlink: return 5;
        case Kind::Binary: return 6;
        case Kind::Lfs: return 7;
        case Kind::Submodule: return 8;
        case Kind::Picture: return 9;
        case Kind::Generated: return 10;
        case Kind::Large: return i.shown == Shown::Closed ? 11 : 12;
        case Kind::PastLimit: case Kind::Deleted: break;
    }
    return 14;
}

bool has_characters(const std::string& all) {
    // As in scan.cpp, where a file that is not in UTF-8 has more lines that may have some.
    const Guess other = is_utf8(all) ? Guess::Other : guess(all);
    sv text = all;
    bool first = true;
    while (!text.empty()) {
        const size_t end = std::min(text.find('\n'), text.size());
        const sv line = text.substr(0, end);
        if (!not_shown(line, first).empty() || may_hide(line, first) || (other != Guess::Other && may_hide(line, other) && !is_utf8(line))) return true;
        text.remove_prefix(std::min(end + 1, text.size()));
        first = false;
    }
    return false;
}

}  // namespace

void scan_all(const Git& git, const std::vector<Step>& steps, const std::function<void(size_t, const std::vector<Change>&, Report&)>& found) {
    Git fast = git;
    size_t state = 0;
    git.each_change(steps, [&](size_t first, const std::vector<Git::Changes>& lists, const std::vector<sv>&) {
        fast.known = {};
        read_ahead(git, steps, first, lists, state, fast.known);
        for (size_t k = 0; k < lists.size(); ++k) {
            Report r = scan(fast, steps[first + k].before, steps[first + k].after, lists[k]);
            found(first + k, lists[k], r);
        }
    });
}

Audit audit(const Git& git, const std::string& from, const std::string& head) {
    Audit a;
    a.from = from;
    a.head = head;
    a.steps = git.steps(from, head);

    struct Entry {
        std::string mode, id;
    };
    std::unordered_map<std::string, Entry> today;
    // From the name that a file has after a step to the one that it has today. For one that is gone it is a zero byte and the last name.
    std::unordered_map<std::string, std::string> name;
    git.each_entry(head, [&](sv mode, sv id, sv path) {
        today[std::string(path)] = {std::string(mode), std::string(id)};
        name.emplace(path, path);
    });

    std::map<std::string, Audit::File> files;
    std::set<std::string> gone;
    scan_all(git, a.steps, [&](size_t step, const std::vector<Change>& changes, Report& r) {
        bool any = false;
        for (const Change& c : changes)
            if (c.status == 'D') name.emplace(c.old_path, std::string(1, '\0') + c.old_path);
        for (Item& i : r.items) {
            // The page says that a file was deleted. What it had in it is not in the project any more.
            // And a file that only moved has nothing in it that was not there before.
            const Change& c = changes.at(i.change);
            if (i.kind == Kind::Deleted || (i.kind == Kind::PastLimit && c.old_id == c.new_id)) continue;
            any = true;
            const auto it = name.find(i.path);
            if (it == name.end() || it->second[0] == '\0') {
                gone.insert(it == name.end() ? i.path : it->second);
                continue;
            }
            Audit::File& f = files[it->second];
            f.path = it->second;
            f.seen.push_back({step, std::move(i), c.new_mode, c.new_id});
        }
        a.unseen += any;
        // Before this step the files had their old names, and the new ones were not there.
        std::vector<std::pair<std::string, std::string>> moved;
        for (const Change& c : changes) {
            if (c.status != 'A' && c.status != 'R') continue;
            const auto it = name.find(c.new_path);
            if (it == name.end()) continue;
            if (c.status == 'R') moved.emplace_back(c.old_path, it->second);
            name.erase(it);
        }
        for (auto& [before, now] : moved) name[std::move(before)] = std::move(now);
    });

    // Some of these things can be over although the file is still there.
    std::set<std::string> ask;
    for (const auto& [path, f] : files)
        if (today.at(path).mode != "160000" && std::any_of(f.seen.begin(), f.seen.end(), [](const Audit::Seen& s) { return s.item.kind == Kind::Characters; })) ask.insert(today.at(path).id);
    std::set<std::string> with;
    git.each(ask, [&](const std::string& id, const std::string& text) {
        if (has_characters(text)) with.insert(id);
    });
    for (auto& [path, f] : files) {
        const Entry& now = today.at(path);
        std::erase_if(f.seen, [&](const Audit::Seen& s) {
            switch (s.item.kind) {
                case Kind::Characters: return !with.count(now.id) && not_shown(path).empty() && !may_hide(path);
                case Kind::Executable: return now.mode != s.new_mode;
                default: return now.mode.substr(0, 3) != s.new_mode.substr(0, 3);  // a file, a link or a submodule
            }
        });
        if (f.seen.empty()) {
            gone.insert(path);
            continue;
        }
        std::set<size_t> steps;
        for (const Audit::Seen& s : f.seen) steps.insert(s.step);
        f.changes = steps.size();
        f.oldest = *steps.rbegin();
        std::stable_sort(f.seen.begin(), f.seen.end(), [](const Audit::Seen& x, const Audit::Seen& y) { return rank(x.item) < rank(y.item); });
        f.same = f.seen[0].new_id == now.id && f.seen[0].new_mode == now.mode;
        a.files.push_back(std::move(f));
    }
    const auto place = [](const Audit::File& f) { return std::pair{rank(f.seen[0].item), f.seen[0].step}; };
    std::stable_sort(a.files.begin(), a.files.end(), [&](const Audit::File& x, const Audit::File& y) { return place(x) < place(y); });
    a.gone = gone.size();

    std::set<std::string> commits;
    for (const Audit::File& f : a.files)
        for (const Audit::Seen& s : f.seen) commits.insert(a.steps[s.step].after);
    a.subjects = git.subjects({commits.begin(), commits.end()});
    return a;
}

}  // namespace rsu
