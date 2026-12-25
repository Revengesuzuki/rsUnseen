// SPDX-License-Identifier: GPL-3.0-or-later
#include "report.h"

#include <cstdio>
#include <random>
#include <vector>

namespace rsu {
namespace {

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
    {Kind::Submodule, Shown::Partly, "Submodules, changed lines not shown"},
    {Kind::Executable, Shown::Partly, "New executable files, mode not shown"},
    {Kind::FileType, Shown::Partly, "Symbolic links, old content not shown"},
    {Kind::Deleted, Shown::Closed, "Deleted, old content closed"},
    {Kind::PastLimit, Shown::Closed, "Past the 3,000 files the page lists"},
};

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

std::string summary(const Report& r) {
    if (r.files == 0) return "No files changed.";
    if (r.items.empty())
        return "All " + std::to_string(r.files) + " changed files are open on the page, going by the rules this tool knows.";
    return std::to_string(r.unseen_files) + " of " + std::to_string(r.files) +
           " changed files have something the page does not show, or may not show.";
}

std::string many(const Report& r) {
    if (r.files <= kMaxFiles) return "";
    return "The page lists the first 3,000 files. This pull request has " + std::to_string(r.files) + ".";
}

std::string json_string(const std::string& s) {
    std::string o = "\"";
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            char b[8];
            if (c == '"' || c == '\\') o += '\\', o += char(c);
            else if (c < 0x20 || c == 0x7f) std::snprintf(b, sizeof b, "\\u%04x", c), o += b;
            else o += char(c);
            ++i;
            continue;
        }
        // Git paths are bytes. Whatever is not UTF-8 becomes U+FFFD.
        int n = c >= 0xC2 && c <= 0xDF ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c <= 0xF4 ? 3 : 0;
        bool ok = n > 0 && i + size_t(n) < s.size();
        for (int k = 1; ok && k <= n; ++k) ok = (static_cast<unsigned char>(s[i + size_t(k)]) & 0xC0) == 0x80;
        if (ok && n == 2) {
            unsigned char d = static_cast<unsigned char>(s[i + 1]);
            ok = !(c == 0xE0 && d < 0xA0) && !(c == 0xED && d >= 0xA0);
        }
        if (ok && n == 3) {
            unsigned char d = static_cast<unsigned char>(s[i + 1]);
            ok = !(c == 0xF0 && d < 0x90) && !(c == 0xF4 && d >= 0x90);
        }
        if (ok) o.append(s, i, size_t(n) + 1), i += size_t(n) + 1;
        else o += "\\ufffd", ++i;
    }
    return o + "\"";
}

// Text inside a Markdown table cell.
std::string cell(const std::string& s) {
    std::string o;
    for (char c : visible(s)) {
        switch (c) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '|': o += "&#124;"; break;
            case '`': o += "&#96;"; break;
            case '@': o += "&#64;"; break;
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

std::string visible(const std::string& s) {
    std::string o;
    char b[16];
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x20 || c == 0x7f) {
            std::snprintf(b, sizeof b, "\\x%02x", c);
            o += b;
            continue;
        }
        if (i + 2 < s.size() && c == 0xE2) {
            unsigned char d = static_cast<unsigned char>(s[i + 1]), e = static_cast<unsigned char>(s[i + 2]);
            unsigned u = 0x2000u | (d & 0x3Fu) << 6 | (e & 0x3Fu);
            // Zero width, direction marks, line separators and overrides.
            if (((u >= 0x200B && u <= 0x200F) || (u >= 0x2028 && u <= 0x202E) || (u >= 0x2060 && u <= 0x206F))) {
                std::snprintf(b, sizeof b, "\\u%04x", u);
                o += b;
                i += 2;
                continue;
            }
        }
        o += char(c);
    }
    return o;
}

std::string text_report(const Report& r, bool all) {
    const size_t limit = all ? size_t(-1) : 20;
    std::string o = "rsUnseen: " + r.base.substr(0, 10) + ".." + r.head.substr(0, 10) + "\n" + summary(r) + "\n";
    if (std::string m = many(r); !m.empty()) o += m + "\n";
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
    if (size_t n = r.notices()) {
        o += "\nNOTICE: " + std::to_string(n) + (n == 1 ? " new file arrives" : " new files arrive") + " closed while open files are removed\n";
        size_t shown = 0;
        for (const Item& i : r.items)
            if (i.notice && shown++ < limit) row(i);
        if (n > limit) o += "  and " + std::to_string(n - limit) + " more, use --all to list them\n";
    }
    for (const Group& g : kGroups) {
        const auto v = pick(r, g);
        if (v.empty()) continue;
        o += "\n" + std::string(g.title) + ": " + std::to_string(v.size()) + "\n";
        for (size_t i = 0; i < v.size() && i < limit; ++i) row(*v[i]);
        if (v.size() > limit) o += "  and " + std::to_string(v.size() - limit) + " more, use --all to list them\n";
    }
    return o;
}

std::string json_report(const Report& r) {
    std::string o = "{\n  \"base\": " + json_string(r.base) + ",\n  \"head\": " + json_string(r.head) +
                    ",\n  \"files\": " + std::to_string(r.files) + ",\n  \"unseen_files\": " + std::to_string(r.unseen_files) +
                    ",\n  \"errors\": " + std::to_string(r.hidden_here()) + ",\n  \"items\": [";
    for (size_t k = 0; k < r.items.size(); ++k) {
        const Item& i = r.items[k];
        o += k ? ",\n    {" : "\n    {";
        o += "\"path\": " + json_string(i.path);
        if (!i.old_path.empty()) o += ", \"old_path\": " + json_string(i.old_path);
        o += ", \"kind\": " + json_string(name(i.kind)) + ", \"shown\": " + json_string(name(i.shown)) +
             ", \"added\": " + std::to_string(i.added) + ", \"removed\": " + std::to_string(i.removed) +
             ", \"error\": " + (i.hidden_here ? "true" : "false") +
             ", \"notice\": " + (i.notice ? "true" : "false") + ", \"proof\": " + json_string(i.proof) + "}";
    }
    return o + (r.items.empty() ? "]\n}\n" : "\n  ]\n}\n");
}

std::string markdown_report(const Report& r) {
    const size_t limit = 100;
    std::string o = "### rsUnseen\n\n" + summary(r) + "\n";
    if (std::string m = many(r); !m.empty()) o += "\n" + m + "\n";
    auto table = [&](const std::vector<const Item*>& v) {
        o += "\n| File | Change | Why |\n| --- | --- | --- |\n";
        for (size_t i = 0; i < v.size() && i < limit; ++i) {
            o += "| " + code(v[i]->path) + (v[i]->old_path.empty() ? "" : "<br>from " + code(v[i]->old_path)) + " | " +
                 change(*v[i]) + " | " + cell(v[i]->proof) + " |\n";
        }
        if (v.size() > limit) o += "\nand " + std::to_string(v.size() - limit) + " more in the job log\n";
    };
    std::vector<const Item*> bad, notices;
    for (const Item& i : r.items) {
        if (i.hidden_here) bad.push_back(&i);
        if (i.notice) notices.push_back(&i);
    }
    if (!bad.empty()) {
        o += "\n#### Changed and closed by the same pull request: " + std::to_string(bad.size()) + "\n";
        table(bad);
    }
    if (!notices.empty()) {
        o += "\n#### New files that arrive closed while open files are removed: " + std::to_string(notices.size()) + "\n";
        table(notices);
    }
    for (const Group& g : kGroups) {
        const auto v = pick(r, g);
        if (v.empty()) continue;
        o += "\n<details><summary>" + std::string(g.title) + ": " + std::to_string(v.size()) + "</summary>\n";
        table(v);
        o += "\n</details>\n";
    }
    return o;
}

std::string annotations(const Report& r) {
    std::string o;
    for (const Item& i : r.items)
        if (i.hidden_here)
            o += "::error file=" + command_value(i.path, true) +
                 ",title=Changed and closed by the same pull request::" + command_value(visible(i.proof), false) + "\n";
    // One is enough, a large change can have thousands.
    for (const Item& i : r.items)
        if (i.notice) {
            const size_t n = r.notices();
            o += "::warning file=" + command_value(i.path, true) + ",title=New files that arrive closed while open files are removed::" +
                 command_value(visible(i.proof) + (n > 1 ? ". The job summary lists " + std::to_string(n) + " such files." : ""), false) + "\n";
            break;
        }
    return o;
}

}  // namespace rsu
