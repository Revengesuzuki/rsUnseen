// SPDX-License-Identifier: GPL-3.0-or-later AND MIT
//
// C++ port of lib/linguist/generated.rb from github-linguist 9.8.2,
// Copyright (c) 2017 GitHub, Inc., MIT, see third_party/linguist/LICENSE.
// The odd corners (unanchored names, missing escapes) are kept on purpose:
// the point is to agree with GitHub, not to be tidy.
#include "generated.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <map>
#include <vector>

namespace rsu {
namespace {

using sv = std::string_view;
using Lines = std::vector<sv>;

bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool is_alnum(char c) { return is_alpha(c) || is_digit(c); }
bool is_word(char c) { return is_alnum(c) || c == '_'; }
bool is_space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
char low(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }

std::string lower(sv s) {
    std::string r(s);
    for (char& c : r) c = low(c);
    return r;
}
bool has(sv s, sv part) { return s.find(part) != sv::npos; }
bool starts(sv s, sv p) { return s.substr(0, p.size()) == p; }
bool ends(sv s, sv p) { return s.size() >= p.size() && s.substr(s.size() - p.size()) == p; }
bool in(sv s, std::initializer_list<sv> list) {
    return std::find(list.begin(), list.end(), s) != list.end();
}

sv basename(sv path) {
    size_t p = path.rfind('/');
    return p == sv::npos ? path : path.substr(p + 1);
}

// Same answer as Ruby's File.extname.
sv extname(sv path) {
    sv b = basename(path);
    size_t i = 0;
    while (i < b.size() && b[i] == '.') ++i;
    size_t dot = b.rfind('.');
    if (dot == sv::npos || dot < i) return {};
    return b.substr(dot);
}

// "dir/" as a whole path component, anywhere.
bool has_dir(sv path, sv dir) {
    for (size_t p = path.find(dir); p != sv::npos; p = path.find(dir, p + 1))
        if (p == 0 || path[p - 1] == '/') return true;
    return false;
}

bool go_vendor(sv path) {
    static constexpr std::array<sv, 9> tlds{"com", "edu", "gov", "in", "me", "net", "org", "fm", "io"};
    const sv key = "vendor/";
    for (size_t p = path.find(key); p != sv::npos; p = path.find(key, p + 1)) {
        size_t i = p + key.size();
        for (;;) {
            size_t start = i;
            while (i < path.size() && is_alnum(path[i])) ++i;
            if (i == start) break;
            while (i < path.size() && path[i] == '-') {
                while (i < path.size() && path[i] == '-') ++i;
                size_t s = i;
                while (i < path.size() && is_alnum(path[i])) ++i;
                if (i == s) { i = path.size(); break; }
            }
            if (i >= path.size() || path[i] != '.') break;
            ++i;
            for (sv t : tlds)
                if (starts(path.substr(i), t)) return true;
        }
    }
    return false;
}

bool esy_lock(sv path) {
    if (path.size() < 8 || !ends(path, "lock") || path.substr(path.size() - 8, 3) != "esy") return false;
    sv head = path.substr(0, path.size() - 8);
    if (head.empty() || head.back() == '/') return true;
    if (head.back() != '.') return false;
    head.remove_suffix(1);
    size_t n = 0;
    while (!head.empty() && is_word(head.back())) head.remove_suffix(1), ++n;
    return n > 0 && (head.empty() || head.back() == '/');
}

// This is the one rule for names that can match across a line break.
bool mise_lock(sv path) {
    for (size_t p = path.find("mise"); p != sv::npos; p = path.find("mise", p + 1)) {
        if (p && path[p - 1] != '/' && path[p - 1] != '\n') continue;
        const size_t start = p + 4;
        const sv rest = path.substr(start, path.find('/', start) - start);
        for (size_t q = rest.find(".lock"); q != sv::npos; q = rest.find(".lock", q + 1)) {
            const size_t end = start + q + 5;
            if ((end == path.size() || path[end] == '\n') && (q == 0 || (rest[0] == '.' && q > 1))) return true;
        }
    }
    return false;
}

bool julia_manifest(sv base) {
    if (starts(base, "Julia")) base.remove_prefix(5);
    if (!starts(base, "Manifest") || !ends(base, ".toml") || base.size() < 13) return false;
    sv mid = base.substr(8, base.size() - 13);
    if (mid.empty()) return true;
    if (!starts(mid, "-v")) return false;
    mid.remove_prefix(2);
    size_t dot = mid.find('.');
    if (dot == sv::npos || dot == 0 || dot + 1 == mid.size()) return false;
    for (size_t i = 0; i < mid.size(); ++i)
        if (i != dot && !is_digit(mid[i])) return false;
    return true;
}

bool sqlx_query(sv path) {
    const sv dir = ".sqlx/query-", tail = ".json";
    const size_t len = dir.size() + 64 + tail.size();
    if (path.size() < len || !ends(path, tail)) return false;
    size_t at = path.size() - len;
    if (path.substr(at, dir.size()) != dir || (at && path[at - 1] != '/')) return false;
    sv hash = path.substr(at + dir.size(), 64);
    return std::all_of(hash.begin(), hash.end(), [](char c) { return is_digit(c) || (c >= 'a' && c <= 'f'); });
}

// Page name for public/<page>.html, or empty.
sv rails_page(sv path) {
    for (sv page : {sv("400"), sv("404"), sv("406-unsupported-browser"), sv("422"), sv("500")}) {
        std::string t = "public/" + std::string(page) + ".html";
        if (ends(path, t) && (path.size() == t.size() || path[path.size() - t.size() - 1] == '/')) return page;
    }
    return {};
}

Lines split(sv data) {
    Lines out;
    if (data.empty()) return out;
    size_t p = 0;
    for (;;) {
        size_t n = data.find('\n', p);
        if (n == sv::npos) { out.push_back(data.substr(p)); return out; }
        out.push_back(data.substr(p, n - p));
        p = n + 1;
    }
}

size_t chars(sv s) {
    return size_t(std::count_if(s.begin(), s.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}

size_t skip_space(sv s, size_t i) {
    while (i < s.size() && is_space(s[i])) ++i;
    return i;
}

bool coffee_body(const Lines& l) {
    if (l.size() < 2 || l[0] != "(function() {" || l[l.size() - 2] != "}).call(this);" || !l.back().empty()) return false;
    auto count = [](sv s, std::initializer_list<sv> words) {
        int n = 0;
        for (size_t i = 0; i < s.size();) {
            size_t step = 1;
            for (sv w : words)
                if (starts(s.substr(i), w)) { ++n; step = w.size(); break; }
            i += step;
        }
        return n;
    };
    int score = 0;
    for (sv s : l)
        if (has(s, "var "))
            score += count(s, {"_fn", "_i", "_len", "_ref", "_results"}) +
                     3 * count(s, {"__bind", "__extends", "__hasProp", "__indexOf", "__slice"});
    return score >= 3;
}

// "Generated by PEG.js" inside the first block comment of the first five lines.
bool peg_parser(const Lines& l) {
    std::string s;
    for (size_t i = 0; i < l.size() && i < 5; ++i) s += l[i];
    size_t i = 0;
    while (i < s.size() && !(s[i] == '/' && i + 1 < s.size() && s[i + 1] == '*')) i += s[i] == '/' ? 2 : 1;
    if (i >= s.size()) return false;
    for (i += 2; i < s.size();) {
        sv rest = sv(s).substr(i);
        if (starts(rest, "Generated by PEG") && rest.size() >= 19 && rest.substr(17, 2) == "js") return true;
        if (s[i] == '*') {
            if (i + 1 >= s.size() || s[i + 1] == '/') return false;
            i += 2;
        } else {
            ++i;
        }
    }
    return false;
}

// ^\s*<word> on some line, where the blank run may span lines.
bool at_line_start(sv data, size_t at) {
    while (at > 0 && is_space(data[at - 1])) {
        if (data[at - 1] == '\n') return true;
        --at;
    }
    return at == 0;
}

bool postscript_font(sv data) {
    const sv a = "currentfile eexec", b = "/sfnts";
    for (size_t p = data.find(a); p != sv::npos; p = data.find(a, p + 1))
        if (p + a.size() < data.size() && is_space(data[p + a.size()]) && at_line_start(data, p)) return true;
    for (size_t p = data.find(b); p != sv::npos; p = data.find(b, p + 1)) {
        size_t i = skip_space(data, p + b.size());
        if (i > p + b.size() && i + 2 < data.size() && data[i] == '[' && is_space(data[i + 1]) && data[i + 2] == '<' &&
            at_line_start(data, p))
            return true;
    }
    return false;
}

int postscript_creator(const Lines& l) {
    for (size_t i = 0; i < l.size() && i < 10; ++i) {
        if (!starts(l[i], "%%Creator: ")) continue;
        sv c = l[i];
        if (std::any_of(c.begin(), c.end(), is_digit)) return int(i + 1);
        for (sv w : {sv("draw"), sv("mpage"), sv("ImageMagick"), sv("inkscape"), sv("MATLAB"), sv("PCBNEW"), sv("pnmtops"),
                     sv("(Unknown)"), sv("Serif Affinity"), sv("Filterimage -tops")})
            if (has(c, w)) return int(i + 1);
        if (has(c, "EAGLE"))
            for (size_t j = 0; j < l.size() && j < 5; ++j)
                if (starts(l[j], "%%Title: EAGLE Drawing ")) return int(j + 1);
        return 0;
    }
    return 0;
}

// Looks for <auto-generated in the comments above the first code of a C# or VB file.
bool net_header(sv s, bool vb) {
    auto eol = [&](size_t i) { while (i < s.size() && s[i] != '\r' && s[i] != '\n') ++i; return i; };
    size_t i = 0;
    while (i < s.size()) {
        if (is_space(s[i])) { i = skip_space(s, i); continue; }
        if (starts(s.substr(i), "\xEF\xBB\xBF")) { i += 3; continue; }
        size_t end = i;
        if (s[i] == '#') {
            end = eol(i);
            std::string d = lower(s.substr(i + 1, end - i - 1));
            size_t k = d.find_first_not_of(" \t");
            sv t = k == std::string::npos ? sv() : sv(d).substr(k);
            auto word = [&](sv w) { return starts(t, w) && (t.size() == w.size() || !is_word(t[w.size()])); };
            if (word("if") || word("elif") || word("else") || word("endif")) return false;
            if (starts(t, "end") && t.size() > 3 && (t[3] == ' ' || t[3] == '\t')) {
                t = t.substr(std::min(t.size(), t.find_first_not_of(" \t", 3)));
                if (word("if")) return false;
            }
            i = end;
            continue;
        }
        if (vb) {
            if (s[i] == '\'') {
                end = eol(i);
            } else if (lower(s.substr(i, 3)) == "rem") {
                size_t j = i + 3;
                if (j >= s.size()) end = j;
                else if (s[j] == ' ' || s[j] == '\t') end = eol(j);
                else if (s[j] == '\r' || s[j] == '\n') end = j + 1;
                else return false;
            } else {
                return false;
            }
        } else if (starts(s.substr(i), "//")) {
            end = eol(i);
        } else if (starts(s.substr(i), "/*")) {
            size_t c = s.find("*/", i + 2);
            end = c == sv::npos ? s.size() : c + 2;
        } else {
            return false;
        }
        sv comment = s.substr(i, end - i);
        if (has(comment, "<autogenerated") || has(comment, "<auto-generated")) return true;
        i = end;
    }
    return false;
}

bool dart_line(sv line) {
    std::string s = lower(line);
    const sv a = "generated code", b = "do not modify";
    for (size_t p = s.find(a); p != std::string::npos; p = s.find(a, p + 1)) {
        size_t i = p + a.size();
        for (int n = 1; n <= 3 && i < s.size(); ++n) {
            if (is_word(s[i])) break;
            ++i;
            while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
            if (n >= 2 && starts(sv(s).substr(i), b)) return true;
        }
    }
    return false;
}

bool gimp_line(sv s) {
    auto name = [](char c) { return is_alnum(c) || c == '-' || c == ' '; };
    if (sv p = "/* GIMP "; starts(s, p)) {
        const sv mid = " C-Source image dump (", tail = ".c) */";
        for (size_t m = s.find(mid, p.size() + 1); m != sv::npos; m = s.find(mid, m + 1)) {
            sv n = s.substr(p.size(), m - p.size());
            if (std::all_of(n.begin(), n.end(), name) && s.find(tail, m + mid.size() + 1) != sv::npos) return true;
        }
    }
    if (sv p = "/*  GIMP header image file format ("; starts(s, p)) {
        size_t i = p.size();
        while (i < s.size() && name(s[i])) ++i;
        if (i > p.size() && starts(s.substr(i), "): ") && s.find(".h  */", i + 4) != sv::npos) return true;
    }
    return false;
}

bool doxygen_line(sv line) {
    std::string s = lower(line);
    for (size_t p = s.find("<!--"); p != std::string::npos; p = s.find("<!--", p + 1)) {
        size_t i = skip_space(s, p + 4);
        const sv w = "generated by doxygen";
        if (i == p + 4 || !starts(sv(s).substr(i), w)) continue;
        size_t j = skip_space(s, i + w.size());
        if (j == i + w.size()) continue;
        size_t k = j;
        while (k < s.size() && (is_digit(s[k]) || s[k] == '.')) ++k;
        if (k > j && starts(sv(s).substr(skip_space(s, k)), "-->")) return true;
    }
    return false;
}

std::map<std::string, std::string> meta_attributes(sv a) {
    if (ends(a, "/")) a.remove_suffix(1);
    while (!a.empty() && (is_space(a.front()) || a.front() == 0)) a.remove_prefix(1);
    while (!a.empty() && (is_space(a.back()) || a.back() == 0)) a.remove_suffix(1);
    std::map<std::string, std::string> out;
    std::string l = lower(a);
    for (size_t i = 0; i < a.size();) {
        size_t next = i + 1;
        if (i == 0 || is_space(a[i]))
            for (size_t k : {i, i + 1}) {
                if (k == i && i != 0) continue;
                if (k == i + 1 && !is_space(a[i])) continue;
                bool done = false;
                for (sv key : {sv("name"), sv("content"), sv("value")}) {
                    if (k > l.size() || !starts(sv(l).substr(k), key)) continue;
                    size_t p = skip_space(a, k + key.size());
                    if (p >= a.size() || a[p] != '=') continue;
                    p = skip_space(a, p + 1);
                    if (p >= a.size()) continue;
                    size_t e;
                    if (a[p] == '"' || a[p] == '\'') {
                        e = a.find(a[p], p + 1);
                        if (e == sv::npos || e == p + 1) continue;
                        out[std::string(key)] = std::string(a.substr(p + 1, e - p - 1));
                        ++e;
                    } else {
                        e = p;
                        while (e < a.size() && !is_space(a[e]) && a[e] != '"' && a[e] != '\'') ++e;
                        out[std::string(key)] = std::string(a.substr(p, e - p));
                    }
                    next = e;
                    done = true;
                    break;
                }
                if (done) break;
            }
        i = next;
    }
    return out;
}

bool generator_name(sv value) {
    std::string v = lower(value);
    auto word = [&](size_t n) { return v.size() == n || !is_word(v[n]); };
    for (sv w : {sv("jlatex2html"), sv("latex2html"), sv("groff"), sv("makeinfo"), sv("texi2html"), sv("ronn")})
        if (starts(v, w) && word(w.size())) return true;
    if (starts(v, "org")) {
        size_t i = skip_space(v, 3);
        if (i > 3 && starts(sv(v).substr(i), "mode") && word(i + 4)) return true;
    }
    return false;
}

bool html_generator(const Lines& l) {
    std::string s;
    for (size_t i = 0; i < l.size() && i < 31; ++i) {
        if (i) s += ' ';
        s += l[i];
    }
    std::string low_s = lower(s);
    // The next tag is looked for behind the end of this one, as in Linguist.
    for (size_t p = low_s.find("<meta"); p != std::string::npos; p = low_s.find("<meta", p + 1)) {
        size_t a = p + 5;
        if (a >= s.size() || !is_space(s[a])) continue;
        size_t e = s.find('>', a);
        if (e == std::string::npos) break;
        p = e;
        auto m = meta_attributes(sv(s).substr(a, e - a));
        if (lower(m["name"]) == "generator" && (generator_name(m["content"]) || generator_name(m["value"]))) return true;
    }
    return false;
}

GeneratedHit hit(const char* rule, const Lines& l, size_t index) {
    GeneratedHit h{rule, int(index + 1), {}};
    if (index < l.size()) {
        const sv line = l[index];
        size_t end = std::min<size_t>(line.size(), 200);
        while (end && end < line.size() && (static_cast<unsigned char>(line[end]) & 0xC0) == 0x80) --end;  // not inside a letter
        h.text = line.substr(0, end);
    }
    while (!h.text.empty() && is_space(h.text.back())) h.text.pop_back();
    return h;
}

// The rules where ^ and $ stand for a line of the name. Almost every name has one line.
const char* line_rule(sv path, bool map) {
    const sv base = basename(path);
    const std::string lpath = lower(path), lbase = lower(base);
    const auto yes = [](const char* rule) { return rule; };

    if (has_dir(path, ".idea/")) return yes("IntelliJ file");
    if (starts(path, "Pods/") || has(path, "/Pods/")) return yes("CocoaPods");
    if (has_dir(path, "Carthage/Build/")) return yes("Carthage build");
    if (has(path, "__generated__/")) return yes("__generated__ directory");
    if (ends(lpath, ".feature.cs")) return yes("SpecFlow file");
    // These names are not anchored in Linguist, so Cargo.lock.d/x.c matches too.
    for (const char* n : {"composer.lock", "Cargo.lock", "Cargo.toml.orig", "deno.lock", "Gopkg.lock", "glide.lock",
                          "Package.resolved", "poetry.lock", "pdm.lock", "uv.lock", "pixi.lock", "npm-shrinkwrap.json",
                          "package-lock.json", "pnpm-lock.yaml", "Pipfile.lock"})
        if (has(path, n)) return yes("lock file");
    for (const char* n : {"flake.lock", "MODULE.bazel.lock", "bun.lock", "bun.lockb", "apm.lock.yaml", ".terraform.lock.hcl"})
        if (base == n) return yes("lock file");
    if (esy_lock(path)) return yes("lock file");
    if (has(path, "node_modules/")) return yes("node_modules");
    if (go_vendor(path)) return yes("Go vendor directory");
    if (has_dir(path, ".pnp.")) return yes("Yarn Plug'n'Play");
    if (has(path, "Godeps/")) return yes("Godeps");
    for (sv t : {sv(".zep.c"), sv(".zep.h"), sv(".zep.php")})
        if (ends(path, t) && path.size() > t.size()) return yes("Zephir output");
    if (has_dir(path, "htmlcov/")) return yes("coverage report");
    if (map && (ends(lpath, ".js.map") || ends(lpath, ".css.map"))) return yes("source map");
    if (lbase == "gradlew" || lbase == "gradlew.bat") return yes("Gradle wrapper");
    if (lbase == "mvnw" || lbase == "mvnw.cmd") return yes("Maven wrapper");
    if (base == ".secrets.baseline") return yes("secrets baseline");
    if (julia_manifest(base)) return yes("Julia manifest");
    if (ends(lpath, "_tlb.pas")) return yes("Pascal type library");
    if (sqlx_query(path)) return yes("sqlx query");
    return nullptr;
}

}  // namespace

GeneratedHit generated_by_path(sv path) {
    const sv ext = extname(path), base = basename(path);
    const std::string lbase = lower(base), lext = lower(ext);
    auto yes = [&](const char* rule) { return GeneratedHit{rule, 0, std::string(path)}; };

    if (in(ext, {".nib", ".xcworkspacedata", ".xcuserstate"})) return yes("Xcode file");
    for (sv line : split(path))
        if (const char* rule = line_rule(line, lext == ".map")) return yes(rule);
    if (mise_lock(path)) return yes("lock file");
    if (in(lext, {".cs", ".vb"})) {
        sv stem = sv(lbase).substr(0, lbase.size() - 3);
        if (starts(lbase, "temporarygeneratedfile_") || ends(stem, ".designer") || ends(stem, ".generated") ||
            ends(stem, ".g") || ends(stem, ".g.i"))
            return yes("generated .NET file name");
    }
    if (base == "pkg.generated.mbti") return yes("MoonBit interface");
    return {};
}

bool has_content_rule(sv path) {
    const std::string e = lower(extname(path));
    return in(e, {".js", ".css", ".map", ".xml", ".cs", ".vb", ".ps", ".eps", ".pfa", ".go", ".proto", ".py", ".java",
                  ".h", ".cc", ".cpp", ".m", ".rb", ".php", ".ts", ".yml", ".g", ".c", ".mod", ".meta", ".rd", ".hpp",
                  ".dart", ".yy", ".yyp", ".dsp", ".lua", ".html", ".htm", ".xhtml", ".rbi", ".frm"}) ||
           has(path, "ppport.h\n");
}

GeneratedHit generated_by_content(sv path, sv data) {
    const sv ext = extname(path);
    const std::string lext = lower(ext);
    const Lines l = split(data);
    const size_t n = l.size();
    if (n == 0) return {};

    auto first = [&](size_t k, auto&& test) -> size_t {
        for (size_t i = 0; i < n && i < k; ++i)
            if (test(l[i])) return i;
        return sv::npos;
    };
    auto first_has = [&](size_t k, sv part) { return first(k, [&](sv s) { return has(s, part); }); };
    const size_t no = sv::npos;
    size_t i;

    if (lext == ".js" || lext == ".css") {
        size_t total = 0;
        for (sv s : l) total += chars(s);
        if (total / n > 110)
            return {"minified file", 0, "average line is " + std::to_string(total / n) + " characters"};
        for (size_t k = n > 2 ? n - 2 : 0; k < n; ++k) {
            sv s = l[k];
            bool mark = s.size() > 4 && s[0] == '/' && (s[1] == '/' || s[1] == '*') && (s[2] == '#' || s[2] == '@') &&
                        (starts(s.substr(3), " sourceURL") || starts(s.substr(3), " sourceMappingURL"));
            if (mark || has(s, "sourceURL=")) return hit("source map comment", l, k);
        }
    }
    if (lext == ".map") {
        sv s = l[0];
        if (starts(s, "/** Begin line maps. **/{")) return hit("source map", l, 0);
        if (sv p = "{\"version\":"; starts(s, p)) {
            size_t k = p.size();
            while (k < s.size() && is_digit(s[k])) ++k;
            if (k > p.size() && k < s.size() && s[k] == ',') return hit("source map", l, 0);
        }
    }
    if (ext == ".js") {
        if (starts(l[0], "// Generated by ")) return hit("CoffeeScript output", l, 0);
        if (coffee_body(l)) return hit("CoffeeScript output", l, 0);
        if (peg_parser(l)) return hit("PEG.js parser", l, 0);
        if (n > 6 && has(l[5], "GENERATED CODE -- DO NOT EDIT!")) return hit("protocol buffer code", l, 5);
        if (n > 1 && (starts(l[0], "/* parser generated by jison ") || starts(l[0], "/* generated by jison-lex ")))
            return hit("Jison parser", l, 0);
    }
    if (lext == ".xml" && n > 3 && has(l[1], "<doc>") && has(l[2], "<assembly>") && has(l[n - 2], "</doc>"))
        return hit(".NET documentation", l, 1);
    if (in(ext, {".ps", ".eps", ".pfa"})) {
        if (postscript_font(data)) return {"PostScript font data", 0, {}};
        if (int k = postscript_creator(l)) return hit("PostScript creator", l, size_t(k - 1));
    }
    if (in(ext, {".c", ".cpp"}) && n > 1 && has(l[0], "Generated by Cython")) return hit("Cython output", l, 0);
    if ((lext == ".cs" || lext == ".vb") && net_header(data, lext == ".vb")) {
        i = first(n, [](sv s) { return has(s, "<autogenerated") || has(s, "<auto-generated"); });
        return hit("auto-generated comment", l, i);
    }
    if (ext == ".go" && n > 1 && (i = first(40, [](sv s) { return starts(s, "// Code generated "); })) != no)
        return hit("Go generated header", l, i);
    if (ext == ".proto" && n > 1 && (i = first_has(20, "This file was autogenerated by go-to-protobuf")) != no)
        return hit("go-to-protobuf header", l, i);
    if (in(ext, {".py", ".java", ".h", ".cc", ".cpp", ".m", ".rb", ".php"}) && n > 1 &&
        (i = first_has(3, "Generated by the protocol buffer compiler.  DO NOT EDIT!")) != no)
        return hit("protocol buffer code", l, i);
    if (ext == ".ts" && n > 4 && has(l[0], "Code generated by protoc-gen-ts_proto. DO NOT EDIT."))
        return hit("protocol buffer code", l, 0);
    if (ext == ".rb" && n > 1 && (i = first(3, [](sv s) {
            return has(s, "Code generated by protoc-gen-twirp_ruby") && has(s, "DO NOT EDIT."); })) != no)
        return hit("Twirp code", l, i);
    if (in(ext, {".rb", ".py", ".go", ".js", ".m", ".java", ".h", ".cc", ".cpp", ".php"}) &&
        (i = first_has(6, "Autogenerated by Thrift Compiler")) != no)
        return hit("Thrift code", l, i);
    if (ext == ".h" && n > 2 && has(l[0], "/* DO NOT EDIT THIS FILE - it is machine generated */") &&
        has(l[1], "#include <jni.h>"))
        return hit("JNI header", l, 0);
    if (ext == ".yml" && n > 2 && has(l[n - 2], "recorded_with: VCR")) return hit("VCR cassette", l, n - 2);
    if (ext == ".g" && n > 2 && has(l[1], "generated by Xtest")) return hit("ANTLR output", l, 1);
    if (ext == ".mod" && n > 1 && (has(l[0], "PCBNEW-LibModule-V") || has(l[0], "GFORTRAN module version '")))
        return hit("module file", l, 0);
    if (ext == ".meta" && n > 1 && has(l[0], "fileFormatVersion: ")) return hit("Unity meta file", l, 0);
    if (ext == ".rb" && n > 2 && starts(l[2], "# This file is automatically generated by Racc"))
        return hit("Racc parser", l, 2);
    if (ext == ".java" && n > 1 && starts(l[0], "/* The following code was generated by JFlex "))
        return hit("JFlex lexer", l, 0);
    if (ext == ".java" && n > 1 && starts(l[0], "// This is a generated file. Not intended for manual editing."))
        return hit("Grammar-Kit parser", l, 0);
    if (ext == ".Rd" && n > 1 && has(l[0], "% Generated by roxygen2: do not edit by hand"))
        return hit("roxygen2 page", l, 0);
    if (in(lext, {".html", ".htm", ".xhtml"}) && n > 1) {
        if ((i = first_has(2, "<!-- Generated by pkgdown: do not edit by hand -->")) != no)
            return hit("pkgdown page", l, i);
        if (n > 2 && starts(l[2], "<!-- This is an automatically generated file.")) return hit("generated page", l, 2);
        if ((i = first(31, doxygen_line)) != no) return hit("Doxygen page", l, i);
        if (html_generator(l)) return {"HTML generator tag", 0, {}};
    }
    if (sv page = rails_page(path); !page.empty()) {
        std::string marker = "<!-- This file lives in public/" + std::string(page) + ".html -->";
        if ((i = first_has(n, marker)) != no) return hit("Rails error page", l, i);
    }
    if (in(ext, {".cpp", ".hpp", ".h", ".cc"}) && n > 1 && starts(l[0], "// Generated by the gRPC"))
        return hit("gRPC code", l, 0);
    if (ext == ".py" && n > 1 && starts(l[0], "# Generated by the gRPC Python")) return hit("gRPC code", l, 0);
    if (ext == ".dart" && n > 1 && (i = first(3, dart_line)) != no) return hit("Dart generated header", l, i);
    if ((ends(path, "ppport.h") || has(path, "ppport.h\n")) && n > 10 && has(l[8], "Automatically created by Devel::PPPort"))
        return hit("ppport.h", l, 8);
    if (in(ext, {".yy", ".yyp"}) && n > 3) {
        std::string s;
        for (size_t k = 0; k < 3; ++k) s += l[k];
        size_t k = skip_space(s, 0);
        if (k < s.size() && (s[k] == '{' || s[k] == '[')) return hit("GameMaker file", l, 0);
        sv z = l[0];
        if (z.size() > 6 && is_digit(z[0]) && z[1] == '.' && is_digit(z[2]) && z[3] == '.' && is_digit(z[4]) &&
            z.find("|{", 6) != no)
            return hit("GameMaker file", l, 0);
    }
    if (in(ext, {".c", ".h"}) && gimp_line(l[0])) return hit("GIMP image", l, 0);
    if (lext == ".dsp" && (i = first_has(3, "# Microsoft Developer Studio Generated Build File")) != no)
        return hit("Visual Studio 6 project", l, i);
    if (in(ext, {".js", ".py", ".lua", ".cpp", ".h", ".java", ".cs", ".php"}) &&
        (i = first_has(3, "Generated by Haxe")) != no)
        return hit("Haxe output", l, i);
    if (lext == ".java" && (i = first_has(2, "This file is generated by jOOQ.")) != no) return hit("jOOQ code", l, i);
    if (lext == ".rbi" && n >= 5 && starts(l[0], "# typed:") && has(l[2], "DO NOT EDIT MANUALLY") &&
        (starts(l[4], "# Please run `bin/tapioca") ||
         starts(l[4], "# Please instead update this file by running `bin/tapioca")))
        return hit("Tapioca file", l, 2);
    if (lext == ".frm" && has(l[0], "TYPE=VIEW")) return hit("MySQL view", l, 0);
    return {};
}

}  // namespace rsu
