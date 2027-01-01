// SPDX-License-Identifier: GPL-3.0-or-later
#include "report.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <random>
#include <utility>
#include <vector>

#include "characters.h"

namespace rsu {
namespace {

using namespace std::string_literals;

struct Group {
    Kind kind;
    Shown shown;
    const char* title;
};

const Group kGroups[] = {
    {Kind::Generated, Shown::Closed, "Closed as generated"},
    {Kind::Large, Shown::Closed, "Too large for the page"},
    {Kind::Large, Shown::MayClose, "Closed as large, unless the page loads the file on its own"},
    {Kind::Binary, Shown::Closed, "Binary, no content shown"},
    {Kind::Picture, Shown::Partly, "Drawn as a picture, changed lines not shown"},
    {Kind::Submodule, Shown::Partly, "Submodules, changed lines not shown"},
    {Kind::Lfs, Shown::Partly, "Git LFS, content not shown"},
    {Kind::Characters, Shown::Partly, "Characters that the page does not show"},
    {Kind::Executable, Shown::Partly, "File modes not shown"},
    {Kind::Symlink, Shown::Partly, "Symbolic links, shown like text files"},
    {Kind::FileType, Shown::Partly, "Changed into a symbolic link or back, old content not shown"},
    {Kind::Deleted, Shown::Closed, "Deleted, old content closed"},
    {Kind::PastLimit, Shown::Closed, "Past the 3,000 files the page lists"},
};

constexpr size_t kBlocks = 20;  // changes in the job summary

constexpr const char* kNotice = "New files that may take the place of removed or moved ones";

std::vector<const Item*> pick(const Report& r, const Group& g) {
    std::vector<const Item*> v;
    for (const Item& i : r.items)
        if (!i.hidden_here && !i.notice && i.kind == g.kind && i.shown == g.shown) v.push_back(&i);
    return v;
}

std::string change(const Item& i) {
    if (i.kind == Kind::Binary || i.kind == Kind::Submodule || (i.kind != Kind::Deleted && i.added + i.removed == 0)) return "";
    return "+" + std::to_string(i.added) + " -" + std::to_string(i.removed);
}

std::string many(const Report& r) {
    if (r.files <= kMaxFiles) return "";
    return "The page lists the first 3,000 files. This pull request has " + std::to_string(r.files) + ".";
}

// Control characters, direction marks and others that never go into the report as they
// are, not even where not_shown() leaves them out.
bool unseen(unsigned u) {
    return u < 0x20 || (u >= 0x7F && u <= 0x9F) || u == 0x61C || (u >= 0x200B && u <= 0x200F) || (u >= 0x202A && u <= 0x202E) ||
           (u >= 0x2066 && u <= 0x2069) || (u >= 0xFFF9 && u <= 0xFFFB) || (u >= 0xE0000 && u <= 0xE007F);
}

std::string json_string(const std::string& s) {
    std::string o = "\"";
    for (size_t i = 0; i < s.size();) {
        unsigned u = 0;
        const size_t n = character(s, i, u);
        char b[8];
        if (n == 0) o += "\\ufffd";
        else if (u == '"' || u == '\\') o += '\\', o += char(u);
        else if (u < 0x20 || u == 0x7f) std::snprintf(b, sizeof b, "\\u%04x", u), o += b;
        else o.append(s, i, n);
        i += n ? n : 1;
    }
    return o + "\"";
}

// Text inside a Markdown table cell.
std::string cell(const std::string& s) {
    std::string o;
    const std::string text = visible(s);
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        switch (c) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '|': o += "&#124;"; break;
            case '`': o += "&#96;"; break;
            case '@': o += "&#64;"; break;
            case ':': o += i + 1 < text.size() && text[i + 1] != ' ' ? "<span>:</span>" : ":"; break;  // :bug: is a picture
            case '$': o += "<span>$</span>"; break;  // $`x`$ is a formula, also with &#96;
            case '\\': case '*': case '_': case '[': case ']': case '~': case '#': o += '\\'; o += c; break;
            default: o += c;
        }
    }
    return o;
}

std::string code(const std::string& s) {
    std::string o = "<code>";
    for (char c : visible(s)) {
        switch (c) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '|': o += "&#124;"; break;
            case '`': o += "&#96;"; break;
            case '*': o += "&#42;"; break;
            case '_': o += "&#95;"; break;
            case '@': o += "&#64;"; break;
            case '\\': o += "&#92;"; break;
            case '[': o += "&#91;"; break;
            case '~': o += "&#126;"; break;
            default: o += c;
        }
    }
    return o + "</code>";
}

std::string command_value(const std::string& s, bool property) {
    std::string o;
    for (char c : s) {
        if (c == '%') o += "%25";
        else if (c == '\r') o += "%0D";
        else if (c == '\n') o += "%0A";
        else if (property && c == ':') o += "%3A";
        else if (property && c == ',') o += "%2C";
        else o += c;
    }
    return o;
}

}  // namespace

std::string without_commands(const std::string& text) {
    // The end marker has to be something a pull request cannot guess.
    std::random_device random;
    std::string token = "rsunseen-";
    for (int i = 0; i < 4; ++i) {
        char b[9];
        std::snprintf(b, sizeof b, "%08x", random());
        token += b;
    }
    return "::stop-commands::" + token + "\n" + text + "::" + token + "::\n";
}

std::string summary(const Report& r) {
    if (r.files == 0) return "No files changed.";
    if (r.items.empty())
        return (r.files == 1 ? "The only changed file is" : "All " + std::to_string(r.files) + " changed files are") +
               " open on the page, going by the rules this tool knows.";
    return std::to_string(r.unseen_files) + " of " + std::to_string(r.files) +
           (r.files == 1 ? " changed file has" : " changed files have") + " something the page does not show, or may not show.";
}

std::string visible(const std::string& s) {
    std::string o;
    char b[16];
    const auto more = not_shown(s);
    const bool utf8 = is_utf8(s);
    auto next = more.begin();
    for (size_t i = 0; i < s.size();) {
        unsigned u = 0;
        const size_t n = character(s, i, u);
        const bool listed = next != more.end() && next->first == i;
        if (listed) ++next;
        if (n && !listed && !unseen(u)) {
            o.append(s, i, n);
        } else {
            // In another encoding the bytes can be something else than this character.
            for (size_t k = 0; k < (utf8 ? 1 : std::max<size_t>(n, 1)); ++k) {
                if (!utf8) u = static_cast<unsigned char>(s[i + k]);
                std::snprintf(b, sizeof b, n < 2 || !utf8 ? "\\x%02x" : n < 4 ? "\\u%04x" : "\\u{%x}", u);
                o += b;
            }
        }
        i += n ? n : 1;
    }
    return o;
}

// For somebody who sees a report for the first time.
const char* closed(const Report& r) {
    const bool any = std::any_of(r.items.begin(), r.items.end(), [](const Item& i) { return i.shown != Shown::Partly; });
    return any ? "\"Closed\" means that the page shows a button or a short message, and not the change." : "";
}

std::string how_to_see(const Report& r) { return "git diff " + r.base.substr(0, 10) + " " + r.head.substr(0, 10) + " -- <file>"; }

std::string text_report(const Report& r, bool all) {
    const size_t limit = all ? size_t(-1) : 20;
    std::string o = "rsUnseen: " + r.base.substr(0, 10) + ".." + r.head.substr(0, 10) + "\n" + summary(r) + "\n";
    if (std::string m = many(r); !m.empty()) o += m + "\n";
    if (std::string c = closed(r); !c.empty()) o += c + "\n";
    auto row = [&](const Item& i) {
        o += "  " + visible(i.path);
        if (std::string c = change(i); !c.empty()) o += "  " + c;
        o += "\n";
        if (!i.old_path.empty()) o += "      renamed from " + visible(i.old_path) + "\n";
        o += "      " + visible(i.proof) + "\n";
    };
    if (size_t n = r.hidden_here()) {
        o += "\nERROR: " + std::to_string(n) + (n == 1 ? " file is" : " files are") + " changed and closed by the same pull request\n";
        for (const Item& i : r.items)
            if (i.hidden_here) row(i);
    }
    if (const auto v = r.notices(); !v.empty()) {
        o += "\nNOTICE: " + std::to_string(v.size()) + (v.size() == 1 ? " new file may take the place of a removed or moved one, and the page does not show it\n"
                                                                         : " new files may take the place of removed or moved ones, and the page does not show them\n");
        for (size_t i = 0; i < v.size() && i < limit; ++i) row(*v[i]);
        if (v.size() > limit) o += "  and " + std::to_string(v.size() - limit) + " more, use --all to list them\n";
    }
    for (const Group& g : kGroups) {
        const auto v = pick(r, g);
        if (v.empty()) continue;
        o += "\n" + std::string(g.title) + ": " + std::to_string(v.size()) + "\n";
        for (size_t i = 0; i < v.size() && i < limit; ++i) row(*v[i]);
        if (v.size() > limit) o += "  and " + std::to_string(v.size() - limit) + " more, use --all to list them\n";
    }
    if (!r.items.empty()) o += "\nTo see one of these changes: " + how_to_see(r) + "\n";
    return o;
}

static std::string count_of(size_t n, const char* one, const char* more) { return std::to_string(n) + " " + (n == 1 ? one : more); }

std::vector<std::string> since_lines(const Report& r, const Since& s) {
    std::vector<std::string> v;
    if (s.version == r.head) return {"This is the same version as before."};
    if (s.files.empty()) v.push_back("The author changed nothing since then.");
    else v.push_back("The author changed " + count_of(s.files.size(), "file", "files") + " since then.");
    if (const auto n = size_t(std::count_if(s.files.begin(), s.files.end(), [](const Since::File& f) { return !f.items.empty(); })))
        v.push_back((s.files.size() == 1 ? "It has" : std::to_string(n) + " of them " + (n == 1 ? "has" : "have")) + std::string(" something that the page of the pull request does not show."));
    if (s.moved && s.all > s.files.size()) v.push_back("The two versions differ in " + count_of(s.all, "file", "files") + ". What came from the base branch is left out here.");
    if (s.elsewhere)
        v.push_back(count_of(s.elsewhere, "file that did not change since then is", "files that did not change since then are") + " still closed by this pull request. The report without --since names " + (s.elsewhere == 1 ? "it." : "them."));
    return v;
}

std::vector<std::string> since_notes(const Since::File& f) {
    std::vector<std::string> v;
    if (f.both) v.push_back("the base branch changed the same place, and this shows how the author put the two together. The removed lines between <<<<<<< and >>>>>>> are the two sides");
    if (f.change.status == 'D') v.push_back("the file is not there any more");
    if (f.change.old_mode != f.change.new_mode && f.change.status != 'A' && f.change.status != 'D') v.push_back("the mode was " + f.change.old_mode + " and is " + f.change.new_mode);
    for (const Item* i : f.items) v.push_back((i->hidden_here ? "ERROR, closed by the same pull request: " : i->notice ? "NOTICE, may take the place of another file: " : "not all of it on the page: ") + i->proof);
    return v;
}

static std::string size_of(const Change& c) { return c.binary ? "" : "+" + std::to_string(c.added) + " -" + std::to_string(c.removed); }

std::string since_report(const Report& r, const Since& s, bool all) {
    std::string o = "rsUnseen: since " + s.version.substr(0, 10) + ", now " + r.head.substr(0, 10) + "\n";
    for (const std::string& line : since_lines(r, s)) o += line + "\n";
    if (!s.files.empty()) o += "\n";
    size_t left = all ? size_t(-1) : 100;
    for (const Since::File& f : s.files) {
        if (!left--) {
            o += "  and " + std::to_string(s.files.size() - 100) + " more, use --all to list them\n";
            break;
        }
        o += "  " + visible(f.change.new_path);
        if (const std::string n = size_of(f.change); !n.empty()) o += "  " + n;
        o += "\n";
        if (f.change.old_path != f.change.new_path) o += "      renamed from " + visible(f.change.old_path) + "\n";
        for (const std::string& note : since_notes(f)) o += "      " + visible(note) + "\n";
    }
    if (!s.files.empty()) o += "\nTo read these changes: add --format html > page.html and open that file\n";
    return o;
}

static std::string fields(const Item& i) {
    return "\"kind\": " + json_string(name(i.kind)) + ", \"shown\": " + json_string(name(i.shown)) + ", \"added\": " + std::to_string(i.added) + ", \"removed\": " + std::to_string(i.removed) +
           ", \"error\": " + (i.hidden_here ? "true" : "false") + ", \"notice\": " + (i.notice ? "true" : "false") + ", \"proof\": " + json_string(i.proof);
}

std::string json_report(const Report& r, const Since* since) {
    std::string o = "{\n  \"base\": " + json_string(r.base) + ",\n  \"head\": " + json_string(r.head) +
                    ",\n  \"files\": " + std::to_string(r.files) + ",\n  \"unseen_files\": " + std::to_string(r.unseen_files) +
                    ",\n  \"errors\": " + std::to_string(r.hidden_here()) + ",\n  \"items\": [";
    for (size_t k = 0; k < r.items.size(); ++k) {
        const Item& i = r.items[k];
        o += k ? ",\n    {" : "\n    {";
        o += "\"path\": " + json_string(i.path);
        if (!i.old_path.empty()) o += ", \"old_path\": " + json_string(i.old_path);
        o += ", " + fields(i) + "}";
    }
    o += r.items.empty() ? "]" : "\n  ]";
    if (since) {
        o += ",\n  \"since\": " + json_string(since->version) + ",\n  \"since_files\": [";
        for (size_t k = 0; k < since->files.size(); ++k) {
            const Since::File& f = since->files[k];
            o += k ? ",\n    {" : "\n    {";
            o += "\"path\": " + json_string(f.change.new_path);
            if (f.change.old_path != f.change.new_path) o += ", \"old_path\": " + json_string(f.change.old_path);
            o += ", \"added\": " + std::to_string(f.change.added) + ", \"removed\": " + std::to_string(f.change.removed) + ", \"both\": " + (f.both ? "true" : "false") +
                 ", \"unseen\": " + (f.items.empty() ? "false" : "true") + "}";
        }
        o += since->files.empty() ? "]" : "\n  ]";
    }
    return o + "\n}\n";
}

// 2026-12-31, in UTC
static std::string day(long long seconds) {
    constexpr long long kLast = 253402300799;  // of the year 9999. Anybody can write any date into a commit
    const std::chrono::year_month_day d{std::chrono::floor<std::chrono::days>(std::chrono::sys_seconds{std::chrono::seconds{std::clamp(seconds, 0LL, kLast)}})};
    char b[32];
    std::snprintf(b, sizeof b, "%04d-%02u-%02u", int(d.year()), unsigned(d.month()), unsigned(d.day()));
    return b;
}

std::vector<std::string> audit_lines(const Audit& a) {
    if (a.steps.empty()) return {"There are no changes to look at."};
    // The clocks of the people who made the commits need not agree.
    const auto [first, last] = std::minmax_element(a.steps.begin(), a.steps.end(), [](const Step& x, const Step& y) { return x.time < y.time; });
    std::vector<std::string> v{count_of(a.steps.size(), "change", "changes") + " from " + day(first->time) + " to " + day(last->time) + ". " +
                               (a.unseen ? std::to_string(a.unseen) : "None"s) + " of them had something that a pull request page does not show, or may not show."};
    if (!a.unseen) return v;
    const auto files = [](size_t n) { return count_of(n, "file with something like that is", "files with something like that are"); };
    const std::string over = " gone, or not like that any more.";
    if (a.files.empty()) return v.push_back(files(a.gone) + over), v;
    v.push_back(files(a.files.size()) + " in the project today." + (a.gone ? " " + std::to_string(a.gone) + " more " + (a.gone == 1 ? "is" : "are") + over : ""));
    v.push_back("This says what the page left out, and not that anything is wrong with it.");
    return v;
}

std::string audit_title(const Audit::File& f) {
    const Item& i = f.seen[0].item;
    if (i.hidden_here) return "Changed and closed by the same change";
    if (i.notice && i.kind != Kind::PastLimit) return kNotice;
    for (const Group& g : kGroups)
        if (g.kind == i.kind && g.shown == i.shown) return g.title;
    return "";
}

std::vector<std::string> audit_notes(const Audit& a, const Audit::File& f) {
    const Audit::Seen& s = f.seen[0];
    const Step& step = a.steps[s.step];
    std::vector<std::string> v{s.item.proof};
    const std::string size = change(s.item);
    v.push_back("in " + step.after.substr(0, 10) + ", " + day(step.time) + (size.empty() ? "" : ", " + size) + (f.same ? ", and the file is still the same" : "") + (a.subjects.at(step.after).empty() ? "" : ": " + a.subjects.at(step.after)));
    if (s.item.path != f.path) v.push_back("the file was called " + s.item.path + " then");
    // Something else about the same file.
    std::vector<Kind> told{s.item.kind};
    for (const Audit::Seen& other : f.seen) {
        if (std::find(told.begin(), told.end(), other.item.kind) != told.end()) continue;
        told.push_back(other.item.kind);
        v.push_back("also in " + a.steps[other.step].after.substr(0, 10) + ", " + day(a.steps[other.step].time) + ": " + other.item.proof);
    }
    if (f.changes > 1)
        v.push_back(count_of(f.changes, "", "changes") + " of this file had something like that, the first in " + a.steps[f.oldest].after.substr(0, 10) + ", " + day(a.steps[f.oldest].time));
    return v;
}

std::string audit_report(const Audit& a, bool all) {
    std::string o = "rsUnseen: history of " + a.head.substr(0, 10) + (a.from.empty() ? "" : " since " + a.from.substr(0, 10)) + "\n";
    for (const std::string& line : audit_lines(a)) o += line + "\n";
    const size_t limit = all ? size_t(-1) : 20;
    for (size_t i = 0; i < a.files.size();) {
        const std::string title = audit_title(a.files[i]);
        size_t end = i;
        while (end < a.files.size() && audit_title(a.files[end]) == title) ++end;
        o += "\n" + title + ": " + std::to_string(end - i) + "\n";
        if (a.files[i].seen[0].item.kind == Kind::PastLimit && !a.files[i].seen[0].item.hidden_here && !all) {
            // They come from a few large changes.
            for (size_t k = i, next; k < end; k = next) {
                const size_t step = a.files[k].seen[0].step;
                for (next = k; next < end && a.files[next].seen[0].step == step;) ++next;
                const std::string& id = a.steps[step].after;
                o += "  " + count_of(next - k, "file", "files") + " in " + id.substr(0, 10) + ", " + day(a.steps[step].time) + visible(": " + a.subjects.at(id)) + "\n";
            }
            o += "  use --all to list the files\n";
            i = end;
            continue;
        }
        for (size_t k = i; k < end && k - i < limit; ++k) {
            o += "  " + visible(a.files[k].path) + "\n";
            for (const std::string& note : audit_notes(a, a.files[k])) o += "      " + visible(note) + "\n";
        }
        if (end - i > limit) o += "  and " + std::to_string(end - i - limit) + " more, use --all to list them\n";
        i = end;
    }
    if (!a.files.empty()) o += "\nTo read these changes: add --format html > page.html and open that file, or git diff <commit>^ <commit> -- <file>\n";
    return o;
}

std::string audit_json(const Audit& a) {
    std::string o = "{\n  \"head\": " + json_string(a.head) + (a.from.empty() ? "" : ",\n  \"from\": " + json_string(a.from)) + ",\n  \"changes\": " + std::to_string(a.steps.size()) +
                    ",\n  \"unseen_changes\": " + std::to_string(a.unseen) + ",\n  \"gone_files\": " + std::to_string(a.gone) + ",\n  \"files\": [";
    for (size_t k = 0; k < a.files.size(); ++k) {
        const Audit::File& f = a.files[k];
        o += std::string(k ? "," : "") + "\n    {\"path\": " + json_string(f.path) + ", \"same\": " + (f.same ? "true" : "false") + ", \"items\": [";
        for (size_t n = 0; n < f.seen.size(); ++n) {
            const Item& i = f.seen[n].item;
            const Step& s = a.steps[f.seen[n].step];
            o += std::string(n ? "," : "") + "\n      {\"commit\": " + json_string(s.after) + ", \"parent\": " + json_string(s.before) + ", \"date\": " + json_string(day(s.time)) + ", \"subject\": " + json_string(a.subjects.at(s.after)) +
                 ", \"path\": " + json_string(i.path) + ", " + fields(i) + "}";
        }
        o += "\n    ]}";
    }
    return o + (a.files.empty() ? "]" : "\n  ]") + "\n}\n";
}

// The lines go into a block of code. The fence is longer than any row of ` in them.
static std::string fenced(const char* language, const std::string& lines) {
    size_t most = 2, now = 0;
    for (const char c : lines) now = c == '`' ? now + 1 : 0, most = std::max(most, now);
    const std::string fence(most + 1, '`');
    return fence + language + "\n" + lines + fence + "\n";
}

static std::string block(const std::string& path, const std::string& lines) {
    return "\n<details open><summary>" + code(path) + "</summary>\n\n" + fenced("diff", lines) + "\n</details>\n";
}

std::string audit_summary(const Audit& a) {
    constexpr size_t kEnough = 900000;  // GitHub drops a summary of more than 1 MiB
    std::string text = audit_report(a, false);
    if (text.size() > kEnough) text = text.substr(0, text.rfind('\n', kEnough) + 1) + "The rest is in the job log.\n";
    return "### rsUnseen\n\n" + fenced("", text);
}

std::string markdown_report(const Report& r, const std::function<std::string(const Item&)>& diff) {
    const size_t limit = 100, enough = 700000;  // GitHub drops a summary of more than 1 MiB
    std::string o = "### rsUnseen\n\n" + summary(r) + "\n";
    if (std::string m = many(r); !m.empty()) o += "\n" + m + "\n";
    if (std::string c = closed(r); !c.empty()) o += "\n" + c + "\n";
    auto table = [&](const std::vector<const Item*>& v) {
        size_t i = 0;
        if (o.size() < enough) o += "\n| File | Change | Why |\n| --- | --- | --- |\n";
        for (; i < v.size() && i < limit; ++i) {
            const std::string row = "| " + code(v[i]->path) + (v[i]->old_path.empty() ? "" : "<br>from " + code(v[i]->old_path)) + " | " +
                                    change(*v[i]) + " | " + cell(v[i]->proof) + " |\n";
            if (o.size() + row.size() > enough) break;
            o += row;
        }
        if (v.size() > i) o += "\n" + (i ? "and "s : ""s) + std::to_string(v.size() - i) + " more in the job log\n";
    };
    size_t blocks = 0;
    const auto show = [&](const std::vector<const Item*>& v) {
        for (const Item* i : v) {
            if (!diff || blocks == kBlocks) return;
            const std::string lines = diff(*i);
            if (lines.empty() || o.size() + 2 * lines.size() > enough / 2) continue;
            o += block(i->path, lines);
            ++blocks;
        }
    };
    std::vector<const Item*> bad;
    for (const Item& i : r.items)
        if (i.hidden_here) bad.push_back(&i);
    if (!bad.empty()) {
        o += "\n#### Changed and closed by the same pull request: " + std::to_string(bad.size()) + "\n";
        table(bad);
        show(bad);
    }
    if (const auto v = r.notices(); !v.empty()) {
        o += "\n#### " + std::string(kNotice) + ": " + std::to_string(v.size()) + "\n";
        table(v);
        show(v);
    }
    for (const Group& g : kGroups) {
        const auto v = pick(r, g);
        if (v.empty()) continue;
        o += "\n<details><summary>" + std::string(g.title) + ": " + std::to_string(v.size()) + "</summary>\n";
        table(v);
        o += "\n</details>\n";
    }
    if (!r.items.empty()) o += "\nTo see one of these changes in a clone: `" + how_to_see(r) + "`\n";
    return o;
}

std::string since_summary(const Report& r, const Since& s, const std::function<std::string(const Since::File&)>& diff, size_t used) {
    const size_t limit = 100, enough = 900000;  // with what is there already, GitHub takes 1 MiB
    std::string o = "\n### Since " + s.version.substr(0, 10) + "\n";
    for (const std::string& line : since_lines(r, s)) o += "\n" + cell(line) + "\n";
    if (s.files.empty()) return o;
    o += "\n| File | Change | |\n| --- | --- | --- |\n";
    size_t i = 0;
    for (; i < s.files.size() && i < limit; ++i) {
        const Since::File& f = s.files[i];
        std::string row = "| " + code(f.change.new_path) + (f.change.old_path == f.change.new_path ? "" : "<br>from " + code(f.change.old_path)) + " | " + size_of(f.change) + " | ";
        bool first = true;
        for (const std::string& note : since_notes(f)) row += (first ? "" : "<br>") + cell(note), first = false;
        row += " |\n";
        if (used + o.size() + row.size() > enough) break;
        o += row;
    }
    if (s.files.size() > i) o += "\nand " + std::to_string(s.files.size() - i) + " more in the job log\n";
    size_t blocks = 0;
    for (const Since::File& f : s.files) {
        if (blocks == kBlocks) break;
        const std::string lines = diff(f);
        if (lines.empty() || used + o.size() + 2 * lines.size() + 2000 > enough) continue;
        o += block(f.change.new_path, lines);
        ++blocks;
    }
    if (blocks < s.files.size()) o += "\n" + std::to_string(s.files.size() - blocks) + " more " + (s.files.size() - blocks == 1 ? "file has its" : "files have their") + " lines only on the page that `--format html` writes.\n";
    return o;
}

std::string annotations(const Report& r) {
    auto command = [](const char* kind, const std::string& path, size_t line, const std::string& title, const std::string& text) {
        // The page leaves out an error without a line.
        return "::" + std::string(kind) + " file=" + command_value(path, true) + ",line=" + std::to_string(line) + ",title=" + title +
               "::" + command_value(visible(text), false) + "\n";
    };
    // GitHub keeps the first 10 errors, so the lines that explain most come first.
    std::map<std::pair<std::string, size_t>, std::vector<const Item*>> marks;
    std::string files;
    for (const Item& i : r.items) {
        if (!i.hidden_here) continue;
        if (i.mark_line) marks[{i.mark_file, i.mark_line}].push_back(&i);
        files += command("error", i.path, i.line, "Changed and closed by the same pull request", i.proof);
    }
    std::string o;
    for (const auto& [mark, closed] : marks) {
        if (closed.size() == 1) {
            o += command("error", mark.first, mark.second, "Closes a changed file",
                         "This line marks " + closed[0]->path + " as generated, and the same pull request changes it");
            continue;
        }
        std::string text = "This line marks " + std::to_string(closed.size()) + " files as generated that the same pull request changes: ";
        for (size_t i = 0; i < closed.size() && i < 10; ++i) text += (i ? ", " : "") + closed[i]->path;
        if (closed.size() > 10) text += " and " + std::to_string(closed.size() - 10) + " more";
        o += command("error", mark.first, mark.second, "Closes changed files", text);
    }
    o += files;
    // One is enough, a large change can have thousands.
    if (const auto v = r.notices(); !v.empty())
        o += command("warning", v[0]->path, v[0]->line, kNotice,
                     v[0]->proof + (v.size() > 1 ? ". The job summary lists " + std::to_string(v.size()) + " such files." : ""));
    return o;
}

}  // namespace rsu
