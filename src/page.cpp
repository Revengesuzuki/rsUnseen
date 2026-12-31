// SPDX-License-Identifier: GPL-3.0-or-later
#include "page.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <string_view>
#include <vector>

#include "characters.h"
#include "report.h"

namespace rsu {
namespace {

using sv = std::string_view;

constexpr size_t kFileLines = 3000, kFileBytes = 1000000, kPageBytes = 30000000;  // without --all
constexpr unsigned long long kReadable = 4000000;  // of a binary file, to look for text in it
constexpr size_t kLine = 100000;                   // of the changed part of a line, without --all
constexpr size_t kSame = 160;                      // of a long line, how much stays around the changed part

struct Line {
    char kind;  // + - space @ and \ for a missing line end
    sv text;
    size_t old_row = 0, new_row = 0;
};

// The lines of a diff without its headers. A change of type has two diffs.
std::vector<Line> lines_of(sv patch) {
    std::vector<Line> out;
    bool body = false;
    size_t old_row = 0, new_row = 0;
    while (!patch.empty()) {
        const size_t end = std::min(patch.find('\n'), patch.size());
        const sv line = patch.substr(0, end);
        patch.remove_prefix(std::min(end + 1, patch.size()));
        if (line.starts_with("diff --git ")) body = false;
        if (line.starts_with("@@ ")) {
            body = true;
            std::sscanf(std::string(line.substr(0, 80)).c_str(), "@@ -%zu%*[^+]+%zu", &old_row, &new_row);
        }
        if (!body || line.empty()) continue;
        Line l{line[0], line.substr(line[0] == '@' ? 0 : 1)};
        if (l.kind == '-' || l.kind == ' ') l.old_row = old_row++;
        if (l.kind == '+' || l.kind == ' ') l.new_row = new_row++;
        out.push_back(l);
    }
    return out;
}

// Characters that have to stand in the report as a code. A joiner in Persian or in an emoji is none, not_shown() decides about those.
bool needs_code(unsigned u) {
    return (u < 0x20 && u != '\t') || (u >= 0x7F && u <= 0x9F) || (u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069) || (u >= 0xFFF9 && u <= 0xFFFB);
}

enum class Sign { Plain, Code, Byte };

// Calls put for every character: its bytes, its number, and how to print it.
template <class Put>
void walk(sv s, bool first, Put put) {
    const auto listed = not_shown(s, first);
    auto next = listed.begin();
    for (size_t i = 0; i < s.size();) {
        unsigned u = 0;
        const size_t n = character(s, i, u);
        while (next != listed.end() && next->first < i) ++next;
        const bool hidden = next != listed.end() && next->first == i;
        put(s.substr(i, n ? n : 1), u, n == 0 ? Sign::Byte : hidden || needs_code(u) ? Sign::Code : Sign::Plain);
        i += n ? n : 1;
    }
}

std::string code_of(unsigned u, Sign sign) {
    char b[16];
    if (sign == Sign::Byte) std::snprintf(b, sizeof b, "\\x%02x", u & 0xFF);
    else std::snprintf(b, sizeof b, u < 0x80 ? "\\x%02x" : u < 0x10000 ? "\\u%04x" : "\\u{%x}", u);
    return b;
}

// Only ASCII, so that no shell and no server can change a letter on the way.
std::string html(sv s, bool first = false) {
    std::string o;
    walk(s, first, [&](sv bytes, unsigned u, Sign sign) {
        if (sign == Sign::Code) o += "<mark>" + code_of(u, sign) + "</mark>";
        else if (sign == Sign::Byte) o += "<i>" + code_of(u, sign) + "</i>";
        else if (u == '&') o += "&amp;";
        else if (u == '<') o += "&lt;";
        else if (u == '>') o += "&gt;";
        else if (u == '"') o += "&quot;";
        else if (u == '\'') o += "&#39;";
        else if (u >= 0x80) o += "&#" + std::to_string(u) + ";";
        else o += bytes;
    });
    return o;
}

bool has_code(const Line& l) {
    bool found = false;
    walk(l.text, l.new_row == 1, [&](sv, unsigned u, Sign sign) { found = found || (sign == Sign::Code && u != '\r'); });
    return found || may_hide(l.text, l.new_row == 1);
}

// Where two lines differ. The cuts stand between characters.
struct Difference {
    size_t front = 0, back = 0;  // how many bytes are the same
};
Difference difference(sv a, sv b) {
    Difference d;
    const size_t most = std::min(a.size(), b.size());
    while (d.front < most && a[d.front] == b[d.front]) ++d.front;
    while (d.back < most - d.front && a[a.size() - 1 - d.back] == b[b.size() - 1 - d.back]) ++d.back;
    const auto inside = [](sv s, size_t at) { return at < s.size() && (static_cast<unsigned char>(s[at]) & 0xC0) == 0x80; };
    while (d.front && (inside(a, d.front) || inside(b, d.front))) --d.front;
    while (d.back && (inside(a, a.size() - d.back) || inside(b, b.size() - d.back))) --d.back;
    return d;
}

// A line of the diff in three parts. The first and the last one are the same before and after.
struct Parts {
    const Line* line;
    sv front, changed, back;
};
std::vector<Parts> parts_of(const std::vector<Line>& lines, bool drop_cr) {
    const auto text = [&](size_t i) { return drop_cr && lines[i].text.ends_with('\r') ? lines[i].text.substr(0, lines[i].text.size() - 1) : lines[i].text; };
    std::vector<Parts> out;
    for (size_t i = 0; i < lines.size(); ++i) out.push_back({&lines[i], "", text(i), ""});
    for (size_t i = 0; i < lines.size();) {
        if (lines[i].kind != '-') { ++i; continue; }
        // Removed lines and as many new ones behind them are pairs.
        const size_t old = i;
        while (i < lines.size() && lines[i].kind == '-') ++i;
        const size_t count = i - old;
        if (i < lines.size() && lines[i].kind == '\\') ++i;
        const size_t now = i;
        while (i < lines.size() && lines[i].kind == '+') ++i;
        if (i - now != count) continue;
        for (size_t k = 0; k < count; ++k) {
            const sv a = text(old + k), b = text(now + k);
            const Difference d = difference(a, b);
            for (const auto& [at, all] : {std::pair{old + k, a}, std::pair{now + k, b}})
                out[at] = {&lines[at], all.substr(0, d.front), all.substr(d.front, all.size() - d.front - d.back), all.substr(all.size() - d.back)};
        }
    }
    return out;
}

// What stays of a long part that is the same before and after, and how many bytes of it do not.
// A character that the pull request page does not show stays, because the report counts it.
std::pair<sv, size_t> shorter(sv s, bool front) {
    if (s.size() <= 4 * kSame || has_code({' ', s})) return {s, 0};
    size_t cut = front ? s.size() - kSame : kSame;
    while (cut < s.size() && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) ++cut;
    return front ? std::pair{s.substr(cut), cut} : std::pair{s.substr(0, cut), s.size() - cut};
}

std::string left_out(size_t n) { return n ? "[" + std::to_string(n) + " bytes that are the same before and after]" : ""; }

std::string number(size_t n) { return n ? std::to_string(n) : ""; }

std::string row(const Line& l, const std::string& text) {
    const char* kind = l.kind == '+' ? "a" : l.kind == '-' ? "r" : l.kind == '@' ? "h" : "c";
    return "<tr class=" + std::string(kind) + "><td>" + number(l.old_row) + "<td>" + number(l.new_row) + "<td>" + (l.kind == '+' || l.kind == '-' ? std::string(1, l.kind) : "") +
           "<td>" + text + "\n";
}

// The lines of one file. Says how many of them did not fit.
std::string table(const std::vector<Line>& lines, bool all) {
    std::string o = "<table>\n";
    // A line end with CR says something only when the others have none.
    bool with = false, without = false;
    for (const Line& l : lines)
        if (l.kind != '@' && l.kind != '\\') (l.text.ends_with('\r') ? with : without) = true;
    size_t i = 0;
    for (const Parts& p : parts_of(lines, !without)) {
        if (!all && (i >= kFileLines || o.size() >= kFileBytes)) break;
        ++i;
        const Line& l = *p.line;
        const bool first = l.new_row == 1;
        const auto [front, before] = shorter(p.front, true);
        const auto [back, behind] = shorter(p.back, false);
        const auto note = [](const std::string& text) { return text.empty() ? "" : "<u>" + text + "</u>"; };
        size_t end = p.changed.size();
        if (!all && end > kLine)
            for (end = kLine; end && (static_cast<unsigned char>(p.changed[end]) & 0xC0) == 0x80 && end > kLine - 4;) --end;
        std::string changed = html(p.changed.substr(0, end), first && p.front.empty());
        if (end < p.changed.size()) changed += "<u class=cut>[" + std::to_string(p.changed.size() - end) + " more bytes of this line are not here. --all prints them]</u>";
        const bool pair = !p.front.empty() || !p.back.empty();
        o += row(l, l.kind == '\\' ? note(html(p.changed)) : note(left_out(before)) + html(front, first && !before) + (pair && !changed.empty() ? "<b>" + changed + "</b>" : changed) + html(back) + note(left_out(behind)));
    }
    o += "</table>\n";
    if (with && !without) o += "<p>Every line ends with CR LF.\n";
    if (i < lines.size()) o += "<p class=cut>" + std::to_string(lines.size() - i) + " more lines of this change are not here. <code>--all</code> prints them.\n";
    return o;
}

// Only the parts of a diff that have a character in them that the page leaves out.
std::vector<Line> with_codes(const std::vector<Line>& lines) {
    std::vector<Line> out;
    for (size_t i = 0; i < lines.size();) {
        size_t end = i + 1;
        while (end < lines.size() && lines[end].kind != '@') ++end;
        if (std::any_of(lines.begin() + long(i), lines.begin() + long(end), [](const Line& l) { return l.kind == '+' && has_code(l); }))
            out.insert(out.end(), lines.begin() + long(i), lines.begin() + long(end));
        i = end;
    }
    return out;
}

bool there(const std::string& mode) { return mode != "000000"; }

// Short texts with some zero bytes count too, is_mostly_text() is meant for longer ones.
bool has_text(const std::string& data) {
    const auto odd = std::count_if(data.begin(), data.end(), [](unsigned char c) { return c < ' ' && c != '\t' && c != '\n' && c != '\r'; });
    return size_t(odd) * 20 < data.size() + 400;
}

// The diff of a file that git calls binary, when somebody can read it all the same. A file that was open
// before is always printed, or else enough zero bytes would hide it here as well.
std::string readable(const Git& git, const Change& c, bool was_open) {
    if (c.old_mode == "160000" || c.new_mode == "160000") return "";
    std::map<std::string, std::string> data;
    std::set<std::string> ids;
    if (there(c.old_mode)) ids.insert(c.old_id);
    if (there(c.new_mode)) ids.insert(c.new_id);
    git.each(ids, [&](const std::string& id, const std::string& text) { data[id] = text; }, kReadable);
    if (data.size() != ids.size()) return "";
    for (const auto& [id, text] : data)
        if (!was_open && !has_text(text)) return "";
    return git.text_diff(there(c.old_mode) ? c.old_id : "", there(c.new_mode) ? c.new_id : "");
}

std::string patch_of(const Git& git, const std::string& patch, const Change& c, bool was_open) { return c.binary ? readable(git, c, was_open) : patch.substr(c.from, c.to - c.from); }

const char* const kStyle =
    "body{font:15px/1.5 system-ui,sans-serif;margin:0 auto;max-width:1200px;padding:24px;color:#1c1f24;background:#fff}"
    "h1{font-size:22px}h2{font-size:17px;margin:32px 0 8px}details{border:1px solid #cfd4db;border-radius:6px;margin:10px 0}"
    "summary{cursor:pointer;padding:8px 12px;overflow-wrap:anywhere}summary span{color:#5a6270}details>p,details>ul{margin:8px 12px}"
    "code,table{font:13px/1.45 ui-monospace,Consolas,monospace}table{border-collapse:collapse;width:100%}td{padding:0 8px;vertical-align:top;white-space:pre-wrap;overflow-wrap:anywhere}"
    "td:nth-child(1),td:nth-child(2){color:#5a6270;text-align:right;user-select:none;white-space:nowrap;width:1px}td:nth-child(3){user-select:none;width:1px;padding:0}"
    ".a{background:#e4f6e8}.r{background:#fdeaea}.h{background:#eef2f7;color:#5a6270}.a b{background:#a9e2b5;font-weight:inherit}.r b{background:#f7bcbc;font-weight:inherit}"
    "mark{background:#7a1fa2;color:#fff;border-radius:3px;padding:0 3px}i{color:#8a5a00;font-style:normal}u{color:#5a6270;text-decoration:none;font-style:italic}.bad{border-color:#c62828}.cut{color:#c62828}"
    "@media(prefers-color-scheme:dark){body{color:#dfe3e8;background:#14171b}details{border-color:#3a414b}summary span,td:nth-child(1),td:nth-child(2),u,.h{color:#98a2b0}.a{background:#13301c}.r{background:#3a1a1c}.h{background:#1d232b}"
    ".a b{background:#22683a}.r b{background:#7d2a2e}mark{background:#d59bf0;color:#14171b}i{color:#e0b35c}.bad{border-color:#ef6a6a}.cut{color:#ef6a6a}}";

std::string top(const std::string& title, const std::string& commits) {
    return "<!DOCTYPE html>\n<html lang=en><meta charset=utf-8><meta http-equiv=Content-Security-Policy content=\"default-src 'none'; style-src 'unsafe-inline'\">"
           "<meta name=viewport content=\"width=device-width\"><title>" + title + "</title>\n<style>" + kStyle + "</style>\n<h1>" + title + "</h1>\n<p><code>" + commits + "</code>. ";
}

constexpr const char* kSigns =
    "<p>A <mark>\\u200b</mark> stands for a character that the page does not show, and <i>\\xe9</i> for a byte that is no UTF-8. The changed part of a line has a stronger color.\n";

// One entry for each file, with everything that there is to say about it.
struct Entry {
    const Change* change;
    std::vector<std::string> notes;
    size_t rank;  // its place among the titles
    bool bad = false, open = false;
    bool only_codes = false;  // the notes are about characters that the page does not show, and nothing else
};

std::string entry(const Git& git, const std::string& patch, const Entry& f, bool all, const std::string& name = {}) {
    const Change& c = *f.change;
    std::string o = "<details" + std::string(f.bad ? " class=bad" : "") + (f.open ? " open" : "") + "><summary><code>" + html(name.empty() ? c.new_path : name) + "</code>";
    if (name.empty() && c.old_path != c.new_path) o += " <span>from</span> <code>" + html(c.old_path) + "</code>";
    if (!c.binary) o += " <span>+" + std::to_string(c.added) + " -" + std::to_string(c.removed) + "</span>";
    o += "</summary>\n";
    if (!f.notes.empty()) o += "<ul>";
    for (const std::string& note : f.notes) o += "<li>" + html(note) + "\n";
    if (!f.notes.empty()) o += "</ul>\n";
    const std::string text = patch_of(git, patch, c, f.bad);
    std::vector<Line> lines = lines_of(text);
    if (f.only_codes)
        if (auto some = with_codes(lines); !some.empty()) lines = std::move(some);
    if (!lines.empty()) o += table(lines, all);
    else if (c.binary) o += "<p>This file has no text, or more than 4 MB. <code>git show " + (there(c.new_mode) ? c.new_id : c.old_id).substr(0, 12) + "</code> writes its content.\n";
    else o += "<p>No line of the file changed.\n";
    return o + "</details>\n";
}

std::string more_files(size_t n) { return n ? "<p class=cut>" + std::to_string(n) + " more files are not here. <code>--all</code> prints them.\n" : ""; }

std::string entries(const Git& git, const std::string& patch, const std::vector<Entry>& files, const std::vector<std::string>& titles, bool all) {
    std::string o;
    size_t rank = titles.size(), skipped = 0;
    for (const Entry& f : files) {
        if (!all && o.size() > kPageBytes) { ++skipped; continue; }
        if (f.rank != rank) o += "<h2>" + titles[rank = f.rank] + ": " + std::to_string(std::count_if(files.begin(), files.end(), [&](const Entry& x) { return x.rank == f.rank; })) + "</h2>\n";
        o += entry(git, patch, f, all);
    }
    return o + more_files(skipped);
}

std::string plain(const std::string& patch, size_t bytes) {
    const auto text = [](sv s, bool first) {
        std::string o;
        walk(s, first, [&](sv part, unsigned u, Sign sign) { o += sign == Sign::Plain ? std::string(part) : code_of(u, sign); });
        return o;
    };
    std::string o;
    const auto lines = lines_of(patch);
    size_t count = 0;
    const bool mixed = std::any_of(lines.begin(), lines.end(), [](const Line& l) { return l.kind != '@' && l.kind != '\\' && !l.text.ends_with('\r'); });
    for (const Parts& p : parts_of(lines, !mixed)) {
        const bool first = p.line->new_row == 1;
        const auto [front, before] = shorter(p.front, true);
        const auto [back, behind] = shorter(p.back, false);
        const std::string line = (p.line->kind == '@' ? "" : std::string(1, p.line->kind)) + left_out(before) + text(front, first && !before) + text(p.changed, first && p.front.empty()) +
                                 text(back, false) + left_out(behind) + "\n";
        if (o.size() + line.size() > bytes) return o + "[" + std::to_string(lines.size() - count) + " more lines are not here]\n";
        o += line;
        ++count;
    }
    return o;
}

}  // namespace

std::string html_report(const Git& git, const Report& r, bool all) {
    std::string o = top("What the pull request page leaves out", r.base.substr(0, 10) + ".." + r.head.substr(0, 10)) + html(summary(r)) + "\n";
    if (!r.items.empty()) o += kSigns;
    std::vector<Entry> files;
    std::map<size_t, size_t> place;
    for (const Item& i : r.items) {
        const auto [it, fresh] = place.emplace(i.change, files.size());
        if (fresh) files.push_back({&r.changes.at(i.change), {}, 2, false, false, true});
        Entry& f = files[it->second];
        f.notes.push_back(i.proof);
        f.rank = std::min<size_t>(f.rank, i.hidden_here ? 0 : i.notice ? 1 : 2);
        f.bad = f.rank == 0;
        f.open = f.rank < 2;
        if (i.kind != Kind::Characters) f.only_codes = false;
    }
    std::stable_sort(files.begin(), files.end(), [](const Entry& a, const Entry& b) { return a.rank < b.rank; });
    return o + entries(git, r.patch, files, {"Changed and closed by the same pull request", "New files that may take the place of removed or moved ones", "Everything else"}, all);
}

std::string since_page(const Git& git, const Report& r, const Since& s, bool all) {
    std::string o = top("What the author changed since " + s.version.substr(0, 10), s.version.substr(0, 10) + ", now " + r.head.substr(0, 10));
    for (const std::string& line : since_lines(r, s)) o += html(line) + " ";
    o += "\n";
    if (!s.files.empty()) o += kSigns;
    std::vector<Entry> files;
    for (const Since::File& f : s.files) {
        const bool bad = std::any_of(f.items.begin(), f.items.end(), [](const Item* i) { return i->hidden_here; });
        files.push_back({&f.change, since_notes(f), f.items.empty() ? size_t(1) : size_t(0), bad, true});
    }
    return o + entries(s.small ? *s.small : git, s.patch, files, {"Not all of it stands on the page of the pull request", "The other files"}, all);
}

std::string audit_page(const Git& git, const Audit& a, bool all) {
    std::string o = top("What the pages of the merged changes left out", (a.from.empty() ? "" : a.from.substr(0, 10) + "..") + a.head.substr(0, 10));
    for (const std::string& line : audit_lines(a)) o += html(line) + " ";
    o += "\n";
    if (!a.files.empty()) o += kSigns;
    // Several files can come from the same step, and git reads each step only once.
    std::map<size_t, std::vector<size_t>> of_step;
    for (size_t i = 0; i < a.files.size(); ++i) of_step[a.files[i].seen[0].step].push_back(i);
    std::vector<Step> steps;
    std::vector<const std::vector<size_t>*> wanted;
    for (const auto& [step, files] : of_step) steps.push_back(a.steps[step]), wanted.push_back(&files);
    std::vector<std::string> parts(a.files.size());
    git.each_change(steps, [&](size_t first, const std::vector<Git::Changes>& lists, const std::vector<sv>& diffs) {
        for (size_t k = 0; k < lists.size(); ++k)
            for (const size_t i : *wanted[first + k]) {
                const Audit::File& f = a.files[i];
                const Item& item = f.seen[0].item;
                Change c = lists[k].at(item.change);
                const std::string patch(diffs[k].substr(c.from, c.to - c.from));
                c.from = 0, c.to = patch.size();
                const bool codes = std::all_of(f.seen.begin(), f.seen.end(), [](const Audit::Seen& s) { return s.item.kind == Kind::Characters; });
                parts[i] = entry(git, patch, {&c, audit_notes(a, f), 0, item.hidden_here, item.hidden_here || item.notice, codes}, all, f.path);
            }
    });
    std::string title;
    size_t skipped = 0;
    for (size_t i = 0; i < a.files.size(); ++i) {
        if (!all && o.size() + parts[i].size() > kPageBytes) { ++skipped; continue; }
        if (const std::string now = audit_title(a.files[i]); now != title)
            o += "<h2>" + (title = now) + ": " + std::to_string(std::count_if(a.files.begin(), a.files.end(), [&](const Audit::File& x) { return audit_title(x) == now; })) + "</h2>\n";
        o += parts[i];
    }
    return o + more_files(skipped);
}

std::string plain_diff(const Git& git, const Report& r, const Item& i, size_t bytes) { return plain(patch_of(git, r.patch, r.changes.at(i.change), i.hidden_here), bytes); }

std::string since_diff(const Git& git, const Since& s, const Since::File& f, size_t bytes) { return plain(patch_of(s.small ? *s.small : git, s.patch, f.change, false), bytes); }

}  // namespace rsu
