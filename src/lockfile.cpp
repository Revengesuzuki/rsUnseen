// SPDX-License-Identifier: GPL-3.0-or-later
#include "lockfile.h"

#include <algorithm>
#include <initializer_list>
#include <set>
#include <string>

namespace rsu {
namespace {

using sv = std::string_view;
using Names = std::initializer_list<sv>;

bool in(sv s, Names list) { return std::find(list.begin(), list.end(), s) != list.end(); }
bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool digit(char c) { return c >= '0' && c <= '9'; }

// Reads JSON, and the part of TOML that lock files use.
class Reader {
public:
    Reader(sv text, bool toml, bool last_comma) : s_(text), toml_(toml), last_comma_(last_comma) {}

    // One object with these keys only, and the first of them has to be there.
    bool json(Names keys) {
        bool found = false;
        const auto allowed = [&](sv key) {
            found = found || key == *keys.begin();
            return in(key, keys);
        };
        if (!object(0, allowed)) return false;
        space();
        return found && p_ == s_.size();
    }

    // These keys at the top and these tables only, and one of them has to be in "proof".
    bool toml(Names keys, Names tables, Names proof) {
        bool top = true, found = false;
        for (space(); p_ < s_.size(); space()) {
            if (s_[p_] == '[') {
                const size_t two = s_.substr(p_, 2) == "[[" ? 2 : 1, end = s_.find_first_of("]\n", p_);
                if (end == sv::npos || s_.substr(end, two) != sv("]]").substr(0, two)) return false;
                const sv name = s_.substr(p_ + two, end - p_ - two);
                if (!in(name.substr(0, name.find('.')), tables)) return false;
                found = found || in(name, proof);
                top = false;
                p_ = end + two;
            } else {
                sv key;
                if (!name(key) || (top && !in(key, keys)) || !take('=')) return false;
                const bool none = top && key == "package";  // Poetry writes "package = []"
                if (none ? !take('[') || !take(']') : !value(0)) return false;
                found = found || (top && !none && in(key, proof));
            }
            p_ = std::min(s_.find_first_not_of(" \t\r", p_), s_.size());
            if (p_ < s_.size() && s_[p_] != '\n' && s_[p_] != '#') return false;
        }
        return found;
    }

private:
    void space() {
        while (p_ < s_.size()) {
            if (toml_ && s_[p_] == '#') p_ = std::min(s_.find('\n', p_), s_.size());
            else if (s_[p_] == ' ' || s_[p_] == '\t' || s_[p_] == '\r' || s_[p_] == '\n') ++p_;
            else return;
        }
    }
    bool take(char c) {
        space();
        if (p_ == s_.size() || s_[p_] != c) return false;
        ++p_;
        return true;
    }
    bool text(sv& out) {
        const char quote = s_[p_++];
        const size_t start = p_;
        for (; p_ < s_.size() && static_cast<unsigned char>(s_[p_]) >= 0x20; ++p_) {
            if (s_[p_] == quote) return out = s_.substr(start, p_++ - start), true;
            if (s_[p_] == '\\' && quote == '"') ++p_;
        }
        return false;
    }
    bool bare(sv& out) {
        const size_t start = p_;
        while (p_ < s_.size() && (letter(s_[p_]) || digit(s_[p_]) || sv("_-+.:").find(s_[p_]) != sv::npos)) ++p_;
        out = s_.substr(start, p_ - start);
        return !out.empty();
    }
    bool name(sv& out) {
        if (p_ == s_.size()) return false;
        return s_[p_] == '"' ? text(out) : toml_ && bare(out);
    }
    template <class Allowed>
    bool object(int depth, Allowed allowed) {
        if (!take('{')) return false;
        for (bool first = true; !take('}'); first = false) {
            if (!first && !take(',')) return false;
            if (!first && last_comma_ && take('}')) return true;
            space();
            sv key;
            if (!name(key) || !allowed(key) || !take(toml_ ? '=' : ':') || !value(depth + 1)) return false;
        }
        return true;
    }
    bool value(int depth) {
        space();
        if (depth > 50 || p_ == s_.size()) return false;
        sv word;
        if (s_[p_] == '"' || (toml_ && s_[p_] == '\'')) return text(word);
        if (s_[p_] == '{') return object(depth, [](sv) { return true; });
        if (take('[')) {
            for (bool first = true; !take(']'); first = false) {
                if (!first && !take(',')) return false;
                if (!first && last_comma_ && take(']')) return true;
                if (!value(depth + 1)) return false;
            }
            return true;
        }
        return bare(word) && (digit(word[0]) || word[0] == '-' || in(word, {"true", "false", "null"}));
    }

    sv s_;
    bool toml_, last_comma_;
    size_t p_ = 0;
};

// Every line is "key:", "key: value" or "- value", and pnpm knows the keys that are not indented.
// Only the message of a deprecated package can take several lines.
bool pnpm(sv text) {
    bool found = false;
    size_t message = 0;          // how far that key is indented
    size_t long_key = sv::npos;  // the same for a key after "? ", its value comes in the next line
    while (!text.empty()) {
        const size_t end = std::min(text.find('\n'), text.size());
        sv line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        size_t indent = line.find_first_not_of(' ');
        if (indent == sv::npos) continue;
        if (message && indent > message) continue;
        message = 0;
        if (line == "---") continue;  // pnpm writes a second document for itself
        line.remove_prefix(indent);
        if (long_key != sv::npos) {
            if (indent != long_key || line.substr(0, 2) != ": ") return false;
            line.remove_prefix(2);
            indent += 2;
            long_key = sv::npos;
        } else if (line.substr(0, 2) == "? ") {
            line.remove_prefix(2);
            const bool quoted = line.size() > 1 && line[0] == '\'' && line.find('\'', 1) == line.size() - 1;
            if (indent == 0 || (!quoted && line.find_first_of("\t;{}\"'") != sv::npos)) return false;
            long_key = indent;
            continue;
        }
        const bool item = line.substr(0, 2) == "- ";
        if (item) line.remove_prefix(2);
        if (line.empty()) return false;
        size_t colon;
        if (line[0] == '\'' || line[0] == '"') {
            colon = line.find(line[0], 1);
            if (colon == sv::npos) return false;
            ++colon;
        } else {
            colon = line.find(": ");
            if (colon == sv::npos) colon = line.back() == ':' ? line.size() - 1 : line.size();
            if (!item && line.substr(0, colon).find_first_of("\t;{}\"'") != sv::npos) return false;
        }
        if (indent == 0 && !in(line.substr(0, colon), {"lockfileVersion", "settings", "catalogs", "overrides", "packageExtensionsChecksum", "pnpmfileChecksum",
                                                       "patchedDependencies", "ignoredOptionalDependencies", "importers", "packages", "snapshots", "time",
                                                       "neverBuiltDependencies", "onlyBuiltDependencies", "specifiers", "dependencies", "optionalDependencies",
                                                       "devDependencies", "dependenciesMeta", "publishDirectory"}))
            return false;
        found = found || line.substr(0, colon) == "lockfileVersion";
        if (!item && (colon == 0 || colon >= line.size() || line[colon] != ':' || (colon + 1 < line.size() && line[colon + 1] != ' '))) return false;
        if (item && indent == 0) return false;
        if (!item && in(line.substr(std::min(colon + 2, line.size())), {"|", "|-", "|+", ">", ">-", ">+"})) {
            if (indent == 0 || line.substr(0, colon) != "deprecated") return false;
            message = indent;
        }
    }
    return found && long_key == sv::npos;
}

// Only the tags and attributes that Xcode writes, and no text between them.
bool workspace(sv text) {
    bool found = false;
    const sv declaration = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>";
    if (text.substr(0, declaration.size()) == declaration) text.remove_prefix(declaration.size());
    for (size_t p = 0; (p = text.find_first_not_of(" \t\r\n", p)) != sv::npos;) {
        const size_t end = text.find('>', p);
        if (text[p] != '<' || end == sv::npos) return false;
        sv tag = text.substr(p + 1, end - p - 1);
        p = end + 1;
        const bool closing = !tag.empty() && tag[0] == '/';
        if (closing) tag.remove_prefix(1);
        const size_t name = std::min(tag.find_first_of(" \t\r\n"), tag.size());
        if (!in(tag.substr(0, name), {"Workspace", "Group", "FileRef"}) || (closing && name != tag.size())) return false;
        found = found || tag.substr(0, name) == "Workspace";
        for (tag.remove_prefix(name); tag.find_first_not_of(" \t\r\n") != sv::npos;) {
            const size_t open = tag.find('"'), close = open == sv::npos ? open : tag.find('"', open + 1);
            if (close == sv::npos) return false;
            std::string key;
            for (char c : tag.substr(0, open))
                if (c != ' ' && c != '\t' && c != '\r' && c != '\n') key += c;
            if (!in(key, {"version=", "location=", "name="})) return false;
            tag.remove_prefix(close + 1);
        }
    }
    return found;
}

template <class F>
void each_word(sv text, F&& f) {
    for (size_t p = 0; p < text.size();) {
        const size_t start = p;
        while (p < text.size() && (letter(text[p]) || digit(text[p]) || text[p] == '_' || static_cast<unsigned char>(text[p]) >= 0x80)) ++p;
        if (p - start >= 3 && !digit(text[start])) f(text.substr(start, p - start));
        if (p == start) ++p;
    }
}

bool utf8(sv s) {
    for (size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        const size_t more = c < 0x80 ? 0 : c >= 0xC2 && c <= 0xDF ? 1 : c >= 0xE0 && c <= 0xEF ? 2 : c >= 0xF0 && c <= 0xF4 ? 3 : 4;
        if (more == 4 || i + more >= s.size()) return false;
        for (size_t k = 1; k <= more; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        i += more + 1;
    }
    return true;
}

std::string ending(sv path) {
    const sv name = path.substr(path.rfind('/') + 1);
    const size_t dot = name.rfind('.');
    return std::string(dot == sv::npos || dot == 0 ? "" : name.substr(dot));
}

// Words of many languages, of HTML and of English. Files that have nothing to do with each other share them.
const std::set<sv> kCommon{
    "False", "None", "True", "add", "and", "apply", "are", "args", "array", "assert", "async", "attr", "await", "begin", "bind", "body",
    "bool", "boolean", "break", "call", "can", "case", "catch", "char", "class", "color", "com", "config", "const", "content", "continue", "count",
    "css", "data", "def", "default", "define", "describe", "div", "double", "elif", "else", "end", "endif", "enum", "err", "error", "expect",
    "export", "exports", "extends", "false", "file", "filter", "final", "float", "fmt", "for", "from", "func", "function", "get", "head", "height", "href",
    "html", "http", "https", "ifdef", "ifndef", "implements", "import", "include", "index", "int", "interface", "item", "items", "join", "key",
    "keys", "lambda", "length", "let", "list", "local", "map", "match", "message", "module", "name", "namespace", "new", "nil", "not", "null",
    "number", "object", "options", "org", "package", "pass", "path", "pragma", "print", "private", "protected", "prototype", "public", "push",
    "range", "replace", "require", "rescue", "result", "return", "script", "self", "set", "should", "size", "slice", "span", "split", "start",
    "static", "string", "struct", "style", "switch", "test", "tests", "text", "that", "the", "then", "this", "throw", "title", "true", "try", "type",
    "typeof", "undefined", "unless", "use", "used", "using", "value", "var", "void", "while", "width", "with", "www", "yield", "you"};

constexpr size_t kEncodedRun = 60;  // letters of base64 or hex without a break, a line of them often has 64 or 76

// True when half of the text is in such runs.
bool encoded(sv text) {
    size_t run = 0, all = 0;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i < text.size() && (letter(text[i]) || digit(text[i]) || sv("+/=-_").find(text[i]) != sv::npos)) ++run;
        else all += run >= kEncodedRun ? run : 0, run = 0;
    }
    return all > 0 && all * 2 >= text.size();
}

std::string backwards(sv word) {
    std::string s;
    for (size_t end = word.size(); end;) {
        size_t p = end - 1;
        while (p && (word[p] & 0xC0) == 0x80) --p;  // the letters keep their bytes
        s += word.substr(p, end - p);
        end = p;
    }
    return s;
}

}  // namespace

bool lock_file_name(sv path) {
    return in(path.substr(path.rfind('/') + 1), {"package-lock.json", "bun.lock", "Package.resolved", "Cargo.lock", "poetry.lock", "pdm.lock", "uv.lock",
                                                 "pnpm-lock.yaml", "contents.xcworkspacedata"});
}

bool plain_lock_file(sv path, sv data) {
    const sv name = path.substr(path.rfind('/') + 1);
    if (name == "package-lock.json")
        return Reader(data, false, false).json({"lockfileVersion", "name", "version", "requires", "packages", "dependencies"});
    if (name == "bun.lock")
        return Reader(data, false, true).json({"lockfileVersion", "configVersion", "workspaces", "trustedDependencies", "patchedDependencies", "overrides",
                                               "catalog", "catalogs", "packages"});
    if (name == "Package.resolved") return Reader(data, false, false).json({"version", "originHash", "pins", "object"});
    if (name == "Cargo.lock") return Reader(data, true, true).toml({"version"}, {"package", "metadata", "root", "patch"}, {"package"});
    if (name == "poetry.lock") return Reader(data, true, true).toml({"package"}, {"package", "metadata", "extras"}, {"package", "metadata"});
    if (name == "pdm.lock") return Reader(data, true, true).toml({}, {"package", "metadata", "extras", "root"}, {"package", "metadata"});
    if (name == "uv.lock")
        return Reader(data, true, true).toml({"version", "revision", "requires-python", "resolution-markers", "supported-markers", "required-markers", "conflicts"},
                                             {"package", "manifest", "options"}, {"package", "requires-python"});
    if (name == "pnpm-lock.yaml") return pnpm(data);
    if (name == "contents.xcworkspacedata") return workspace(data);
    return false;
}

void RemovedFiles::add(sv path, sv data) {
    std::string name;
    for (char c : path.substr(path.rfind('/') + 1)) name += c >= 'A' && c <= 'Z' ? char(c + 32) : c;
    lock_ = lock_ || name.find("lock") != std::string::npos || name.ends_with(".sum") || name.ends_with(".resolved");
    odd_.push_back(!utf8(data));
    other_bytes_ = other_bytes_ || odd_.back();
    endings_.push_back(ending(path));
    std::set<sv> own;
    each_word(data, [&](sv w) { own.insert(w); });
    for (sv w : own) {
        auto it = files_.find(w);
        if (it == files_.end()) it = files_.emplace(w, std::vector<size_t>()).first;
        it->second.push_back(sizes_.size());
    }
    sizes_.push_back(own.size());
    rare_.push_back(size_t(std::count_if(own.begin(), own.end(), [](sv w) { return !kCommon.count(w); })));
}

std::vector<size_t> RemovedFiles::sources(sv path, sv data) const {
    std::vector<size_t> out, kept(sizes_.size()), back(sizes_.size());
    const bool any = !utf8(data) || encoded(data);
    std::set<sv> own;
    if (!any)
        each_word(data, [&](sv w) {
            if (!kCommon.count(w)) own.insert(w);
        });
    for (sv w : own) {
        if (const auto it = files_.find(w); it != files_.end())
            for (size_t f : it->second) ++kept[f];
        if (const auto it = files_.find(backwards(w)); it != files_.end() && !kCommon.count(it->first))
            for (size_t f : it->second) ++back[f];
    }
    const std::string end = ending(path);
    for (size_t f = 0; f < sizes_.size(); ++f) {
        const size_t few = std::min(rare_[f], own.size()), same = std::max(kept[f], back[f]);
        const bool enough = few < kFewWords ? endings_[f] == end || (same >= 2 && same * 2 >= few) : same * 4 >= few;
        if (any || odd_[f] || enough) out.push_back(f);
    }
    return out;
}

bool RemovedFiles::words_in(sv data, size_t least) const {
    std::set<const std::vector<size_t>*> found;
    each_word(data, [&](sv w) {
        if (const auto it = files_.find(w); it != files_.end()) found.insert(&it->second);
    });
    std::vector<size_t> kept(sizes_.size());
    for (const auto* files : found)
        for (size_t f : *files)
            if (++kept[f] * 2 >= sizes_[f] && sizes_[f] >= least) return true;
    return false;
}

}  // namespace rsu
