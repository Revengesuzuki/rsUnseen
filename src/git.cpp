// SPDX-License-Identifier: GPL-3.0-or-later
#include "git.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string_view>

#include "characters.h"
#include "command.h"

namespace rsu {
namespace {

using sv = std::string_view;

#ifdef _WIN32
constexpr const char* kNothing = "NUL";
#else
constexpr const char* kNothing = "/dev/null";
#endif

constexpr const char* kFiltered = ": files are missing in this clone, as after git clone --filter, and nothing is downloaded here. To get them: git fetch --refetch --no-filter";

std::string first_line(const std::string& s) { return s.substr(0, s.find_first_of("\r\n")); }

// A path that git printed, without the line end.
std::string path_line(std::string s) {
    if (s.size() < 2) throw CheckError("git printed something unexpected");
    s.pop_back();
    return s;
}

// A line of an attributes file with x in place of a pattern in quotes, which can have spaces in it and needs none behind it.
std::string without_quotes(const std::string& line) {
    const size_t open = line.find_first_not_of(" \t\r");
    if (open == std::string::npos || line[open] != '"') return line;
    for (size_t i = open + 1; i < line.size(); ++i)
        if (line[i] == '\\') ++i;
        else if (line[i] == '"') return "x " + line.substr(i + 1);
    return line;
}

// Cuts the next NUL-terminated field off the front.
sv field(sv& s) {
    size_t n = s.find('\0');
    if (n == sv::npos) throw CheckError("git printed something unexpected");
    sv f = s.substr(0, n);
    s.remove_prefix(n + 1);
    return f;
}

std::string text_of(const std::filesystem::path& p) {
    const std::u8string s = p.generic_u8string();
    return {s.begin(), s.end()};
}

bool write(const std::filesystem::path& p, const std::string& text) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << text;
    return bool(f.flush());
}

// A path for git fast-import.
std::string in_quotes(const std::string& path) {
    std::string o = "\"";
    for (const char c : path) o += c == '\n' ? "\\n" : c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
    return o + "\"";
}

// Sets variables for one call of git, and puts back what was there.
class Env {
public:
    explicit Env(const std::vector<std::pair<const char*, std::string>>& values) {
        for (const auto& [name, value] : values) {
            const char* old = std::getenv(name);
            before_.emplace_back(name, old ? old : "");
            set_env(name, value);
        }
    }
    ~Env() {
        for (const auto& [name, value] : before_) set_env(name, value);
    }
    Env(const Env&) = delete;
    Env& operator=(const Env&) = delete;

private:
    std::vector<std::pair<const char*, std::string>> before_;
};

// The part of git diff-tree --raw -z about one pair of commits, cut off the front of s.
std::vector<Change> take_list(sv& s) {
    std::vector<Change> list;
    while (!s.empty() && s[0] == ':') {
        sv info = field(s);
        Change c;
        // :100644 100644 <id> <id> M
        auto word = [&] {
            size_t n = info.find(' ');
            sv w = info.substr(0, n);
            info.remove_prefix(n == sv::npos ? info.size() : n + 1);
            return std::string(w);
        };
        info.remove_prefix(1);  // :
        c.old_mode = word();
        c.new_mode = word();
        c.old_id = word();
        c.new_id = word();
        std::string st = word();
        if (st.empty()) throw CheckError("git printed something unexpected");
        c.status = st[0];
        c.old_path = std::string(field(s));
        c.new_path = c.status == 'R' || c.status == 'C' ? std::string(field(s)) : c.old_path;
        list.push_back(std::move(c));
    }
    return list;
}

// Reads the sizes and the added lines out of the diff of one pair of commits.
void read_diff(std::vector<Change>& list, sv patch) {
    // Sections come in the same order as the raw list. A type change has two.
    size_t next = 0;
    Change* cur = nullptr;
    bool second = false, body = false;
    size_t row = 0;  // of the new file
    for (size_t p = 0; p < patch.size();) {
        size_t n = patch.find('\n', p);
        if (n == sv::npos) n = patch.size();
        sv line(patch.data() + p, n - p);
        const size_t start = p;
        p = n + 1;
        if (line.substr(0, 11) == "diff --git ") {
            if (cur && cur->status == 'T' && !second) {
                // The page draws only this half, the new content.
                second = true;
                cur->lines = cur->bytes = 0;
            } else {
                if (next >= list.size()) throw CheckError("the diff does not match the list of changes");
                if (cur) cur->to = start;
                cur = &list[next++];
                cur->from = start;
                second = false;
            }
            body = false;
            continue;
        }
        if (!cur) continue;
        if (!body && line.substr(0, 3) == "@@ ") body = true;
        if (!body) {
            if (line.substr(0, 13) == "Binary files ") cur->binary = true;
            continue;
        }
        ++cur->lines;
        cur->bytes += long(line.size()) + 1;
        // @@ -1,2 +3,4 @@
        if (!line.empty() && line[0] == '@') row = std::strtoul(line.data() + line.find('+') + 1, nullptr, 10);
        if (!line.empty() && line[0] == '+') {
            ++cur->added;
            const auto found = not_shown(line.substr(1), row == 1);
            if (!found.empty() || may_hide(line.substr(1), row == 1)) {
                if (!cur->hidden_lines) cur->hidden_line = row, cur->hidden_first = found.empty() ? 0 : found[0].second;
                cur->hidden += found.size();
                ++cur->hidden_lines;
            } else {
                for (size_t g = 0; g < kGuesses; ++g)
                    if (may_hide(line.substr(1), Guess(g)) && !is_utf8(line) && !cur->unsure[g].count++) cur->unsure[g].first = row;
            }
        }
        if (!line.empty() && (line[0] == '+' || line[0] == ' ')) ++row;
        if (!line.empty() && line[0] == '-') ++cur->removed;
    }
    if (next != list.size()) throw CheckError("the diff does not match the list of changes");
    if (cur) cur->to = patch.size();
}

}  // namespace

bool is_binary(std::string_view data) { return data.substr(0, 8000).find('\0') != sv::npos; }

Git::Git(std::string dir) : dir_(std::move(dir)) {
    ProcessResult v = run_process({"git", "--version"});
    if (v.status != 0) throw CheckError("git is not available: " + first_line(v.err));
    int major = 0, minor = 0;
    if (std::sscanf(v.out.c_str(), "git version %d.%d", &major, &minor) != 2 || major < 2 || (major == 2 && minor < 41))
        throw CheckError("git 2.41 or newer is needed, this is \"" + first_line(v.out) + "\"");
    empty_tree_ = first_line(call({"hash-object", "-t", "tree", "--stdin"}, "", "read the repository"));

    // Names for check-attr count from the folder git runs in, so it has to be the top one.
    // Windows takes the .. in "link/.." for the folder that holds the link, so the names have to be full.
    if (!first_line(call({"rev-parse", "--show-cdup"}, "", "read the repository")).empty()) {
        dir_ = path_line(call({"rev-parse", "--show-toplevel"}, "", "read the repository"));
    }

    // Local attribute files would answer for this machine only. No option of git turns this one off.
    const std::string local = path_line(call({"rev-parse", "--path-format=absolute", "--git-path", "info/attributes"}, "", "read the repository"));
    const std::filesystem::path file(local);
    std::ifstream in(file, std::ios::binary);
    bool first = true;
    for (std::string line; std::getline(in, line); first = false) {
        if (first && line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
        std::istringstream words(without_quotes(line));
        std::string word;
        words >> word;  // the pattern, or a macro
        if (word.empty() || word[0] == '#') continue;
        if (word.rfind("[attr]", 0) == 0) local_words_.insert(word.substr(6));
        while (words >> word) {
            word.erase(0, word.find_first_not_of("-!"));
            local_words_.insert(word.substr(0, word.find('=')));
        }
    }
    for (const char* word : {"linguist-generated", "diff", "binary"})
        if (local_words_.count(word)) throw CheckError(file.string() + " sets " + word + " on this machine only, remove it first");

    // The text behind the @@ of a hunk counts for the size of a diff, and nothing puts this one back to its default.
    if (run_process({"git", "--no-pager", "-C", dir_, "config", "--get-regexp", "^diff\\.default\\.x?funcname$"}).status == 0)
        throw CheckError("the settings of git have diff.default.funcname or diff.default.xfuncname, remove it first");
}

Git::Git(std::shared_ptr<TempFolder> folder, std::string empty_tree) : folder_(std::move(folder)), dir_(text_of(folder_->path())), empty_tree_(std::move(empty_tree)) {}

std::string Git::call(std::vector<std::string> args, const std::string& input, const char* what) const {
    // The user's own attributes file says nothing about what GitHub does.
    // On Windows and macOS git sets core.ignoreCase, and marks would then match names that GitHub leaves alone.
    // The two limits are the defaults of git. Lower ones turn files into binary ones and moved files into new ones.
    // The settings of the repository can name programs for hooks, for its own watcher and for showing output.
    std::vector<std::string> all{"git", "--no-pager", "-C", dir_, "-c", std::string("core.hooksPath=") + kNothing, "-c", "core.fsmonitor=false",
                                 "-c", std::string("core.attributesFile=") + kNothing,
                                 "-c", "core.ignoreCase=false", "-c", "diff.suppressBlankEmpty=false",
                                 "-c", "core.bigFileThreshold=512m", "-c", "diff.renameLimit=1000", "-c", "diff.default.binary=auto"};
    all.insert(all.end(), args.begin(), args.end());
    ProcessResult r = run(all, input);
    if (r.status != 0) {
        const bool gone = r.err.find("promisor remote") != std::string::npos || r.err.find("unable to read") != std::string::npos || r.err.find("not a tree object") != std::string::npos;
        if (gone && filtered()) throw CheckError(std::string("could not ") + what + kFiltered);
        std::string why = first_line(r.err);
        throw CheckError(std::string("could not ") + what + (why.empty() ? "" : ": " + why));
    }
    return std::move(r.out);
}

std::string Git::commit(const std::string& name) const {
    if (name.empty() || name[0] == '-') throw CheckError("\"" + name + "\" is not a commit name");
    return first_line(call({"rev-parse", "--verify", "--quiet", name + "^{commit}"}, "", ("find commit " + name).c_str()));
}

std::string Git::merge_base(const std::string& a, const std::string& b, size_t* count) const {
    const bool shallow = first_line(call({"rev-parse", "--is-shallow-repository"}, "", "read the repository")) == "true";
    const char* what = shallow ? "find the merge base (a shallow clone needs more history, for example fetch-depth: 0)" : "find a commit that is in the history of both";
    const std::string all = call({"merge-base", "--all", a, b}, "", what), base = first_line(all);
    if (count) *count = size_t(std::count(all.begin(), all.end(), '\n'));
    // A commit whose parents are missing can hide a newer merge base than the one that git found.
    if (shallow && !call({"rev-list", "--max-parents=0", a, b, "^" + base}, "", what).empty())
        throw CheckError(std::string("could not ") + what);
    return base;
}

// Renames depend on whether a file counts as binary, so the list needs the same attributes as the diff.
// GitHub ignores -diff and binary, and both use an empty tree.
std::vector<std::string> Git::list_options(bool patch) const {
    if (!patch) return {"--attr-source=" + empty_tree_, "diff-tree", "-r", "-z", "--raw", "--no-abbrev", "-M", "--ignore-submodules=none"};
    return {"--attr-source=" + empty_tree_, "diff-tree", "-r", "-p", "-M", "-U3", "--inter-hunk-context=0",
            "--full-index", "--no-color", "--no-ext-diff", "--no-textconv", "--diff-algorithm=myers", "--indent-heuristic",
            "--submodule=short", "--ignore-submodules=none", "--src-prefix=a/", "--dst-prefix=b/"};
}

std::vector<Change> Git::changes(const std::string& base, const std::string& head, std::string* diff) const {
    const auto ask = [&](bool patch) {
        std::vector<std::string> args = list_options(patch);
        args.insert(args.end(), {base, head});
        return call(std::move(args), "", patch ? "read the diff" : "list the changes");
    };
    const std::string raw = ask(false);
    sv rest = raw;
    std::vector<Change> list = take_list(rest);
    if (!rest.empty()) throw CheckError("git printed something unexpected");
    std::string patch = ask(true);
    read_diff(list, patch);
    if (diff) *diff = std::move(patch);
    return list;
}

std::vector<Step> Git::steps(const std::string& from, const std::string& to) const {
    std::vector<std::string> args{"rev-list", "--first-parent", "--parents", "--timestamp", to};
    if (!from.empty()) args.push_back("^" + from);
    args.push_back("--");
    std::istringstream text(call(std::move(args), "", "read the history"));
    std::vector<Step> out;
    bool whole = true;
    for (std::string line; std::getline(text, line);) {
        std::istringstream words(line);
        Step s;
        std::string time;
        if (!(words >> time >> s.after)) throw CheckError("git printed something unexpected");
        s.time = std::strtoll(time.c_str(), nullptr, 10);  // the largest number when it does not fit
        if (words >> s.before) out.push_back(std::move(s));
        else whole = false;
    }
    if (!whole && first_line(call({"rev-parse", "--is-shallow-repository"}, "", "read the repository")) == "true")
        throw CheckError("this is a shallow clone, and its history ends too early. To get the rest: git fetch --unshallow");
    return out;
}

void Git::each_change(const std::vector<Step>& steps, const std::function<void(size_t, const std::vector<Changes>&, const std::vector<std::string_view>&)>& found) const {
    constexpr size_t kSteps = 1000, kDiffs = 100, kFiles = 5000;  // in one call of git. A long diff needs memory
    const auto ask = [&](size_t from, size_t to, bool patch) {
        // A commit with other parents behind it is compared with the first of those.
        std::string input;
        for (size_t i = from; i < to; ++i) input += steps[i].after + " " + steps[i].before + "\n";
        std::vector<std::string> args = list_options(patch);
        args.push_back("--stdin");
        return call(std::move(args), input, patch ? "read the diff" : "list the changes");
    };
    for (size_t from = 0; from < steps.size(); from += kSteps) {
        const size_t to = std::min(from + kSteps, steps.size());
        const std::string raw = ask(from, to, false);
        sv rest = raw;
        std::vector<Changes> lists(to - from);
        // Git leaves out a commit that changes nothing.
        for (size_t i = from; i < to; ++i)
            if (rest.starts_with(steps[i].after)) field(rest), lists[i - from] = take_list(rest);
        if (!rest.empty()) throw CheckError("git printed something unexpected");
        for (size_t i = from; i < to;) {
            size_t end = i, files = 0;
            while (end < to && end - i < kDiffs && (end == i || files + lists[end - from].size() <= kFiles)) files += lists[end++ - from].size();
            const std::string patch = files ? ask(i, end, true) : "";
            std::vector<Changes> some(std::make_move_iterator(lists.begin() + long(i - from)), std::make_move_iterator(lists.begin() + long(end - from)));
            std::vector<sv> diffs(some.size());
            size_t at = 0, last = some.size();
            const auto close = [&](size_t stop) {
                if (last < some.size()) diffs[last] = sv(patch).substr(at, stop - at), read_diff(some[last], diffs[last]);
            };
            for (size_t k = 0; k < some.size(); ++k) {
                if (some[k].empty()) continue;
                // No line of a diff starts with the name of a commit.
                const std::string line = steps[i + k].after + "\n";
                size_t next = last == some.size() ? (patch.starts_with(line) ? 0 : std::string::npos) : patch.find("\n" + line, at ? at - 1 : 0);
                if (next == std::string::npos) throw CheckError("the diff does not match the list of changes");
                if (last < some.size()) ++next;
                close(next);
                at = next + line.size();
                last = k;
            }
            close(patch.size());
            found(i, some, diffs);
            i = end;
        }
    }
}

std::map<std::string, std::string> Git::subjects(const std::vector<std::string>& commits) const {
    std::map<std::string, std::string> out;
    if (commits.empty()) return out;
    std::string input;
    for (const std::string& id : commits) input += id + "\n";
    const std::string text = call({"cat-file", "--batch"}, input, "read the commits");
    size_t p = 0;
    for (const std::string& id : commits) {
        const size_t n = text.find('\n', p);
        unsigned long long size = 0;
        if (n == std::string::npos || text.compare(p, id.size(), id) != 0 || std::sscanf(text.c_str() + p + id.size(), " commit %llu", &size) != 1 || size > text.size() - n - 1)
            throw CheckError("could not read commit " + id);
        const std::string commit = text.substr(n + 1, size_t(size));
        size_t start = commit.find("\n\n");
        start = start == std::string::npos ? commit.size() : std::min(commit.find_first_not_of('\n', start), commit.size());
        out[id] = first_line(commit.substr(start));
        p = n + 1 + size_t(size) + 1;
    }
    return out;
}

ProcessResult Git::run(const std::vector<std::string>& args, const std::string& input) const {
    if (!folder_) return run_process(args, input);
    // The folder is no repository of the user, so nothing that says where theirs is or how it is set up counts here.
    const Env env({{"GIT_DIR", ""}, {"GIT_COMMON_DIR", ""}, {"GIT_WORK_TREE", ""}, {"GIT_NAMESPACE", ""}, {"GIT_OBJECT_DIRECTORY", ""}, {"GIT_ALTERNATE_OBJECT_DIRECTORIES", ""}, {"GIT_CEILING_DIRECTORIES", ""},
                   {"GIT_CONFIG", ""}, {"GIT_CONFIG_PARAMETERS", ""}, {"GIT_CONFIG_COUNT", ""}, {"GIT_CONFIG_NOSYSTEM", "1"}, {"GIT_CONFIG_GLOBAL", kNothing},
                   // Without these git makes up an address from the name of this machine, and can ask the network for it.
                   {"GIT_COMMITTER_NAME", "rsUnseen"}, {"GIT_COMMITTER_EMAIL", "none"}});
    return run_process(args, input);
}

std::vector<std::string> Git::names(const std::string& a, const std::string& b, const char* which) const {
    const std::string text = call({"diff-tree", "-r", "-z", "--name-only", which ? "--no-renames" : "-M", "--ignore-submodules=none", std::string("--diff-filter=") + (which ? which : "ACDMRTUXB"), a, b}, "", "list the changes");
    std::vector<std::string> out;
    for (sv s = text; !s.empty();) out.emplace_back(field(s));
    return out;
}

Carried Git::carried(const std::string& version, const std::string& from, const std::string& to, const std::string& head) const {
    // A merge writes objects, and where git finds one that is there already it changes the date of that file, also in a
    // repository that it only reads from. The settings and attributes of a repository can name programs for a merge too.
    // So the files that matter are copied into an empty repository among the temporary files, and git merges there.
    const char* what = "put the older version on the new state of the base branch";
    std::set<std::string> paths, folders;
    const auto folder_of = [](const std::string& p) { return p.substr(0, p.rfind('/') + 1); };
    for (const auto& [a, b] : {std::pair{from, version}, std::pair{to, head}}) {
        for (std::string& p : names(a, b, "ACDMTUXB")) paths.insert(std::move(p));
        for (const std::string& p : names(a, b, "A")) folders.insert(folder_of(p));
    }
    Carried out;
    if (paths.empty()) return out;
    // The base branch may have moved one of them. Git finds that out when it has all files that came and went.
    const std::vector<std::string> gone = names(from, to, "D");
    if (std::any_of(gone.begin(), gone.end(), [&](const std::string& p) { return paths.count(p) || folders.count(folder_of(p)); })) {
        paths.insert(gone.begin(), gone.end());
        for (std::string& p : names(from, to, "A")) paths.insert(std::move(p));
    }

    std::set<std::string> ids;
    std::string trees = "feature done\n";
    int mark = 0;
    for (const auto& [name, commit] : {std::pair{"start", from}, std::pair{"before", version}, std::pair{"base-branch", to}, std::pair{"now", head}}) {
        trees += std::string("commit refs/heads/") + name + "\nmark :" + std::to_string(++mark) + "\ncommitter rsUnseen <> 0 +0000\ndata 0\n";
        each_entry(commit, [&](sv mode, sv id, sv name_there) {
            const std::string path(name_there), blob(id);
            if (!paths.count(path)) return;
            if (mode != "160000") ids.insert(blob);
            trees += "M " + std::string(mode) + " " + blob + " " + in_quotes(path) + "\n";
        });
        trees += "\n";
    }
    trees += "done\n";
    std::string list;
    for (const std::string& id : ids) list += id + "\n";

    const auto folder = std::make_shared<TempFolder>();
    const std::filesystem::path inside = folder->path() / ".git";
    std::error_code e;
    if (!folder->path().empty()) std::filesystem::create_directories(inside / "refs" / "heads", e), std::filesystem::create_directories(inside / "objects", e);
    if (folder->path().empty() || !write(inside / "HEAD", "ref: refs/heads/none\n") ||
        !write(inside / "config", empty_tree_.size() == 64 ? "[core]\n\trepositoryformatversion = 1\n[extensions]\n\tobjectFormat = sha256\n" : "[core]\n\trepositoryformatversion = 0\n"))
        throw CheckError(std::string("could not ") + what + ": there is no folder for temporary files");
    const std::shared_ptr<Git> git(new Git(folder, empty_tree_));
    git->call({"index-pack", "--stdin"}, call({"pack-objects", "--stdout", "-q", "--window=0"}, list, what), what);
    git->call({"-c", "core.protectNTFS=false", "-c", "core.protectHFS=false", "-c", "fastimport.unpackLimit=1", "fast-import", "--quiet"}, trees, what);
    const ProcessResult r = git->run({"git", "--no-pager", "-C", git->dir_, "--attr-source=" + empty_tree_, "merge-tree", "--write-tree", "-z", "--name-only", "--no-messages", "--merge-base=start", "before", "base-branch"}, "");
    if (r.status != 0 && r.status != 1) throw CheckError(std::string("could not ") + what + ": " + first_line(r.err));
    sv s = r.out;
    out.before = std::string(field(s));
    if (out.before.size() != empty_tree_.size()) throw CheckError("git printed something unexpected");
    while (!s.empty()) out.both.insert(std::string(field(s)));
    out.now = git->commit("now");
    out.git = git;
    return out;
}

std::string Git::text_diff(const std::string& old_id, const std::string& new_id) const {
    std::string text = "@@ -1 +1 @@\n";
    if (old_id.empty() || new_id.empty()) {
        // Git may not have an empty file to compare with, and nothing gets written here.
        const std::string& id = old_id.empty() ? new_id : old_id;
        const std::string all = blobs({id}).at(id);
        for (size_t p = 0; p < all.size();) {
            const size_t end = std::min(all.find('\n', p), all.size());
            text += (old_id.empty() ? "+" : "-") + all.substr(p, end - p) + "\n";
            p = end + 1;
        }
        return text;
    }
    return call({"--attr-source=" + empty_tree_, "diff", "--text", "-U3", "--inter-hunk-context=0", "--no-color", "--no-ext-diff", "--no-textconv", "--diff-algorithm=myers",
                 "--indent-heuristic", "--src-prefix=a/", "--dst-prefix=b/", old_id, new_id}, "", "read the diff");
}

void Git::each_entry(const std::string& commit, const std::function<void(std::string_view, std::string_view, std::string_view)>& found) const {
    const std::string text = call({"ls-tree", "-r", "-z", "--full-tree", commit}, "", "list the files");
    for (sv s = text; !s.empty();) {
        // 100644 blob <id><tab><path>
        const sv line = field(s);
        const size_t tab = line.find('\t'), id = line.rfind(' ', tab) + 1;
        if (tab == sv::npos || id == 0) throw CheckError("git printed something unexpected");
        found(line.substr(0, line.find(' ')), line.substr(id, tab - id), line.substr(tab + 1));
    }
}

void Git::each_file(const std::string& commit, const std::function<void(const std::string& id, const std::string& path)>& found) const {
    each_entry(commit, [&](sv mode, sv id, sv path) {
        if (mode.starts_with("100")) found(std::string(id), std::string(path));
    });
}

std::multimap<std::string, std::string> Git::files_with(const std::string& commit, const std::set<std::string>& ids) const {
    std::multimap<std::string, std::string> out;
    each_file(commit, [&](const std::string& id, const std::string& path) {
        if (ids.count(id)) out.emplace(id, path);
    });
    return out;
}

std::map<std::string, Mark> Git::marks(const std::string& commit, const std::vector<std::string>& paths) const {
    std::map<std::string, Mark> out;
    if (paths.empty()) return out;
    if (const auto state = known.states.find(commit); state != known.states.end()) {
        const auto& marked = known.marks.at(state->second);
        for (const std::string& p : paths)
            if (const auto it = marked.find(p); it != marked.end()) out.insert(*it);
        if (out.size() == std::set<std::string>(paths.begin(), paths.end()).size()) return out;
        out.clear();
    }
    // info/attributes can also use a macro of the repository.
    if (!local_words_.empty()) {
        for (const std::string& line : macros(commit)) {
            const size_t at = line.find("[attr]");
            const std::string macro = line.substr(at + 6, line.find_first_of(" \t\r", at) - at - 6);
            if (local_words_.count(macro))
                throw CheckError("info/attributes uses " + macro + " on this machine only, remove it first");
        }
    }
    // Git passes over a .gitattributes file that a damaged repository has lost, and
    // the marks in it would be missing. Reading them here ends with an error.
    std::set<std::string> folders{""}, ids, marked;
    for (const std::string& p : paths)
        for (size_t end = p.find('/'); end != std::string::npos; end = p.find('/', end + 1)) folders.insert(p.substr(0, end + 1));
    each_file(commit, [&](const std::string& id, const std::string& path) {
        const size_t name = path.rfind('/') + 1;
        if (path.substr(name) != ".gitattributes") return;
        marked.insert(path.substr(0, name));
        if (folders.count(path.substr(0, name))) ids.insert(id);
    });
    each(ids, [](const std::string&, const std::string&) {});
#ifdef _WIN32
    for (const std::string& p : paths) {
        std::string slashes = p;
        std::replace(slashes.begin(), slashes.end(), '\\', '/');
        if (slashes != p && std::any_of(marked.begin(), marked.end(), [&](const std::string& f) { return p.starts_with(f) || slashes.starts_with(f); }))
            throw CheckError("git for Windows takes the \\ in " + p + " for a folder, so its marks are not known here");
    }
#endif
    return ask({"--attr-source=" + commit}, paths);
}

// The lines that define macros. Git takes them from the top folder only.
std::vector<std::string> Git::macros(const std::string& commit) const {
    std::vector<std::string> out;
    std::istringstream text(call({"cat-file", "--batch"}, commit + ":.gitattributes\n", "read .gitattributes"));
    for (std::string line; std::getline(text, line);)
        if (line.find("[attr]") != std::string::npos) out.push_back(line);
    return out;
}

std::map<std::string, Mark> Git::ask(std::vector<std::string> options, const std::vector<std::string>& paths) const {
    std::map<std::string, Mark> out;
    std::string input;
    for (const auto& p : paths) input += p, input += '\0';
    options.insert(options.end(), {"check-attr", "-z", "--stdin", "linguist-generated"});
    const std::string text = call(std::move(options), input, "read .gitattributes");
    sv s = text;
    for (const std::string& path : paths) {
        // Git answers in the order of the questions.
        if (s.empty() || field(s) != path) throw CheckError("git gave no attributes for " + path);
        field(s);
        sv value = field(s);
        // Linguist takes any value but "false" as yes, even linguist-generated=0.
        out[path] = value == "unspecified"                    ? Mark::None
                    : value == "unset" || value == "false" ? Mark::NotGenerated
                                                              : Mark::Generated;
    }
    return out;
}

std::map<std::string, size_t> Git::mark_lines(const std::string& commit, const std::string& attributes, const std::string& id,
                                              std::set<std::string> paths, size_t limit) const {
    std::map<std::string, size_t> found;
    const size_t folder = attributes.rfind('/') + 1;
    std::string top;
    auto defines_macro = [](const std::string& line) {
        const size_t first = line.find_first_not_of(" \t\r");
        return first != std::string::npos && line.compare(first, 6, "[attr]") == 0;
    };
    for (const std::string& line : macros(commit))
        if (defines_macro(line)) top += line + "\n";
    std::vector<std::string> lines;
    std::istringstream text(blobs({id}).at(id));
    for (std::string line; std::getline(text, line);) {
        // The page loses a first line with a byte order mark, git would skip the mark in a file on disk.
        const bool lost = lines.empty() && line.rfind("\xEF\xBB\xBF", 0) == 0;
        lines.push_back(lost || defines_macro(line) ? "" : line);
    }

    // Git does not say which line decided. It reads from the last line up and the
    // first answer counts, so the end of the file from that line on is enough for
    // the mark. Git gets these ends as the user's own attributes file.
    const TempFolder folder_for_it;
    const std::filesystem::path file = folder_for_it.path().empty() ? folder_for_it.path() : folder_for_it.path() / "attributes";
    auto marked = [&](size_t from) {
        std::string end = top;
        for (size_t i = from; i < lines.size(); ++i) end += lines[i] + "\n";
        std::vector<std::string> names, hits;
        for (const std::string& p : paths) names.push_back(p.substr(folder));
        if (file.empty() || !write(file, end)) return hits;
        for (const auto& [name, mark] : ask({"-c", "core.attributesFile=" + text_of(file), "--attr-source=" + empty_tree_}, names))
            if (mark == Mark::Generated) hits.push_back(attributes.substr(0, folder) + name);
        return hits;
    };
    for (size_t end = lines.size(); limit && !paths.empty() && end; --limit) {
        std::vector<std::string> hits = marked(0);
        if (hits.empty()) break;
        size_t line = 0;
        while (end - line > 1) {
            const size_t middle = line + (end - line) / 2;
            if (auto some = marked(middle); some.empty()) end = middle;
            else line = middle, hits = std::move(some);
        }
        for (const std::string& p : hits) found[p] = line + 1, paths.erase(p);
        end = line;
    }
    return found;
}

bool Git::filtered() const {
    return run({"git", "--no-pager", "-C", dir_, "config", "--get-regexp", "^remote\\..*\\.promisor$"}, "").status == 0;
}

CheckError Git::unreadable(const std::string& id) const { return CheckError("could not read file " + id + (filtered() ? kFiltered : "")); }

std::map<std::string, std::string> Git::blobs(const std::vector<std::string>& ids) const {
    std::map<std::string, std::string> out;
    std::vector<std::string> rest;
    for (const auto& id : ids)
        if (const auto it = known.files.find(id); it != known.files.end()) out.insert(*it);
        else rest.push_back(id);
    if (rest.empty()) return out;
    std::string input;
    for (const auto& id : rest) input += id + "\n";
    const std::string text = call({"cat-file", "--batch"}, input, "read the files");
    size_t p = 0;
    for (const auto& id : rest) {
        size_t n = text.find('\n', p);
        if (n == std::string::npos) throw unreadable(id);
        const std::string head = text.substr(p, n - p);
        unsigned long long size = 0;
        if (head.compare(0, id.size(), id) != 0 || std::sscanf(head.c_str() + id.size(), " blob %llu", &size) != 1 ||
            size > text.size() - n - 1)
            throw unreadable(id);
        out[id] = text.substr(n + 1, size_t(size));
        p = n + 1 + size_t(size) + 1;
    }
    return out;
}

std::map<std::string, unsigned long long> Git::sizes(const std::set<std::string>& ids) const {
    std::map<std::string, unsigned long long> out;
    std::string input;
    for (const auto& id : ids)
        if (const auto it = known.sizes.find(id); it != known.sizes.end()) out.insert(*it);
        else input += id + "\n";
    if (input.empty()) return out;
    std::istringstream answers(call({"cat-file", "--batch-check=%(objecttype) %(objectsize)"}, input, "read the files"));
    for (const auto& id : ids) {
        if (known.sizes.count(id)) continue;
        unsigned long long size = 0;
        if (std::string line; !std::getline(answers, line) || std::sscanf(line.c_str(), "blob %llu", &size) != 1) throw unreadable(id);
        out[id] = size;
    }
    return out;
}

void Git::each(const std::set<std::string>& ids, const std::function<void(const std::string& id, const std::string& data)>& read,
               unsigned long long largest) const {
    std::vector<std::string> some;
    unsigned long long sum = 0;
    const auto next = [&] {
        for (const auto& [id, data] : blobs(some)) read(id, data);
        some.clear();
        sum = 0;
    };
    for (const auto& [id, size] : sizes(ids)) {
        if (size > largest) continue;
        some.push_back(id);
        if ((sum += size) > 64000000) next();
    }
    next();
}

}  // namespace rsu
