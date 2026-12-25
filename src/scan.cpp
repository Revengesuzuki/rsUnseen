// SPDX-License-Identifier: GPL-3.0-or-later
#include "scan.h"

#include <algorithm>
#include <set>

#include "generated.h"

namespace rsu {
namespace {

const std::string kSubmodule = "160000", kSymlink = "120000", kExecutable = "100755", kNone = "000000";

bool is_file(const std::string& mode) { return mode == "100644" || mode == "100755" || mode == "100664"; }

// Formats the GitHub docs list as rendered pictures. SVG is text to git.
bool is_picture(const std::string& path) {
    std::string e;
    for (size_t i = path.rfind('.'); i != std::string::npos && i < path.size(); ++i)
        e += path[i] >= 'A' && path[i] <= 'Z' ? char(path[i] + 32) : path[i];
    for (const char* p : {".png", ".jpg", ".jpeg", ".gif", ".psd"})
        if (e == p) return true;
    return false;
}

struct Side {
    bool generated = false;
    std::string proof;
};

std::string describe(const GeneratedHit& h) {
    if (h.line) return "GitHub detects it as generated (" + h.rule + "), line " + std::to_string(h.line) + ": " + h.text;
    return "GitHub detects it as generated (" + h.rule + ")" + (h.text.empty() ? "" : ": " + h.text);
}

// One side of the change. data is null when the file was not read.
Side side(const std::string& path, Mark mark, const std::string* data) {
    if (mark == Mark::Generated) return {true, "linguist-generated is set for it in .gitattributes"};
    if (mark == Mark::NotGenerated) return {};
    GeneratedHit h = generated_by_path(path);
    if (!h && data && data->substr(0, 8000).find('\0') == std::string::npos) h = generated_by_content(path, *data);
    if (h) return {true, describe(h)};
    return {};
}

}  // namespace

size_t Report::hidden_here() const {
    return size_t(std::count_if(items.begin(), items.end(), [](const Item& i) { return i.hidden_here; }));
}

const char* name(Kind k) {
    switch (k) {
        case Kind::Generated: return "generated";
        case Kind::Large: return "large";
        case Kind::Binary: return "binary";
        case Kind::Deleted: return "deleted";
        case Kind::Submodule: return "submodule";
        case Kind::Executable: return "executable";
        case Kind::FileType: return "file-type";
        case Kind::PastLimit: return "past-limit";
    }
    return "";
}

const char* name(Shown s) {
    switch (s) {
        case Shown::Closed: return "closed";
        case Shown::MayClose: return "may be closed";
        case Shown::Partly: return "partly shown";
    }
    return "";
}

bool too_large(long lines, long bytes, size_t files) {
    // With one or two files each of them is loaded on its own.
    if (files < 3) return lines > kMaxLines;
    const long n = long(std::min(files, kMaxFiles));
    return lines > std::max(400L, 3000 / n) || bytes > std::max(16000L, 120000 / n);
}

Report scan(const Git& git, const std::string& base, const std::string& head) {
    Report rep;
    rep.base = base;
    rep.head = head;
    const std::vector<Change> changes = git.changes(base, head);
    rep.files = changes.size();

    std::vector<std::string> old_paths, new_paths;
    for (const Change& c : changes) {
        if (is_file(c.old_mode)) old_paths.push_back(c.old_path);
        if (is_file(c.new_mode)) new_paths.push_back(c.new_path);
    }
    const auto old_marks = git.marks(base, old_paths);
    const auto new_marks = git.marks(head, new_paths);

    // Content is read only where the path and the marks leave the question open.
    std::set<std::string> want;
    auto needs = [](const std::string& path, Mark m) {
        return m == Mark::None && !generated_by_path(path) &&
               (has_content_rule(path) || path.find("public/") != std::string::npos);
    };
    for (const Change& c : changes) {
        if (c.binary || !is_file(c.new_mode) || c.old_id == c.new_id) continue;
        if (needs(c.new_path, new_marks.at(c.new_path))) want.insert(c.new_id);
        if (is_file(c.old_mode) && needs(c.old_path, old_marks.at(c.old_path))) want.insert(c.old_id);
    }
    const auto blobs = git.blobs({want.begin(), want.end()});
    auto data = [&](const std::string& id) {
        auto it = blobs.find(id);
        return it == blobs.end() ? nullptr : &it->second;
    };

    std::set<std::string> unseen;
    for (size_t at = 0; at < changes.size(); ++at) {
        const Change& c = changes[at];
        auto add = [&](Kind k, Shown s, std::string proof) -> Item& {
            unseen.insert(c.new_path);
            rep.items.push_back({k, s, c.new_path, c.old_path == c.new_path ? "" : c.old_path, c.added, c.removed,
                                 std::move(proof), false});
            return rep.items.back();
        };
        // Git and the page use the same order here.
        const bool listed = at < kMaxFiles;
        if (!listed) {
            add(Kind::PastLimit, Shown::Closed,
                "file " + std::to_string(at + 1) + " of " + std::to_string(changes.size()) + ", the page stops after 3,000");
            // Only the question whether the change closed the file itself is left.
            if (c.binary || !is_file(c.old_mode) || !is_file(c.new_mode)) continue;
        }
        if (c.old_mode == kSubmodule || c.new_mode == kSubmodule) {
            auto id = [](const std::string& s) { return s.substr(0, 10); };
            add(Kind::Submodule, Shown::Partly,
                c.old_mode != kSubmodule   ? "new submodule at " + id(c.new_id)
                : c.new_mode != kSubmodule ? "submodule removed, it was at " + id(c.old_id)
                                           : "moved from " + id(c.old_id) + " to " + id(c.new_id) +
                                                 ", the page names the commits and not their changes");
            continue;
        }
        if (c.new_mode == kNone) {
            add(Kind::Deleted, Shown::Closed, "the page says the file was deleted and keeps its content closed");
            continue;
        }
        if (c.old_mode != kNone && (c.old_mode == kSymlink) != (c.new_mode == kSymlink))
            add(Kind::FileType, Shown::Partly,
                c.new_mode == kSymlink ? "a file became a symbolic link, the page does not show the content it had"
                                       : "a symbolic link became a file, the page does not show where the link pointed "
                                         "and may call the file deleted");
        if (c.old_mode == kNone && c.new_mode == kExecutable)
            add(Kind::Executable, Shown::Partly, "new file with mode 100755, the page does not show the mode");

        if (c.old_id == c.new_id || !is_file(c.new_mode)) continue;
        if (c.binary) {
            if (!is_picture(c.new_path)) add(Kind::Binary, Shown::Closed, "binary file, the page shows no content");
            continue;
        }
        if (c.lines == 0) continue;  // empty file

        const Side now = side(c.new_path, new_marks.at(c.new_path), data(c.new_id));
        const std::string size = std::to_string(c.lines) + " diff lines, " + std::to_string(c.bytes) + " bytes";
        if (now.generated) {
            const bool hidden_here = is_file(c.old_mode) && c.status != 'C' &&
                                     !side(c.old_path, old_marks.at(c.old_path), data(c.old_id)).generated;
            if (!listed && !hidden_here) continue;
            Item& it = add(Kind::Generated, Shown::Closed, now.proof);
            it.hidden_here = hidden_here;
            if (hidden_here) it.proof += ", and that was not so before this change";
        } else if (listed && c.lines > kMaxLines) {
            add(Kind::Large, Shown::Closed, size + ", over the limit of 20,000 lines");
        } else if (listed && too_large(c.lines, c.bytes, changes.size())) {
            add(Kind::Large, Shown::MayClose, size);
        }
    }
    rep.unseen_files = unseen.size();
    return rep;
}

}  // namespace rsu
