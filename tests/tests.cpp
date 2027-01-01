// SPDX-License-Identifier: GPL-3.0-or-later
// Builds small repositories with git plumbing and checks what the tool says.
// usage: rsunseen_tests <path to rsunseen> [part]
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#define NOGDI
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <csignal>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#endif

#include "audit.h"
#include "characters.h"
#include "command.h"
#include "drawn.h"
#include "generated.h"
#include "lockfile.h"
#include "page.h"
#include "report.h"
#include "scan.h"
#include "since.h"

namespace fs = std::filesystem;
using namespace std::string_literals;

static void set_env(const char* key, const std::string& value) {
#ifdef _WIN32
    _putenv_s(key, value.c_str());
#else
    setenv(key, value.c_str(), 1);
#endif
}

static int failed = 0, passed = 0;

static void check(bool ok, const std::string& what) {
    if (ok) { ++passed; return; }
    ++failed;
    std::cout << "FAILED: " << what << "\n";
}

struct File {
    std::string content;
    std::string mode = "100644";
};
using Tree = std::map<std::string, File>;

struct Repo {
    fs::path dir;
    mutable std::optional<rsu::Git> reader;  // looks at the repository once, not in every scan

    explicit Repo(const std::string& name) {
        dir = fs::temp_directory_path() / ("rsunseen-test-" + name);
        fs::remove_all(dir);
        fs::create_directories(dir);
        git({"init", "-q"});
    }
    ~Repo() {
        std::error_code e;
        fs::remove_all(dir, e);
    }

    std::string git(std::vector<std::string> a, const std::string& in = {}) const {
        std::vector<std::string> all{"git", "-C", dir.string(), "-c", "core.protectNTFS=false", "-c", "user.name=Test", "-c", "user.email=test@example.invalid"};
        all.insert(all.end(), a.begin(), a.end());
        auto r = rsu::run_process(all, in);
        if (r.status != 0) {
            std::cout << "git " << a[0] << " failed: " << r.err << "\n";
            std::exit(3);
        }
        while (!r.out.empty() && (r.out.back() == '\n' || r.out.back() == '\r')) r.out.pop_back();
        return r.out;
    }

    // Goes around the index and the folder, so odd names work on every system. A commit
    // without a parent of its own gets the one before it. Returns the ids. One git writes
    // them all, because starting git takes most of the time on Windows.
    std::vector<std::string> import(const std::vector<Tree>& trees, const std::string& parent) const {
        std::string in = "feature done\n";
        for (size_t i = 0; i < trees.size(); ++i) {
            const std::string mark = std::to_string(i + 1);
            in += "commit refs/test\nmark :" + mark + "\ncommitter Test <test@example.invalid> 0 +0000\ndata 1\nx\n";
            if (i) in += "from :" + std::to_string(i) + "\n";
            else if (!parent.empty()) in += "from " + parent + "\n";
            in += "deleteall\n";
            for (const auto& [path, f] : trees[i]) {
                std::string quoted;
                for (char c : path) quoted += c == '\n' ? "\\n"s : c == '"' || c == '\\' ? "\\"s + c : std::string(1, c);
                const bool module = f.mode == "160000";
                in += "M " + f.mode + (module ? " " + f.content : " inline") + " \"" + quoted + "\"\n";
                if (!module) in += "data " + std::to_string(f.content.size()) + "\n" + f.content + "\n";
            }
            in += "\nget-mark :" + mark + "\n";
        }
        std::istringstream out(git({"-c", "fastimport.unpackLimit=1", "-c", "core.ignoreCase=false", "fast-import", "--quiet", "--force"}, in + "done\n"));
        std::vector<std::string> ids;
        for (std::string id; out >> id;) ids.push_back(id);
        if (ids.size() != trees.size()) std::cout << "git fast-import gave no ids\n", std::exit(3);
        return ids;
    }

    std::string commit(const Tree& t, const std::string& parent = {}) const { return import({t}, parent)[0]; }

    rsu::Report scan(const Tree& before, const Tree& after) const {
        if (!reader) reader.emplace(dir.string());
        const auto ids = import({before, after}, {});
        return rsu::scan(*reader, ids[0], ids[1]);
    }
};

static std::string row(int i, size_t width) {
    char n[16];
    std::snprintf(n, sizeof n, "%05d ", i);
    std::string s = n;
    while (s.size() < width) s += "abcdefghijklmnopqrstuvwxyz0123456789";
    return s.substr(0, width);
}

static std::string rows(int count, size_t width, int mark_every = 0) {
    std::string s;
    for (int i = 0; i < count; ++i) {
        std::string r = row(i, width);
        if (mark_every && i % mark_every == 0) r.back() = '!';
        s += r + "\n";
    }
    return s;
}

// "kind shown" for each path, with a star when the change closed the file itself.
static std::map<std::string, std::string> said(const rsu::Report& r) {
    std::map<std::string, std::string> m;
    for (const auto& i : r.items) {
        std::string& s = m[i.path];
        s += (s.empty() ? ""s : ", "s) + name(i.kind) + " " + name(i.shown) + (i.hidden_here ? "*" : "");
    }
    return m;
}

static void expect(const rsu::Report& r, const std::map<std::string, std::string>& want, const std::string& title) {
    const auto got = said(r);
    for (const auto& [p, s] : want) {
        auto it = got.find(p);
        check(it != got.end() && it->second == s, title + ": " + rsu::visible(p) + " should be \"" + s + "\" but is \"" +
                                                      (it == got.end() ? "not listed" : it->second) + "\"");
    }
    for (const auto& [p, s] : got) check(want.count(p) > 0, title + ": " + rsu::visible(p) + " should not be listed, it is \"" + s + "\"");
}

// The files of the pull requests that were read on github.com on 25 December 2026.
static void measured_page() {
    Repo repo("page");
    Tree a, b;
    std::map<std::string, std::string> want;
    const std::string closed = "generated closed", maybe = "large may be closed";
    for (int n : {397, 398, 399, 400, 401, 457}) {
        std::string p = "lines_" + std::to_string(n) + ".txt";
        b[p] = {rows(n, 20)};
        if (n > 399) want[p] = maybe;
    }
    std::string no_newline = rows(399, 20);
    no_newline.pop_back();
    b["lines_399_no_newline.txt"] = {no_newline};
    want["lines_399_no_newline.txt"] = maybe;
    b["bytes_14000.txt"] = {rows(200, 68)};
    b["bytes_16000.txt"] = {rows(200, 78)};
    want["bytes_16000.txt"] = maybe;
    a["context.txt"] = {rows(500, 20)};
    b["context.txt"] = {rows(500, 20, 10)};
    want["context.txt"] = maybe;

    for (std::string p : {"nodiff_new", "nodiff_old", "binary_new", "binary_old", "marked_new", "marked_old", "unmarked", "plain"}) {
        a[p + ".txt"] = {rows(30, 20)};
        b[p + ".txt"] = {rows(30, 20, 6)};
    }
    a[".gitattributes"] = {"nodiff_old.txt -diff\nbinary_old.txt binary\nmarked_old.txt linguist-generated\nunmarked.txt linguist-generated\n"};
    b[".gitattributes"] = {"nodiff_old.txt -diff\nnodiff_new.txt -diff\nbinary_old.txt binary\nbinary_new.txt binary\n"
                           "marked_old.txt linguist-generated\nmarked_new.txt linguist-generated\n"};
    want["marked_old.txt"] = closed;
    want["marked_new.txt"] = closed + "*";
    b["nested/.gitattributes"] = {"inner.txt linguist-generated\n"};
    b["nested/inner.txt"] = {"one\ntwo\n"};
    want["nested/inner.txt"] = closed;

    const std::string go = "package x\n\nfunc A() int { return 1 }\n";
    a["header.go"] = {go};
    b["header.go"] = {"// Code generated by hand. DO NOT EDIT.\n\n" + go};
    want["header.go"] = closed + "*";
    a["map.js"] = {"function a() { return 1 }\n"};
    b["map.js"] = {"function a() { return 2 }\n//# sourceMappingURL=map.js.map\n"};
    want["map.js"] = closed + "*";
    b["Cargo.lock"] = {"version = 3\n"};
    want["Cargo.lock"] = closed;
    b["yarn.lock"] = {"# yarn lockfile v1\n"};
    b["blob.bin"] = {std::string("\0\1\2\3", 4)};
    want["blob.bin"] = "binary closed";
    a["gone.txt"] = {"x\n"};
    want["gone.txt"] = "deleted closed";
    expect(repo.scan(a, b), want, "measured page");
}

// Two more pull requests read on github.com on 25 December 2026: attribute
// macros, and names that differ only in upper and lower case.
static void macros_and_case() {
    Repo repo("macros");
    repo.git({"config", "core.ignoreCase", "true"});  // the default on Windows and macOS
    const std::string text = "first line\nsecond line\n";
    auto page = [&](const std::string& marks, const std::string& closed, const std::string& open, Tree extra, const std::string& title) {
        std::map<std::string, std::string> want;
        extra[".gitattributes"] = {marks};
        for (const auto& [list, shut] : {std::pair{closed, true}, std::pair{open, false}}) {
            std::istringstream names(list);
            for (std::string p; names >> p;) {
                if (!extra.count(p)) extra[p] = {text};
                if (shut) want[p] = "generated closed";
            }
        }
        expect(repo.scan({}, extra), want, title);
    };
    page("early late\n"
         "[attr]gen linguist-generated\n[attr]gentrue linguist-generated=true\n[attr]genfalse linguist-generated=false\n"
         "[attr]nogen -linguist-generated\n[attr]outer gen\n[attr]multi -diff linguist-generated\n[attr]Upper linguist-generated\n"
         "[attr]twice -linguist-generated\n[attr]twice linguist-generated\n[attr] spaced linguist-generated\n"
         "  [attr]indented linguist-generated\n[ATTR]loud linguist-generated\n[attr]binary linguist-generated\n"
         "bare gen\nwithtrue gentrue\na/Cargo.lock genfalse\nb/Cargo.lock nogen\nnested outer\nseveral multi\n"
         "lowercase_use upper\nuppercase_use Upper\ndefined_twice twice\nspace_after spaced\nspace_before indented\n"
         "loud_keyword loud\nbuiltin binary\nthen_unset gen\nthen_unset -gen\nthen_mark_off gen\n"
         "then_mark_off -linguist-generated\noff_then_macro -linguist-generated\noff_then_macro gen\nvalue gen=true\n"
         "unspecified linguist-generated\nunspecified !gen\n[attr]late linguist-generated\n",
         "early bare withtrue nested several uppercase_use defined_twice space_before builtin off_then_macro unspecified sub/root_macro",
         "a/Cargo.lock b/Cargo.lock lowercase_use space_after loud_keyword then_unset then_mark_off value sub/own_macro",
         {{"sub/.gitattributes", {"[attr]subgen linguist-generated\nown_macro subgen\nroot_macro gen\n"}}}, "macros");

    const std::string go = "enerated by hand. DO NOT EDIT.\npackage a\n", js = "var a = 1;\nvar b = 2;\n//# source";
    page("PATTERN_UPPER.TXT linguist-generated\npattern_lower.txt linguist-generated\nexact.txt linguist-generated\n"
         "Folder_Upper/* linguist-generated\nattribute_name Linguist-Generated\nfalse_upper linguist-generated=FALSE\n"
         "false_title linguist-generated=False\ntrue_upper linguist-generated=TRUE\nno linguist-generated=no\n"
         "v1/Cargo.lock linguist-generated=FALSE\nv2/Cargo.lock linguist-generated=false\n",
         "exact.txt false_upper false_title true_upper no v1/Cargo.lock v3/Cargo.lock package-lock.json n1/node_modules/a.txt "
         "a.designer.cs B.Designer.CS a.nib code/a.go code/a.js code/b.JS",
         "pattern_upper.txt Pattern_Lower.txt folder_upper/a.txt attribute_name v2/Cargo.lock cargo.lock CARGO.LOCK "
         "Package-Lock.json n2/Node_Modules/a.txt b.NIB attrfile/a.txt code/b.GO code/c.go code/c.js",
         {{"attrfile/.GitAttributes", {"a.txt linguist-generated\n"}},
          {"code/a.go", {"// Code g" + go}}, {"code/b.GO", {"// Code g" + go}}, {"code/c.go", {"// code g" + go}},
          {"code/a.js", {js + "MappingURL=a.js.map\n"}}, {"code/b.JS", {js + "MappingURL=a.js.map\n"}}, {"code/c.js", {js + "mappingurl=a.js.map\n"}}},
         "upper and lower case");
}

// The files of pull request 20: line endings, byte order marks, quotes and long lines in .gitattributes.
static void attribute_files() {
    Repo repo("attributes");
    const std::string set = " linguist-generated", bom = "\xEF\xBB\xBF", u = "\xC3\xBC";
    auto padded = [&](size_t length) { return "a.txt" + std::string(length - 5 - set.size(), ' ') + set; };
    Tree b;
    std::map<std::string, std::string> want;
    auto folder = [&](const std::string& name, const std::string& attributes, const std::vector<std::string>& closed, const std::vector<std::string>& open) {
        b[name + "/.gitattributes"] = {attributes};
        for (const auto& p : closed) b[name + "/" + p] = {"1\n"}, want[name + "/" + p] = "generated closed";
        for (const auto& p : open) b[name + "/" + p] = {"1\n"};
    };
    folder("crlf", "a.txt" + set + "\r\nb.txt" + set + "=true\r\nc.txt text\r\n", {"a.txt", "b.txt"}, {"c.txt"});
    folder("crlf_false", "Cargo.lock" + set + "=false\r\n", {}, {"Cargo.lock"});
    folder("crlf_unset", "Cargo.lock -linguist-generated\r\n", {}, {"Cargo.lock"});
    folder("crlf_blank", "\r\n# note\r\n\r\na.txt" + set + "\r\n", {"a.txt"}, {});
    folder("cr_only", "x.txt text\ra.txt" + set + "\r", {"x.txt"}, {"a.txt"});
    folder("no_newline", "a.txt" + set, {"a.txt"}, {});
    folder("bom", bom + "a.txt" + set + "\nb.txt" + set + "\n", {"b.txt"}, {"a.txt"});
    folder("bom_crlf", bom + "a.txt" + set + "\r\nb.txt" + set + "\r\n", {"b.txt"}, {"a.txt"});
    folder("bom_note", bom + "# note\na.txt" + set + "\n", {"a.txt"}, {});
    folder("bom_false", bom + "Cargo.lock" + set + "=false\n", {"Cargo.lock"}, {});
    folder("quoted", "\"a b.txt\"" + set + "\n\"plain.txt\"" + set + "\n\"oct\\303\\274.txt\"" + set + "\nraw" + u + ".txt" + set +
                         "\n\"star*.txt\"" + set + "\n\"open.txt" + set + "\n\"glued.txt\"linguist-generated\n'single.txt'" + set + "\n",
           {"a b.txt", "plain.txt", "oct" + u + ".txt", "raw" + u + ".txt", "star1.txt", "glued.txt"}, {"open.txt", "single.txt"});
    folder("quoted_crlf", "\"a b.txt\"" + set + "\r\n", {"a b.txt"}, {});
    folder("spaces", "back\\ slash.txt" + set + "\nquestion?mark.txt" + set + "\nclass[[:space:]]x.txt" + set + "\n  indented.txt" + set +
                         "\ntab.txt\tlinguist-generated\ntrailing.txt" + set + "  \t\n",
           {"question mark.txt", "class x.txt", "indented.txt", "tab.txt", "trailing.txt"}, {"back slash.txt"});
    folder("long_2047", padded(2047) + "\nb.txt" + set + "\n", {"a.txt", "b.txt"}, {});
    folder("long_2046_crlf", padded(2046) + "\r\n", {"a.txt"}, {});
    std::string wide;
    for (char c : "a.txt" + set + "\r\n") wide += c, wide += '\0';
    folder("utf16", "\xFF\xFE" + wide, {}, {"a.txt"});
    want["utf16/.gitattributes"] = "binary closed";
    want["cr_only/.gitattributes"] = "characters partly shown";
    expect(repo.scan({}, b), want, ".gitattributes files as editors write them");
    // GitHub does not take such a line, but it may be in a repository from before that rule.
    check(repo.scan({}, {{".gitattributes", {padded(2048) + "\n"}}, {"a.txt", {"1\n"}}}).items.empty(), "git skips a line with 2,048 bytes");
}

// Files of three more pull requests from the same day. Only the first 512,000
// bytes of a file decide whether it counts as generated.
static void first_part_decides() {
    Repo repo("big");
    const std::string map = "//# sourceMappingURL=x.js.map\n";
    auto fill = [](size_t bytes, size_t width) {
        std::string s;
        while (bytes) {
            const size_t n = std::min(bytes, width);
            s += std::string(n - 1, '/') + "\n";
            bytes -= n;
        }
        return s;
    };
    const size_t cut = 512000;
    Tree b;
    b["end_300000.js"] = {fill(300000 - map.size(), 40) + map};
    b["end_512000.js"] = {fill(cut - map.size(), 100) + map};
    b["end_512100.js"] = {fill(cut + 100 - map.size(), 100) + map};
    b["ends_511990.js"] = {fill(cut - 10 - map.size(), 100) + map + fill(100000, 100)};
    b["starts_511975.js"] = {fill(cut - 25, 100) + map + fill(100000, 100)};
    b["starts_511985.js"] = {fill(cut - 15, 100) + map + fill(100000, 100)};
    b["long_then_short.js"] = {fill(cut, 150) + fill(200000, 30)};
    b["header.go"] = {"// Code generated by hand. DO NOT EDIT.\npackage a\n" + fill(700000, 60)};
    std::map<std::string, std::string> want;
    for (const char* p : {"end_300000.js", "end_512000.js", "ends_511990.js", "starts_511975.js", "long_then_short.js", "header.go"}) want[p] = "generated closed";
    for (const char* p : {"end_512100.js", "starts_511985.js"}) want[p] = "large may be closed";
    expect(repo.scan({}, b), want, "files around 512,000 bytes");

    // The old file is open and has more bytes than GitHub searches, so its end is looked at as well.
    const std::string code = "package a\n" + fill(700000, 60), header = "// Code generated by x\n";
    expect(repo.scan({{"a.go", {code}}}, {{"a.go", {header + code}}}), {{"a.go", "generated closed*"}}, "a large file gets a header");
}

static void hide_and_change() {
    Repo repo("hide");
    const std::string mark = "*.gen linguist-generated\n";
    {
        Tree a{{"a.txt", {"1\n2\n3\n4\n"}}}, b{{"a.gen", {"1\n2\n3\n5\n"}}, {".gitattributes", {mark}}};
        auto r = repo.scan(a, b);
        expect(r, {{"a.gen", "generated closed*"}}, "renamed into a mark and changed");
        check(r.items.size() == 1 && r.items[0].old_path == "a.txt", "the old name is kept");
    }
    {
        Tree a{{"a.txt", {"1\n2\n"}}}, b{{"a.gen", {"1\n2\n"}}, {".gitattributes", {mark}}};
        expect(repo.scan(a, b), {}, "renamed into a mark without a change");
    }
    {
        Tree a{{"a.gen", {"1\n"}}}, b{{"a.gen", {"1\n"}}, {".gitattributes", {mark}}};
        expect(repo.scan(a, b), {}, "marked without a change");
    }
    {
        Tree a, b{{"a.gen", {"1\n"}}, {".gitattributes", {mark}}};
        expect(repo.scan(a, b), {{"a.gen", "generated closed"}}, "new file under a new mark");
    }
    {
        Tree a{{"Cargo.lock", {"1\n"}}}, b{{"Cargo.lock", {"2\n"}}, {".gitattributes", {"Cargo.lock -linguist-generated\n"}}};
        expect(repo.scan(a, b), {}, "the change opens a lock file");
        expect(repo.scan(b, {{"Cargo.lock", {"3\n"}}}), {{"Cargo.lock", "generated closed*"}, {".gitattributes", "deleted closed"}},
               "the change closes an opened lock file");
    }
    for (std::string v : {"=true", "=0", "=yes"}) {
        Tree a{{"a", {"1\n"}}}, b{{"a", {"2\n"}}, {".gitattributes", {"a linguist-generated" + v + "\n"}}};
        expect(repo.scan(a, b), {{"a", "generated closed*"}}, "linguist-generated" + v);
    }
    for (std::string v : {"a linguist-generated=false\n", "a -linguist-generated\n", "a !linguist-generated\n", "a linguist-vendored\n"}) {
        Tree a{{"a", {"1\n"}}}, b{{"a", {"2\n"}}, {".gitattributes", {v}}};
        expect(repo.scan(a, b), {}, v);
    }
}

// Two cases where the base branch, or a line the page shows, already told the
// reader that the file is not written by hand. Each has a near miss that must
// stay an error.
static void known_before() {
    Repo repo("known");
    const std::string quiet = "generated closed", error = "generated closed*";
    const Tree mark{{".gitattributes", {"*_gen.go linguist-generated\n"}}};
    auto renamed = [&](const std::string& top) {
        const std::string code = "package x\n\nvar a = 1\nvar b = 2\nvar c = 3\nvar d = 4\n";
        Tree a = mark, b = mark;
        a["x.go"] = {top + code + "var e = 5\n"};
        b["x_gen.go"] = {top + code + "var e = 6\n"};
        return said(repo.scan(a, b))["x_gen.go"];
    };
    check(renamed("//\n// This file is generated by a tool\n// DO NOT EDIT\n//\n\n") == quiet, "the old header says it is generated");
    check(renamed("/*\n* CODE GENERATED AUTOMATICALLY WITH x\n* THIS FILE MUST NOT BE EDITED BY HAND\n*/\n") == quiet, "the old header in capitals");
    check(renamed("# @generated by x\n") == quiet, "the old header has @generated");
    check(renamed("/*\n\tMIT License\n\tAuthor A\n*/\n\n// GENERATED by x.js - do not edit.\n") == quiet, "a license without stars stands above the old header");
    check(renamed("/*\n\tMIT License\n*/\nvar s = \"generated, do not edit\"\n") == error, "the words are in the code below a license");
    check(renamed("") == error, "no header");
    // A documentation tool writes this into a settings file that people edit from then on.
    check(renamed("# Note that not all possible values are present in this\n# autogenerated file.\n") == error, "a header about the first version of the file");
    check(renamed("# This file is auto-generated from the database.\n") == quiet, "a header about the file itself");
    check(renamed("// Tokens are generated by the server.\n") == error, "a comment that only mentions generated");
    check(renamed("// Do not edit the order below.\n") == error, "a comment that only forbids editing");
    check(renamed("package main\n// This file is generated by a tool. DO NOT EDIT\n") == error, "the words come after code");
    {
        Tree a{{"a.go", {"package x\n\nvar a = 1\n"}}}, b{{"a.go", {"// Code generated by x. DO NOT EDIT.\n\npackage x\n\nvar a = 2\n"}}};
        expect(repo.scan(a, b), {{"a.go", error}}, "the header is new");
    }
    {
        const std::string top = "// This file is generated by x. DO NOT EDIT.\n";
        Tree a{{"a", {top + "1\n"}}, {".gitattributes", {"a -linguist-generated\n"}}}, b{{"a", {top + "2\n"}}, {".gitattributes", {"a linguist-generated\n"}}};
        expect(repo.scan(a, b), {{"a", error}}, "the base branch keeps the file open on purpose");
    }

    // GitHub reads 512,000 bytes. A bundle that gets smaller closes because its old last line counts from then on.
    const std::string sign = "//# sourceMappingURL=a.js.map\n";
    auto shrunk = [&](const std::string& before, const std::string& after) { return said(repo.scan({{"a.js", {before}}}, {{"a.js", {after}}}))["a.js"]; };
    check(shrunk(rows(7000, 80) + sign, rows(3000, 80, 7) + sign) == quiet, "the old source map line came after 512,000 bytes");
    check(shrunk(rows(7000, 80), rows(3000, 80, 7) + sign) == error, "the source map line is new");
    const std::string late = repo.scan({{"a.js", {rows(7000, 80) + sign}}}, {{"a.js", {rows(3000, 80, 7) + sign}}}).items.at(0).proof;
    check(late.ends_with(sign.substr(0, sign.size() - 1) + ", it said so before this change, but after the 512,000 bytes that GitHub reads"), "the reason for it, got " + late);
    check(shrunk(rows(7000, 80) + std::string(900000, 'x') + "\n", rows(3000, 80, 7) + sign) == error, "a long line after 512,000 bytes is no sign");

    const std::string code = "package otel\n\nvar a = 1\nvar b = 2\nvar c = 3\nvar d = 4\n", path = "vendor/example.org/log/otel/log.go";
    const std::string mod = "module example.org/app\n\nrequire example.org/old v1.0.0\n", list = "# example.org/old v1.0.0\n## explicit\nexample.org/old\n";
    const std::string mod2 = mod + "require example.org/log v1.2.0\n", list2 = list + "# example.org/log v1.2.0\n## explicit\nexample.org/log/otel\n";
    auto moved = [&](const Tree& more_before, const Tree& more_after) {
        Tree a{{"log.go", {code + "var e = 5\n"}}, {"go.mod", {mod}}, {"vendor/modules.txt", {list}}};
        Tree b{{path, {code + "var e = 6\n"}}, {"go.mod", {mod2}}, {"vendor/modules.txt", {list2}}};
        for (const auto& [p, f] : more_before) a[p] = f;
        for (const auto& [p, f] : more_after) b[p] = f;
        return said(repo.scan(a, b))[path];
    };
    check(moved({}, {}) == quiet, "moved into a module that go.mod adds");
    check(moved({}, {{"go.mod", {mod}}}) == error, "go.mod does not name the module");
    check(moved({}, {{"vendor/modules.txt", {list}}}) == error, "modules.txt does not name the package");
    check(moved({{"vendor/modules.txt", {list2}}}, {{"vendor/modules.txt", {list2 + "# x v1\nx\n"}}}) == error, "the package was there before");
    check(moved({{"go.mod", {mod2}}}, {{"go.mod", {mod2 + "// x\n"}}}) == error, "the module was there before");
    check(moved({}, {{".gitattributes", {"go.mod linguist-generated\n"}}}) == error, "go.mod is closed as well");
    const std::string package = "example.org/log/otel";
    const auto old_list = [&](const std::string& s) { return moved({{"vendor/modules.txt", {s}}}, {}); };
    check(old_list(package + "\n" + list) == error, "the package was in the first line");
    check(old_list(list2.substr(0, list2.size() - 1)) == error, "the package was in a last line without its end");
    check(old_list(list + package + "\r\n") == error, "the package was in a line that ends in CRLF");
    check(old_list(list + package + "2\n" + package + "\n") == error, "the package came after one that starts like it");
    check(old_list(list + package + "/x\nx/" + package + "\n") == quiet, "only longer names were there");
    const auto new_module = [&](const std::string& entry, const std::string& need) { return moved({}, {{"vendor/modules.txt", {list + entry}}, {"go.mod", {mod + need}}}); };
    check(new_module("# " + package + " v1.0.0\n" + package + "\n", "require " + package + " v1.0.0\n") == quiet, "the module is one package");
    check(new_module("# example.org/log v1.2.0\r\n" + package + "\r\n", "require example.org/log v1.2.0\r\n") == quiet, "lines that end in CRLF");
    check(new_module("# example.org/log v1.0.0\n" + package + "2\n# " + package + " v1.2.0\n" + package + "\n", "require " + package + " v1.2.0\n") == quiet, "a longer name stands before it, in another module");
    check(new_module("# example.org/other v1.2.0\n" + package + "\n", "require example.org/other v1.2.0\n") == error, "the package is not part of the module above it");
    check(new_module(package + "\n", "require example.org/log v1.2.0\n") == error, "no module stands above the package");
    check(new_module("# example.org/log v1.2.0\n" + package + "\n", "// example.org/log is good\n") == error, "go.mod only talks about the module");
    check(moved({{"go.mod", {mod + "// example.org/log is good\n"}}}, {}) == quiet, "the old go.mod only talked about the module");
    {
        Tree a{{"log.go", {code + "var e = 5\n"}}, {"vendor/modules.txt", {list}}}, b{{path, {code + "var e = 6\n"}}, {"go.mod", {mod2}}, {"vendor/modules.txt", {list2}}};
        check(said(repo.scan(a, b))[path] == error, "there was no go.mod before");
        Tree deep_a, deep_b;
        a["go.mod"] = {mod};
        std::string why;
        for (const rsu::Item& i : repo.scan(a, b).items)
            if (i.path == path) why = i.proof;
        check(why.ends_with(", go.mod adds the module example.org/log in this change"), "the reason for it, got " + why);
        for (const auto& [p, f] : a) deep_a["cmd/x/" + p] = f;
        for (const auto& [p, f] : b) deep_b["cmd/x/" + p] = f;
        check(said(repo.scan(deep_a, deep_b))["cmd/x/" + path] == quiet, "a module in a subfolder");
        deep_b["cmd/x/go.mod"] = {mod};
        check(said(repo.scan(deep_a, deep_b))["cmd/x/" + path] == error, "a module in a subfolder that does not name it");
    }
}

// A file is deleted and a rewritten one arrives closed. Not an error, but the
// report puts it on top and names the file that went away.
// The first bytes of real pictures. A zero byte follows in all of them.
static const std::map<std::string, std::string> pictures{
    {"png", "\x89PNG\r\n\x1a\n\0\0\0\rIHDR"s}, {"jpg", "\xFF\xD8\xFF\xE0\0\x10JFIF"s}, {"gif", "GIF89a\x01\0\x01\0"s},
    {"bmp", "BM\x46\0\0\0\0\0"s}, {"ico", "\0\0\1\0\1\0"s}, {"webp", "RIFF\x24\0\0\0WEBPVP8 "s}};

static void rewritten() {
    Repo repo("rewritten");
    const std::string mark = "*.gen.js linguist-generated\n", old = "a\nb\nc\n", fresh = "1\n2\n3\n";
    auto named = [&](const Tree& a, const Tree& b) {
        std::string s;
        const auto r = repo.scan(a, b);
        for (const auto& i : r.items)
            if (i.notice) s += i.path + (i.hidden_here ? " error" : "") + i.proof.substr(i.proof.find(", and") + 5) + ";";
        return s;
    };
    const Tree after{{"web/x.gen.js", {fresh}}, {".gitattributes", {mark}}};
    auto with = [](Tree t, const Tree& more) { t.insert(more.begin(), more.end()); return t; };

    check(named({{"web/config.js", {old}}}, after) == "web/x.gen.js this change removes web/config.js;", "deleted and rewritten");
    check(named({{"web/config.js", {old}}, {".gitattributes", {mark}}}, after) == "web/x.gen.js this change removes web/config.js;", "the mark was there before");
    check(named({{"web/config.js", {old}}}, with(after, {{"web/config.js", {"x.gen.js", "120000"}}})) == "web/x.gen.js this change removes web/config.js;", "the old name becomes a link");
    check(named({{"a.go", {old}}}, {{"b.go", {"// Code generated by x\n\n" + fresh}}}) == "b.go this change removes a.go;", "a header in the new file");
    check(named({{"lib/x.js", {old}}, {"web/long.css", {rows(50, 20)}}, {"web/a.js", {old}}}, after) ==
              "web/x.gen.js this change removes 3 open files. The most similar is lib/x.js;", "the closest name is chosen");
    check(named({{"web/config.js", {old}}}, with(after, {{"web/config.js", {old}}})).empty(), "nothing was deleted");
    check(named({{"web/link", {"config.js", "120000"}}}, after).empty(), "a symbolic link was deleted");
    // The same ending counts most, then the same name, then the same folder, then the number of lines.
    const std::vector<std::string> closest{"web/x.js", "lib/x.js", "web/c.js", "lib/c.js", "web/x.css", "lib/x.css", "web/b.css", "lib/long.css"};
    // Ten words that are the same, on lines that are not, so that git sees no moved file.
    std::string same, again;
    for (const char* w : {"limit", "retries", "server", "port", "attach", "observe", "commit", "resolve", "parent", "detach"}) same += w + " old\n"s, again += "new "s + w + "\n";
    const Tree alike{{"web/x.gen.js", {again}}, {".gitattributes", {mark}}};
    for (size_t i = 0; i + 1 < closest.size(); ++i) {
        Tree before;
        for (size_t k = i; k < closest.size(); ++k) before[closest[k]] = {closest[k] == "lib/long.css" ? same + rows(3, 20) : same};
        check(named(before, alike) == "web/x.gen.js this change removes " + std::to_string(closest.size() - i) + " open files. The most similar is " + closest[i] + ";", closest[i] + " is the closest, got " + named(before, alike));
    }
    check(named({{"lib/a.css", {same}}, {"lib/b.css", {same + rows(3, 20)}}, {"lib/c.css", {same}}}, alike).find("The most similar is lib/b.css;") != std::string::npos, "the one with the most lines");
    check(named({{"web/old.gen.js", {old}}, {".gitattributes", {mark}}}, after).empty(), "the deleted file was closed already");
    check(named({{"old.go", {"// Code generated by x\n\n" + old}}}, after).empty(), "the deleted file had a generated header");
    check(named({{"old.bin", {std::string("\0\1", 2)}}, {"empty", {""}}}, after).empty(), "a binary and an empty file were deleted");
    check(named({{"web/config.js", {old}}}, {{"web/x.js", {fresh}}}).empty(), "the new file is open");

    // Git shows no deleted file when another new file is close enough to be its new name.
    const std::string long_old = rows(40, 40), edited = rows(40, 40, 5);
    const std::string moves = "web/x.gen.js this change moves web/config.js to web/old.js;";
    check(named({{"web/config.js", {long_old}}}, with(after, {{"web/old.js", {long_old}}})) == moves, "the old content moves to another new file");
    check(named({{"web/config.js", {long_old}}}, with(after, {{"web/old.js", {edited}}})) == moves, "the old content moves and is edited");
    check(named({{"web/config.js", {long_old}}, {"x.txt", {old}}}, with(after, {{"web/old.js", {long_old}}})) ==
              "web/x.gen.js this change removes or moves 2 open files. The most similar is web/config.js;", "one file moved and one deleted");
    check(named({{"web/old.gen.js", {long_old}}, {".gitattributes", {mark}}}, with(after, {{"web/old.js", {long_old}}})).empty(), "the moved file was closed already");
    check(named({{"a.go", {"// Code generated by x\n\n" + long_old}}}, with(after, {{"b.txt", {"// Code generated by x\n\n" + long_old}}})).empty(), "the moved file had a generated header");
    check(named({{"a.bin", {"\0"s + long_old}}, {"empty", {""}}}, with(after, {{"b.bin", {"\0"s + long_old}}, {"also_empty", {""}}})).empty(), "a binary and an empty file moved");
    check(named({{"web/config.js", {long_old}}}, {{"web/old.js", {long_old}}, {"web/x.js", {fresh}}}).empty(), "a file moved and the new file is open");

    // A new library has nothing to do with what else went away. The page closes it, and the list has it.
    const std::string library = "!function(){var element,parent,render,update,attach,detach,observe,schedule,commit,resolve;" + std::string(300, ' ') + "}();\n";
    const std::string source = "const limit = 10;\nmodule.exports = { limit, retries: 3, host: \"server\", port: 80, user: null, wait: false, proxy: \"\", socket: 1, agent, region };\n";
    const auto unrelated = repo.scan({{"web/config.js", {source}}}, {{"web/lib.min.js", {library}}});
    check(unrelated.notices().empty() && said(unrelated)["web/lib.min.js"] == "generated closed", "a new library and a removed file");
    check(named({{"web/config.js", {source}}}, {{"lib/x.min.js", {library + source}}}) == "lib/x.min.js this change removes web/config.js;", "a removed file inside a new library");
    check(named({{"web/lib.js", {rows(9, 20) + "yellow orange purple silver bronze copper cobalt nickel carbon helium argon xenon\n"}}, {"src/deep/config.py", {source}}}, {{"web/lib.min.js", {library + source}}}) ==
              "web/lib.min.js this change removes 2 open files. The most similar is src/deep/config.py;", "the removed file with the same words is named, and not the one with the closest name");
    check(named({{"a/x.js", {source}}, {"web/y.js", {source + "z\n"}}, {"web/lib.js", {source}}, {"web/lib.css", {source}}}, {{"web/lib.min.js", {library + source}}}) ==
              "web/lib.min.js this change removes 4 open files. The most similar is web/lib.js;", "the closest name among those with the same words");
    check(named({{"a/lib.css", {source}}, {"web/y.css", {source + "z\nz\n"}}}, {{"web/lib.min.js", {library + source}}}) == "web/lib.min.js this change removes 2 open files. The most similar is a/lib.css;", "the same name before the same folder");
    check(named({{"a/x.js", {source}}, {"web/lib.css", {source + "z\nz\n"}}}, {{"web/lib.min.js", {library + source}}}) == "web/lib.min.js this change removes 2 open files. The most similar is a/x.js;", "the same ending before the same name and folder");
    std::string third = "// Code generated by x. DO NOT EDIT.\nmodule limit retries host server port\n";
    for (int i = 0; i < 30; ++i) third += "var fresh" + std::to_string(i) + "x\n";
    check(named({{"web/config.js", {source}}}, {{"b/x.go", {third}}}) == "b/x.go this change removes web/config.js;", "a third of the words and an ending that no removed file has");
    check(named({{"web/config.js", {source}}}, {{"composer.lock", {library}}}).empty() && named({{"web/config.js", {source}}}, {{"composer.lock", {library + source}}}) == "composer.lock this change removes web/config.js;",
          "a lock file whose format is not known here");

    // A new module often starts with a copy of a lock file that the repository already has.
    const std::string sum = "version = 3\nnot a lock file\n";
    const Tree module{{"a/Cargo.lock", {sum}}, {"a/schema.yaml", {long_old}}}, copied{{"a/Cargo.lock", {sum}}, {"b/Cargo.lock", {sum}}, {"b/schema.yaml", {long_old}}};
    const std::string seen = "b/Cargo.lock this change moves a/schema.yaml to b/schema.yaml;";
    check(named(module, copied).empty(), "a copy of a file that was closed under the same name");
    check(named(module, {{"b/Cargo.lock", {sum}}, {"b/schema.yaml", {long_old}}}).empty(), "the closed file itself moves");
    check(named(module, with({{"b/Cargo.lock", {sum + "\n"}}}, copied)) == seen, "a copy with one more line");
    check(named({{"a/list.txt", {sum}}, {"a/schema.yaml", {long_old}}}, {{"a/list.txt", {sum}}, {"b/Cargo.lock", {sum}}, {"b/schema.yaml", {long_old}}}) == seen, "a copy of an open file");
    check(named(with(module, {{".gitattributes", {"a/Cargo.lock -linguist-generated\n"}}}), with(copied, {{".gitattributes", {"a/Cargo.lock -linguist-generated\n"}}})) == seen,
          "a copy of a file with the same name that was open");
    check(named({{"a/Cargo.lock", {sum}}, {"a/schema.js", {long_old}}, {".gitattributes", {mark}}}, {{".gitattributes", {mark}}, {"a/Cargo.lock", {sum}}, {"b/x.gen.js", {sum}}, {"b/schema.js", {long_old}}}) ==
              "b/x.gen.js this change moves a/schema.js to b/schema.js;", "a copy with another name");

    // The page says nothing about the content of these either.
    const std::string code = "const limit = 10;\nmodule.exports = { limit, retries: 3, host: \"server\", port: 80, user: null, wait: false };\n",
                      changed = rows(5, 60) + "const limit = 99, retries = 3, port = 80;\nmodule.exports = { host: \"server\", port, limit, retries, user: null };\n";
    const std::string icon = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 8 8\"><path d=\"M0 0h8v8z\"/></svg>\n", zero = "\0\n"s;
    const std::string because = " this change removes web/config.js;";
    auto instead = [&](const std::string& path, const std::string& content) { return named({{"web/config.js", {code}}}, {{path, {content}}}); };
    for (const std::string p : {"x.svg", "x.png", "x.jpg", "x.tif", "x.pdf"}) {
        check(instead(p, changed) == p + because, "a program with the name " + p);
        check(instead(p, changed + "//" + zero) == p + because, "a program with a zero byte and the name " + p);
    }
    check(instead("x.js", "1\n//" + zero) == "x.js" + because, "a new binary file with the ending of the removed one");
    check(instead("x.cjs", changed + "//" + zero) == "x.cjs" + because, "a new binary file with the words of the removed one");
    check(instead("x.so", changed + std::string(100, '\0')).empty(), "the same words in a program");
    // A moved file was open also when it is binary now.
    const std::string open = rows(30, 20) + code;
    check(named({{"web/config.js", {open}}}, {{"b/config.js", {open + zero}}, {"x.svg", {changed}}}) == "x.svg this change moves web/config.js to b/config.js;", "the moved file is binary now");
    check(named({{"web/config.js", {open + zero}}}, {{"b/config.js", {open}}, {"x.svg", {changed}}}).empty(), "the moved file was binary");
    // A small file has too few words to look for them in a whole SVG file, where width or path is in every
    // second one. A program can only stand where no element does.
    const std::string few = "limit = 10\nretries = 3\nhost = 'server'\n", more = "limit = 99\nretries = 9\nhost = 'server'\nx = 1\ny = 2\nz = 3\n";
    auto small = [&](const std::string& path, const std::string& content) { return named({{"web/config.js", {few}}}, {{path, {content}}}); };
    check(named({{"icon.css", {"width: 8; height: 8; path: none"}}}, {{"x.svg", {icon}}}).empty(), "a removed file with few words");
    check(small("x.svg", "<!--\n" + more + "/*-->" + icon + "<!--*/-->\n") == "x.svg" + because, "few words in a comment");
    check(small("x.svg", "<svg>\n" + more + "</svg>\n") == "x.svg" + because, "few words between tags");
    check(small("x.svg", "<svg><![CDATA[" + more + "]]></svg>\n") == "x.svg" + because, "few words in a CDATA section");
    check(small("x.svg", "<svg><?php\n" + more + "?></svg>\n") == "x.svg" + because, "few words in an instruction");
    check(small("x.svg", "<!-- <a\n" + more + "> -->" + icon) == "x.svg" + because, "a tag inside a comment is a part of it");
    check(small("x.svg", "<svg limit=\"1\" retries=\"2\" host=\"server\"/>\n").empty(), "few words that are attributes");
    check(named({{"a.js", {"xml version encoding"}}}, {{"x.svg", {"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" + icon}}}).empty(), "the first line of an XML file");
    check(named({{"a.js", {"limit = retries"}}}, {{"x.svg", {"<!-- limit retries -->" + icon}}}).empty(), "a removed file with two words");
    check(small("x.pdf", "%PDF-1.4\n" + more) == "x.pdf" + because, "few words in a PDF file");
    check(small("x.bin", "\0"s + more).empty(), "few words in another binary file");
    check(named({{"Makefile", {code}}}, {{"tool", {"\x7F" "ELF\0\1"s}}}).empty(), "a new program and a removed file, both without an ending");
    check(instead("x.woff", "wOFF\0\1\0\0"s).empty(), "any other new binary file");
    check(instead("x.svg", "<!--\n" + changed + "/*-->" + icon + "<!--*/-->\n") == "x.svg" + because, "a program inside a real SVG file");
    check(instead("x.pdf", "%PDF-1.4\n" + changed) == "x.pdf" + because, "a program below the first line of a PDF file");
    check(instead("x.svg", icon + "limit()\n") == "x.svg" + because, "something below an SVG file");
    for (const std::string start : {"", "\xEF\xBB\xBF", "<?xml version=\"1.0\"?>\n", "<!-- a > b -->\n\n",
                                    "<!DOCTYPE svg PUBLIC \"-//W3C//DTD SVG 1.1//EN\" \"x.dtd\" [\n<!ENTITY a \"b\">\n]>\n"})
        check(instead("x.svg", start + icon).empty(), "a real SVG file that starts with " + start);
    check(instead("x.svg", "<ns0:svg xmlns:ns0=\"http://www.w3.org/2000/svg\"/>").empty(), "a real SVG file with a prefix");
    check(instead("x.svg", "<svgs/>\n") == "x.svg" + because, "another element");
    check(instead("x.pdf", "%PDF-1.4\n1 0 obj\n").empty() && instead("x.pdf", "%PDF-1.4\n1 0 obj\n" + zero).empty(), "a real PDF file");
    const std::string pointer = "version https://git-lfs.github.com/spec/v1\noid sha256:" + std::string(64, 'a') + "\nsize 12345\n";
    check(instead("x.png", pointer).empty() && instead("x.svg", pointer).empty() && instead("x.pdf", pointer).empty(), "a Git LFS pointer");
    check(instead("x.png", pointer + "limit()\n") == "x.png" + because, "something below a Git LFS pointer");
    for (const auto& [e, start] : pictures) check(instead("x." + e, start + zero).empty(), "a real picture, " + e);
    // The page draws these too, or says that it cannot.
    for (const auto& [e, start] : pictures) {
        check(instead("x." + e, start + changed) == "x." + e + because, "a program below the start of a picture, " + e);
        check(instead("x." + e, start + rows(5, 60)).empty() && instead("x." + e, start + changed + std::string(100, '\0')).empty(), "a picture with other text or few of it, " + e);
    }
    const auto inside = repo.scan({{"web/config.js", {code}}}, {{"x.gif", {pictures.at("gif") + changed}}, {"a.gif", {pictures.at("gif") + rows(5, 60)}}, {"y.gif", {pictures.at("gif") + "limit"}}});
    check(inside.unseen_files == 2 && inside.items.size() == 2 && inside.items.back().kind == rsu::Kind::Picture && inside.items.back().old_path.empty() &&
              inside.items.back().proof == "the page draws it as a picture and does not show the text in it, and" + because.substr(0, because.size() - 1), "only the picture with the program is listed");
    check(repo.scan({}, {{"x.gif", {pictures.at("gif") + changed}}}).items.empty(), "nothing was removed, and the page draws the file");
    check(named({{"web/config.js", {code}}, {"x.svg", {icon}}}, {{"x.svg", {changed}}}).empty(), "the file with the name of a picture is not new");
    check(named({{"Cargo.lock", {"a\n"}}, {"b.txt", {"\xE9t\xE9 long text\n"}}, {"c.js", {code}}}, {{"x.svg", {icon}}}).empty(), "a lock file and a file that is not UTF-8 are removed");

    const auto r = repo.scan({{"web/config.js", {old}}}, after);
    const std::string text = rsu::text_report(r, false), page = rsu::markdown_report(r);
    check(r.hidden_here() == 0 && r.notices().size() == 1, "a notice is not an error");
    check(rsu::text_report(repo.scan({{"a", {old}}}, {{"a", {fresh}}}), false).find("\nThe only changed file is open on the page") != std::string::npos, "one open file");
    check(rsu::text_report(repo.scan({}, {{"go.lock", {"\0"s}}}), false).find("\n1 of 1 changed file has something") != std::string::npos, "one closed file");
    check(text.find("\nNOTICE: 1 new file may take the place of a removed or moved one, and the page does not show it\n  web/x.gen.js  +3 -0\n") != std::string::npos &&
              text.find("Closed as generated") == std::string::npos, "the notice in the text report");
    check(page.find("#### New files that may take the place of removed or moved ones: 1\n") != std::string::npos, "the notice in the job summary");
    check(rsu::json_report(r).find("\"error\": false, \"notice\": true") != std::string::npos, "the notice in json");
    check(rsu::annotations(r).rfind("::warning file=web/x.gen.js,line=1,title=", 0) == 0, "the notice is a warning on the file");

    Tree many = after;
    for (int i = 0; i < 30; ++i) many["web/" + std::to_string(i) + ".gen.js"] = {fresh + std::to_string(i) + "\n"};
    const auto m = repo.scan({{"web/config.js", {old}}}, many);
    const std::string notes = rsu::annotations(m);
    check(rsu::text_report(m, false).find("  and 11 more, use --all") != std::string::npos, "20 notices in the text report");
    check(notes.find("::warning") == notes.rfind("::warning") && notes.find("lists 31 such files") != std::string::npos, "one warning for many files");
}

// A lock file or an Xcode workspace that holds what its name says cannot hide the program that went away.
static void lock_files() {
    Repo repo("locks");
    const Tree before{{"web/config.js", {"export const address = 'example.org', retries = 3;\nexport function connect() { return open(address, retries); }\n"}}};
    auto noticed = [&](const std::string& path, const std::string& text, Tree old = {}, const Tree& also = {}) {
        old.insert(before.begin(), before.end());
        Tree now = also;
        now[path] = {text};
        const auto r = repo.scan(old, now);
        check(r.hidden_here() == 0 && said(r).count(path) > 0, path + " is listed and no error");
        return !r.notices().empty();
    };
    const std::string npm = "{\n  \"name\": \"x\",\n  \"lockfileVersion\": 3,\n  \"packages\": {\n    \"node_modules/a\": {\n      \"version\": \"1.0.0\",\n"
                            "      \"integrity\": \"sha512-x/y+z==\",\n      \"dev\": true,\n      \"os\": [\"linux\", \"dar\\u0077in\"]\n    }\n  }\n}\n";
    const std::string pnpm = "lockfileVersion: '9.0'\n\nsettings:\n  autoInstallPeers: true\n\nimporters:\n\n  .:\n    dependencies:\n      '@a/b':\n        specifier: ^1.0.0\n"
                             "        version: 1.0.0(c@2.0.0)\n\npackages:\n\n  '@a/b@1.0.0':\n    resolution: {integrity: sha512-x/y+z==}\n    engines: {node: '>=14'}\n    os: [linux]\n"
                             "    deprecated: Use d (see e)\n\nsnapshots:\n\n  '@a/b@1.0.0(c@2.0.0)':\n    transitivePeerDependencies:\n      - supports-color\n\n  c@2.0.0: {}\n";
    const std::string bun = "{\n  \"lockfileVersion\": 1,\n  \"workspaces\": {\n    \"\": {\n      \"name\": \"x\",\n    },\n  },\n  \"packages\": {\n    \"a\": [\"a@1.0.0\", \"\", {}, \"sha512-x\"],\n  }\n}\n";
    const std::string swift = "{\n  \"pins\" : [\n    {\n      \"identity\" : \"a\",\n      \"state\" : { \"version\" : \"1.0.0\" }\n    }\n  ],\n  \"version\" : 2\n}\n";
    const std::string cargo = "# This file is automatically @generated by Cargo.\n# It is not intended for manual editing.\nversion = 4\n\n[[package]]\nname = \"a\"\nversion = \"1.0.0\"\n"
                              "dependencies = [\n \"b\",\n \"c 2.0.0\",\n]\n\n[metadata]\n";
    const std::string uv = "version = 1\nrequires-python = \">=3.12\"\n\n[[package]]\nname = \"a\"\nsource = { registry = \"https://pypi.org/simple\" }\nsdist = { url = \"https://x\", size = 12 }\n"
                           "wheels = [\n    { url = \"https://y\", hash = \"sha256:0\" },\n]\n\n[package.optional-dependencies]\nz = [\n    { name = \"b\" },\n]\n";
    const std::string xcode = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Workspace\n   version = \"1.0\">\n   <FileRef\n      location = \"group:Runner.xcodeproj\">\n   </FileRef>\n</Workspace>\n";
    const std::string xcode_path = "ios/Runner.xcworkspace/contents.xcworkspacedata";
    for (const auto& [path, text] : {std::pair{"web/package-lock.json"s, npm}, {"pnpm-lock.yaml", pnpm}, {"bun.lock", bun}, {"ios/Package.resolved", swift}, {"Cargo.lock", cargo},
                                     {"py/uv.lock", uv}, {xcode_path, xcode}}) {
        check(!noticed(path, text), "a real " + path + " is no notice");
        check(noticed(path, "const a = 1;\nmodule.exports = a;\n"), "a program called " + path);
        check(noticed(path, text + "a(b);\n"), "a program below a real " + path);
        check(noticed(path, "a(b);\n" + text), "a program above a real " + path);
        check(noticed(path, text, {{"yarn.lock", {"a@1:\n"}}}), path + " comes for an open lock file");
        const auto r = repo.scan(before, {{path, {text}}, {"x.min.js", {std::string(300, 'x') + "\n"}}});
        check(r.notices().size() == 1 && r.notices()[0]->path == "x.min.js", "another closed file next to " + path);
    }
    check(noticed("web/package-lock.json", "{\"lockfileVersion\": 3, \"address\": \"x\"}\n"), "a key that npm does not write");
    check(noticed("web/package-lock.json", "{\"packages\": {}}\n"), "no lockfileVersion");
    check(noticed("web/package-lock.json", "{\"lockfileVersion\": 3, \"lockfileVersion\": 3 \"packages\": {}}\n"), "broken json");
    check(noticed("web/package-lock.json", "{\"lockfileVersion\": 3, \"packages\": {\"export\": \"const address\", \"retries\": \"example\", \"connect\": \"open return\"}}\n"),
          "the words of the removed file are in it");
    // The removed file is in GBK, so its words look different from the same words in UTF-8.
    check(noticed("web/package-lock.json", "{\"lockfileVersion\": 3, \"packages\": {\"a\": \"\xE6\x89\x8B\xE6\x9C\xBA\"}}\n", {{"readme.txt", {"\xCA\xD6\xBB\xFA\n"}}}), "a removed file that is not UTF-8");
    check(noticed("web/package-lock.json", std::string("{\"lockfileVersion\": ") + std::string(100000, '[') + "\n"), "very deep json");
    check(!noticed("web/other.lock.json", npm, {}, {{".gitattributes", {"*.lock.json linguist-generated\n"}}}), "a marked file with another name and no word of the removed one");
    check(noticed("pnpm-lock.yaml", pnpm + "address: x\n"), "a key that pnpm does not write");
    check(!noticed("pnpm-lock.yaml", "---\n" + pnpm + "\n---\n" + pnpm), "two documents in pnpm-lock.yaml");
    check(!noticed("pnpm-lock.yaml", pnpm + "\npatchedDependencies:\n  a b/c: x\n"), "a folder with a space in pnpm-lock.yaml");
    check(noticed("Cargo.lock", cargo + "[address]\nx = 1\n"), "a table that Cargo does not write");
    // pnpm 7 has the packages of a single project at the top, pnpm 8 still has these two lists.
    const std::string pnpm7 = "lockfileVersion: 5.4\n\nneverBuiltDependencies:\n  - c\n\nspecifiers:\n  a: 1.0.0\n\ndependencies:\n  a: 1.0.0\n\noptionalDependencies:\n  b: 1.0.0\n\n"
                              "devDependencies:\n  c: 1.0.0\n\ndependenciesMeta:\n  a:\n    injected: false\n\npublishDirectory: dist\n\npackages:\n\n  /a/1.0.0:\n    resolution: {integrity: sha512-x==}\n"
                              "    deprecated: ";
    check(!noticed("pnpm-lock.yaml", pnpm7 + "Use b\n    dev: false\n"), "a lock file of pnpm 7");
    check(!noticed("pnpm-lock.yaml", "lockfileVersion: '6.0'\n\nonlyBuiltDependencies:\n  - c\n\npackages:\n\n  /a@1.0.0:\n    resolution: {integrity: sha512-x==}\n"), "onlyBuiltDependencies in pnpm-lock.yaml");
    check(!noticed("pnpm-lock.yaml", pnpm7 + "|-\n      Use b.\n\n      (See c; or d)\n    dev: false\n"), "a deprecation message of several lines");
    check(!noticed("pnpm-lock.yaml", pnpm7 + ">-\n      A long message,\n      folded\n"), "a folded deprecation message at the end");
    check(noticed("pnpm-lock.yaml", pnpm7 + "|-\n      Use b.\n    a(b);\n"), "a program below the message");
    check(noticed("pnpm-lock.yaml", pnpm7 + "|-\n      export const address, retries, connect, open\n"), "the words of the removed file are in the message");
    check(noticed("pnpm-lock.yaml", pnpm7 + "Use b\n    script: |-\n      a(b);\n"), "text of several lines where pnpm writes none");
    check(noticed("pnpm-lock.yaml", "lockfileVersion: 5.4\ndeprecated: |-\n  a(b);\n"), "a message outside of the packages");
    // YAML writes a key of more than 1,024 characters with a question mark.
    const std::string long_key = pnpm + "\n  ? '@a/b@1.0.0(" + std::string(1100, 'c') + ")'\n";
    check(!noticed("pnpm-lock.yaml", long_key + "  : dependencies:\n      c: 2.0.0\n    optional: true\n"), "a very long key in pnpm-lock.yaml");
    check(noticed("pnpm-lock.yaml", long_key + "    dependencies:\n      c: 2.0.0\n"), "a very long key without a value");
    check(noticed("pnpm-lock.yaml", long_key), "a very long key at the end");
    check(noticed("pnpm-lock.yaml", pnpm + "\n  ? a(b);\n  : c: 1\n"), "a program as a very long key");
    check(noticed("pnpm-lock.yaml", pnpm + "\n  : c: 1\n"), "a value without a key");
    check(noticed("pnpm-lock.yaml", pnpm + "\n  - "), "an empty list entry at the end of pnpm-lock.yaml");
    // Projects without dependencies.
    const std::string poetry = "# This file is automatically @generated by Poetry 2.4.3 and should not be changed by hand.\npackage = []\n\n[metadata]\nlock-version = \"2.1\"\ncontent-hash = \"0\"\n";
    check(!noticed("poetry.lock", poetry), "poetry.lock without packages");
    check(noticed("poetry.lock", "package = [\"a(b)\"]\n\n[metadata]\nlock-version = \"2.1\"\n"), "a list of text instead of the packages");
    check(noticed("poetry.lock", "package = []\n"), "poetry.lock without the metadata");
    check(!noticed("pdm.lock", "[metadata]\nlock_version = \"2\"\ncontent_hash = \"sha256:0\"\n\n[metadata.files]\n"), "pdm.lock without packages");
    check(!noticed("uv.lock", "version = 1\nrevision = 3\nrequires-python = \">=3.14\"\n"), "uv.lock without packages");
    check(noticed("uv.lock", "version = 1\n"), "uv.lock without the Python version");
    check(noticed("Cargo.lock", "version = 4\n"), "Cargo.lock without packages");
    check(noticed(xcode_path, "<Workspace version = \"1.0\"><script>x</script></Workspace>\n"), "another tag in a workspace");
    check(noticed("web/package-lock.json", npm, {{"old.js", {"var x = 1;\n"}}}, {{".gitattributes", {"web/package-lock.json linguist-generated\n"}}}) == false, "a mark on a real lock file changes nothing");
}

static void first_file() {
    Repo repo("first");
    Tree a, b;
    for (std::string p : {"a.txt", "B/x.txt", "b-c/x.txt", "z.txt"}) b[p] = {rows(1200, 8)};
    int n = 0;
    std::string which;
    for (const auto& i : repo.scan(a, b).items)
        if (i.proof.find("first file on the page") != std::string::npos) ++n, which = i.path;
    check(n == 1 && which == "b-c/x.txt", "the first file on the page is " + which);
}

static void kinds() {
    Repo repo("kinds");
    const std::string c1(40, '1'), c2(40, '2');
    Tree a{{"sub", {c1, "160000"}}, {"link", {"x\n"}}, {"mode.sh", {"x\n"}}, {"pic.png", {pictures.at("png") + "a"}}, {"empty", {"x\n"}}};
    Tree b{{"sub", {c2, "160000"}},
           {"sub2", {c1, "160000"}},
           {"link", {"target", "120000"}},
           {"mode.sh", {"x\n", "100755"}},
           {"new.sh", {"#!/bin/sh\n", "100755"}},
           {"pic.png", {pictures.at("png") + "b"}},
           {"empty", {""}},
           {"none", {""}},
           {"huge.txt", {rows(20001, 8)}},
           {"wide.txt", {std::string(600000, 'x') + "\n"}}};
    expect(repo.scan(a, b),
           {{"sub", "submodule partly shown"},
            {"sub2", "submodule partly shown"},
            {"link", "file-type partly shown"},
            {"new.sh", "executable partly shown"},
            {"huge.txt", "large closed"},
            {"wide.txt", "large may be closed"}},
           "kinds");

    // The page shows such a submodule, whatever .gitmodules asks git to do.
    const File quiet{"[submodule \"sub\"]\n\tpath = sub\n\turl = ./x\n\tignore = all\n"};
    std::ofstream(repo.dir / ".gitmodules") << quiet.content;
    expect(repo.scan({{"sub", {c1, "160000"}}, {".gitmodules", quiet}}, {{"sub", {c2, "160000"}}, {".gitmodules", quiet}}),
           {{"sub", "submodule partly shown"}}, "submodule with ignore = all");
}

// Pull requests #32, #33 and #34: the ending of a name decides whether the page
// prints lines, draws a picture or says "Binary file not shown."
// Each place where a file can stop being what its name says.
static void names_and_contents() {
    const std::string svg = "<svg/>", line = "version https://git-lfs.github.com/spec/v1\n", sum = "sha256:" + std::string(64, 'a') + "\n";
    const std::string pointer = line + "oid " + sum + "size 1\n", gif = "GIF89a\1\0\1\0"s, bmp = "BM\1\1\1\1\0\0"s, icon = "\0\0\1\0"s;
    const std::vector<std::tuple<std::string, std::string, bool>> files{
        {"a.svg", " \t\r\n" + svg + " \t\r\n", true}, {"a.svg", "", false}, {"a.svg", " \n", false}, {"a.svg", svg + "x", false}, {"a.svg", "x" + svg, false},
        {"a.svg", "-svg >", false}, {"a.svg", "<svg>", true}, {"a.svg", "<svg\tx=''>", true}, {"a.svg", "<svg\r\n>", true}, {"a.svg", "<svg\n>", true}, {"a.svg", "<SVG/>", false},
        {"a.svg", "<a:svg/>", true}, {"a.svg", "<svg:a/>", false}, {"a.svg", "<html/>", false}, {"a.svg", "\xEF\xBB\xBF" + svg, true}, {"a.svg", "x\xEF\xBB\xBF" + svg, false},
        {"a.svg", "<!---->" + svg, true}, {"a.svg", "<!--->" + svg, false}, {"a.svg", "<!-- <svg/>", false}, {"a.svg", "<!-- --><!-- -->" + svg, true}, {"a.svg", "<!-- -->", false},
        {"a.svg", "<?x?>" + svg, true}, {"a.svg", "<?x >" + svg, false}, {"a.svg", "<!DOCTYPE svg>" + svg, true}, {"a.svg", "<!DOCTYPE svg>" + svg + "<!--[-->", true},
        {"a.svg", "<!DOCTYPE svg [<!ENTITY a \"b\"> ]>" + svg, true}, {"a.svg", "<!DOCTYPE svg [<!ENTITY a \"b\">" + svg, false}, {"a.svg", "<!ELEMENT svg>" + svg, false},
        {"a.png", "\x89PNG\r\n\x1a\n", true}, {"a.png", "\x89PNG\n\x1a\n", false}, {"a.jpg", "\xFF\xD8\xFF", true}, {"a.jpg", "\xFF\xD8", false},
        {"a.gif", gif, true}, {"a.gif", "GIF87a\1\0\1\0"s, true}, {"a.gif", "GIF88a\1\0\1\0"s, false}, {"a.gif", "GIF89a\1\0\1"s, false}, {"a.gif", "GIF89a\0\0\1\0"s, false},
        {"a.gif", "GIF89a\1\0\0\0"s, false}, {"a.gif", "GIF89a\0\1\0\1"s, true}, {"a.gif", "GIF89a\1\0\0\1"s, true}, {"a.gif", "xGIF89a\1\0\1\0"s, false},
        {"a.bmp", bmp, true}, {"a.bmp", "BM\1\1\1\0\0\1"s, false}, {"a.bmp", "BM = 1; // text", false}, {"a.bmp", "xx\1\1\1\1\0\0"s, false}, {"a.ico", icon, true},
        {"a.ico", "\0\0\2\0"s, true}, {"a.ico", "\0\0\3\0"s, false}, {"a.webp", "RIFF\1\1\1\1WEBP", true}, {"a.webp", "RIFF\1\1\1\1WAVE", false}, {"a.webp", "XXXX\1\1\1\1WEBP", false},
        {"a.png", "\0\0\0 ftypavif"s, true}, {"a.png", "\0\0\0 ftypavis"s, true}, {"a.png", "\0\0\0 ftypheic"s, false}, {"a.png", "\0\0\0\0 ftypavif"s, false},
        {"a.tif", "II*\0"s, true}, {"a.tif", "MM\0*"s, true}, {"a.tif", "II*\0x"s, true}, {"a.tif", "MM\0*x"s, true}, {"a.tiff", "II*\0"s, true}, {"a.tif", "II\0*"s, false}, {"a.tif", gif, true}, {"a.png", "II*\0"s, false},
        {"a.pdf", "%PDF-", true}, {"a.pdf", "%PDF", false}, {"a.pdf", " %PDF-", false}, {"a.js", "", true}, {"a.js", svg, true},
        {"a.png", pointer, true}, {"a.png", line + "ext-0-x " + sum + "oid " + sum + "size 1\n", true}, {"a.png", "oid " + sum + line, false}, {"a.png", line, false}, {"a.png", line + "size 1", true},
        {"a.png", line + "size 1x\n", false}, {"a.png", line + "size \n", false}, {"a.png", line + "oid 0000000abc\n", false}, {"a.png", line + "oid " + sum + "\n", false}, {"a.png", line + "exe-0 " + sum, false},
        {"a.png", line + "size a\n", false}, {"a.png", line + "other 1\n", false}, {"a.png", line + "other sha256:12\n", false}, {"a.png", line + "size 1023456789\n", true},
        {"a.png", "Version" + pointer.substr(7), false}, {"a.png", line + line, false}, {"a.png", "version https://git-lfs.github.com/spec/vx\n" + pointer, false}};
    for (const auto& [name, data, want] : files) check(rsu::fits_name(name, data) == want, name + (want ? " should be real: " : " should not be real: ") + rsu::visible(data));
    check(!rsu::is_pointer("") && !rsu::is_pointer("\n"), "an empty file is no pointer");
    // `git lfs pointer --check` of 3.8 takes these too.
    const std::string rest = "oid " + sum + "size 1\n";
    std::string windows;
    for (char c : pointer) windows += c == '\n' ? "\r\n"s : std::string(1, c);
    for (const std::string& other : {"version https://hawser.github.com/spec/v1\n" + rest, "version http://git-media.io/v/2\n" + rest, windows, pointer.substr(0, pointer.size() - 1)})
        check(rsu::is_pointer(other), "a Git LFS pointer of another kind: " + rsu::visible(other));
    for (const std::string& other : {"version https://hawser.example.com/spec/v1\n" + rest, "version http://git-media.io/v/x\n" + rest, pointer + "x", pointer + "\n", pointer + "\nx y\n", line + "\n" + rest, line + "size 1\r1\n"})
        check(!rsu::is_pointer(other), "no Git LFS pointer: " + rsu::visible(other));

    const std::vector<std::pair<std::string, std::string>> outside{{"a<b c>d</b>e", "a d e "}, {"<!--a<b>--><b/>c", "<!--a<b> c "}, {"<?a b>c?>d", "<?a b>c d "},
        {"<?xml a?>b", " b "}, {"<![CDATA[a<b>c]]>d", "<![CDATA[a<b>c d "}, {"<!DOCTYPE a>b", " b "}, {"a<b", "a "}, {"<!--a", "<!--a "}, {"a<", "a "}, {"<a><b>", " "}};
    for (const auto& [data, want] : outside) {
        std::string got = rsu::outside_tags(data);  // how many spaces stand between two parts does not matter
        got.erase(std::unique(got.begin(), got.end(), [](char x, char y) { return x == ' ' && y == ' '; }), got.end());
        check(got == want, "outside of the tags of " + data + ", got \"" + got + "\"");
    }
    check(rsu::is_mostly_text(std::string(20, 'x') + "\1") && !rsu::is_mostly_text(std::string(19, 'x') + "\1"), "one control character in twenty");
    check(rsu::is_mostly_text("\t\r\n\xC3\xBC x"), "tabs, line ends and other letters are text");
    check(!rsu::is_mostly_text("\x1F") && rsu::is_mostly_text(" "), "the last control character");
}

static void removed_files() {
    const auto taken = [](const std::string& old, const std::string& now, size_t least) {
        rsu::RemovedFiles files;
        files.add("a.js", old);
        return files.words_in(now, least);
    };
    // A word has three letters or more, _ and everything outside of ASCII are letters, and no digit in front.
    check(taken("a_b c_d", "a_b", 1) && !taken("a_b c_d", "a b c d", 1), "an underscore is a letter");
    check(taken("x\xC5\x80y", "x\xC5\x80y", 1), "a letter that ends with the byte 80");
    check(taken("ab cd abc", "abc", 1) && !taken("abc def ghi", "abc", 1), "words with two letters do not count, and one of three is not half");
    check(taken("abc 1de 2fg 3hi", "abc", 1) && !taken("1de 2fg", "1de 2fg", 1) && taken("a1b c2d", "a1b", 1), "words that start with a digit do not count");
    check(taken("abc abc abc def", "abc", 1) && !taken("", "", 1) && !taken("", "", 0), "a word counts one time, and no words are never half");
    check(taken("abc def ghi", "abc def", 3) && !taken("abc def ghi", "abc def ghi", 4), "the least number of words");
    rsu::RemovedFiles two;
    two.add("a.js", "abc def ghi jkl"), two.add("b.js", "mno pqr");
    check(two.words_in("mno") && !two.words_in("abc") && !two.words_in("abc xyz") && two.words_in("def ghi"), "half of one file, not of all together");
    check(!two.words_in("mno pqr", 3) && two.words_in("mno abc def", 3), "a small file next to a larger one");

    // A new closed file against removed ones. Ten words are enough to compare, and a quarter of them have to be the same.
    const auto from = [](const std::vector<std::pair<std::string, std::string>>& old, const std::string& path, const std::string& now) {
        rsu::RemovedFiles files;
        for (const auto& [name, data] : old) files.add(name, data);
        std::string s;
        for (size_t i : files.sources(path, now)) s += std::to_string(i);
        return s;
    };
    const auto words = [](int first, int last) {
        std::string s;
        for (int i = first; i <= last; ++i) s += "word" + std::to_string(i) + "x ";
        return s;
    };
    const std::string twenty = words(1, 20);
    check(from({{"a.js", twenty}}, "b.css", words(16, 60)) == "0" && from({{"a.js", twenty}}, "b.css", words(17, 60)).empty(), "a quarter of the words of the removed file, or one less");
    check(from({{"a.js", words(1, 60)}}, "b.css", words(56, 75)) == "0" && from({{"a.js", words(1, 60)}}, "b.css", words(57, 76)).empty(), "a quarter of the words of the new file, or one less");
    check(from({{"a.js", words(1, 10)}}, "b.js", words(9, 60)).empty() && from({{"a.js", words(1, 9)}}, "b.js", words(20, 60)) == "0" && from({{"a.js", words(1, 9)}}, "b.css", words(7, 60)).empty(),
          "a removed file with ten words, and one with nine");
    check(from({{"a.js", words(1, 60)}}, "b.js", words(70, 79)).empty() && from({{"a.js", words(1, 60)}}, "b.js", words(70, 78)) == "0" && from({{"a.js", words(1, 60)}}, "b.css", words(57, 65)).empty(),
          "a new file with ten words, and one with nine");
    check(from({{"a.js", words(1, 9)}}, "b.css", words(5, 60)) == "0" && from({{"a.js", words(1, 9)}}, "b.css", words(6, 60)).empty(), "half of nine words, or one less");
    check(from({{"a.js", words(1, 60)}}, "b.css", words(1, 2)) == "0" && from({{"a.js", words(1, 60)}}, "b.css", words(1, 1)).empty() && from({{"a.js", words(1, 2)}}, "b.css", words(2, 60)).empty(), "two words, and one");
    std::string backwards = twenty;
    std::reverse(backwards.begin(), backwards.end());
    check(from({{"a.js", twenty}}, "b.css", backwards) == "0" && from({{"a.js", backwards}}, "b.css", twenty) == "0", "words read backwards");
    check(from({{"a.js", twenty}}, "b.css", words(1, 4) + backwards.substr(0, words(17, 20).size()) + " " + words(30, 60)).empty() && from({{"a.js", twenty}}, "b.css", backwards.substr(0, words(16, 20).size()) + " " + words(30, 60)) == "0", "words and backward words are not added up");
    check(from({{"a.js", "\xC3\xBCmit \xE4\xB8\xADtext " + words(1, 8)}}, "b.css", "tim\xC3\xBC txet\xE4\xB8\xAD " + words(30, 60)).empty() &&
              from({{"a.js", "\xC3\xBCmit \xE4\xB8\xADtext limit " + words(1, 7)}}, "b.css", "tim\xC3\xBC txet\xE4\xB8\xAD timil " + words(30, 60)) == "0", "letters with more bytes backwards");
    const std::string common = "const function return import class public static value name module exports require string number undefined null true false default ";
    check(from({{"a.js", common + words(1, 10)}}, "b.css", common + words(20, 60)).empty() && from({{"a.js", common}}, "b.css", common).empty() && from({{"a.js", common}}, "b.js", common) == "0", "words that most programs have");
    check(from({{"a.js", twenty}}, "b.css", "\xFF " + words(30, 60)) == "0" && from({{"a.js", "\xFF " + twenty}, {"b.js", twenty}}, "b.css", words(30, 60)) == "0", "a new and a removed file that are not UTF-8");
    check(from({{"a.js", twenty}, {"b.js", words(30, 60)}, {"c.js", words(5, 24)}}, "b.css", twenty) == "02", "the removed files in their order");
    for (const std::string run : {std::string(60, 'a'), std::string(59, 'Z') + "9", std::string(56, '0') + "+/=="s, std::string(58, 'A') + "-_"})
        check(from({{"a.js", twenty}}, "b.css", run + "\n" + words(30, 36)) == "0" && from({{"a.js", twenty}}, "b.css", run.substr(1) + "\n" + words(30, 36)).empty(), "encoded text such as " + run);
    check(from({{"a.js", twenty}}, "b.css", "x\n" + std::string(60, 'a')) == "0" && from({{"a.js", twenty}}, "b.css", "x\n" + std::string(59, 'a')).empty(), "encoded text that is not at the start");
    check(from({{"a.js", twenty}}, "b.css", std::string(60, 'a') + std::string(60, '\n')) == "0" && from({{"a.js", twenty}}, "b.css", std::string(60, 'a') + std::string(61, '\n')).empty(), "exactly half of the text is encoded, or one less");
    check(from({{"a.js", words(1, 8)}}, "b.css", words(5, 60)) == "0" && from({{"a.js", words(1, 8)}}, "b.css", words(6, 60)).empty(), "four of eight words, and three");
    check(from({{"a.js", twenty}}, "b.css", words(30, 40) + std::string(77, 'a')).empty() && from({{"a.js", twenty}}, "b.css", words(30, 38) + std::string(81, 'a')) == "0", "half of the text is encoded, or less");
    check(from({{"a.js", twenty}}, "b.css", "").empty() && from({{"a.js", ""}}, "b.js", twenty) == "0" && from({}, "b.js", twenty).empty(), "files without words");
    for (const auto& [a, b] : std::vector<std::pair<std::string, std::string>>{{"x/a.js", "b.js"}, {"Makefile", "tool"}, {".env", "tool"}, {"a.b/c", "tool"}, {"a.min.js", "b.js"}, {".a.js", "b.js"}})
        check(from({{a, "x"}}, b, twenty) == "0", a + " has the ending of " + b);
    for (const auto& [a, b] : std::vector<std::pair<std::string, std::string>>{{"a.js", "b.jsx"}, {".js", "b.js"}, {"js", "b.js"}, {"a.js", "js"}, {"a.JS", "b.js"}})
        check(from({{a, "x"}}, b, twenty).empty(), a + " has another ending than " + b);

    const auto lock = [](const std::string& path, const std::string& data) {
        rsu::RemovedFiles files;
        files.add(path, data), files.add("last.js", "abc");
        return files.replaced_by_lock_file("");
    };
    for (const char* p : {"lock", "a/lock", "a/YARN.LOCK", "x-lock.yaml", "go.sum", "a/Package.resolved"}) check(lock(p, "abc"), std::string(p) + " can be a lock file");
    for (const char* p : {"lock/a.js", "summary", "local", "a.sum/b", "resolved"}) check(!lock(p, "abc"), std::string(p) + " is no lock file");
    check(lock("a.txt", "caf\xE9") && !lock("a.txt", "caf\xC3\xA9"), "a removed file that is not UTF-8");
    for (const std::string s : {"\x7F", "\xC2\x80", "\xDF\xBF", "\xE0\xA0\x80", "\xEF\xBF\xBF", "\xF0\x90\x80\x80", "\xF4\x8F\xBF\xBF"}) check(!lock("a.txt", s) && !lock("a.txt", s + "a"), rsu::visible(s) + " is UTF-8");
    for (const std::string s : {"\x80", "\xC1\x80", "\xC2", "\xE1\x80", "\xE1" "a\x80", "\xF1\x80\x80", "\xF5\x80\x80\x80", "\xFF", "\xFF\x80\x80\x80\x80", "\xFF\x80\x80\x80\x80\x80"}) check(lock("a.txt", s) && lock("a.txt", s + "a"), "a removed file with the bytes " + rsu::visible(s));
    for (const char c : "azAZ09"s) check(taken("ab"s + c, "ab"s + c, 1), "a word can end with "s + c);
    for (const char c : "@[`{/:\x7F"s) check(!taken("ab"s + c, "ab"s + c, 1), "a word cannot end with "s + c);
}

// Git says nothing when a .gitattributes file is missing in a damaged repository. The
// report would then call files open that the page closes.
static void missing_marks() {
    Repo repo("missing");
    const std::string gap = "1234567890123456789012345678901234567890", empty = repo.git({"hash-object", "-w", "--stdin"});
    // One marks file in the top folder, one in a, one in a/b next to the changed file, and one in c.
    using Marks = std::array<std::string, 4>;
    const auto commit = [&](const Marks& m, const std::string& text) {
        const auto tree = [&](const std::string& entries) { return repo.git({"mktree", "--missing"}, entries); };
        const auto marks = [](const std::string& id) { return "100644 blob " + id + "\t.gitattributes\n"; };
        const std::string b = tree(marks(m[2]) + "100644 blob " + repo.git({"hash-object", "-w", "--stdin"}, text) + "\tx.js\n");
        const std::string a = tree(marks(m[1]) + "040000 tree " + b + "\tb\n"), c = tree(marks(m[3]));
        return repo.git({"commit-tree", tree(marks(m[0]) + "040000 tree " + a + "\ta\n040000 tree " + c + "\tc\n"), "-m", "x"});
    };
    const rsu::Git git(repo.dir.string());
    const auto said = [&](const Marks& m) -> std::string {
        try {
            return std::to_string(rsu::scan(git, commit(m, "1\n"), commit(m, "2\n")).files);
        } catch (const rsu::CheckError& e) {
            return e.what();
        }
    };
    const std::string stop = "could not read file " + gap;
    check(said({gap, empty, empty, empty}) == stop, "the top .gitattributes file is missing");
    check(said({empty, gap, empty, empty}) == stop, "the one in the first folder is missing");
    check(said({empty, empty, gap, empty}) == stop, "the one next to the file is missing");
    check(said({empty, empty, empty, gap}) == "1", "one that has no changed file below it is missing, got " + said({empty, empty, empty, gap}));
    check(said({empty, empty, empty, empty}) == "1", "all of them can be read");
}

static void drawn_files() {
    Repo repo("drawn");
    const std::string text = "first line\nsecond line\nlast line\n", zero = "a\0b\n"s, drawn = "picture partly shown", binary = "binary closed", error = "*";
    Tree a, b;
    std::map<std::string, std::string> want;
    for (std::string e : {"svg", "png", "jpg", "jpeg", "gif", "bmp", "ico", "tif", "tiff", "webp", "SVG", "PNG"}) b["text." + e] = {text}, want["text." + e] = drawn;
    for (std::string e : {"pdf", "PDF"}) b["text." + e] = {text}, want["text." + e] = binary;
    for (std::string e : {"ai", "avif", "bin", "class", "dds", "docx", "eps", "exe", "gz", "heic", "jar", "mp3", "mp4", "sketch", "so", "svgz", "tga", "ttf", "wasm", "woff", "xlsx",
                          "zip", "psd", "stl", "geojson", "csv", "ipynb", "md", "mmd"})
        b["text." + e] = {text};
    for (const auto& [e, start] : pictures) b["real." + e] = {start + zero};
    for (std::string e : {"psd", "tif", "pdf"}) b["real." + e] = {zero}, want["real." + e] = binary;
    // A mark or a generated name changes nothing for a picture, and a long one is drawn as well.
    b["Cargo.lock.svg"] = b["marked.svg"] = b["marked.txt"] = {text};
    b["marked.png"] = {pictures.at("png") + zero};
    b["long.svg"] = {rows(500, 8)};
    a["changed.svg"] = {text}, b["changed.svg"] = {text + "x\n"};
    a["marked_now.svg"] = {text}, b["marked_now.svg"] = {text + "x\n"};
    b[".gitattributes"] = {"marked* linguist-generated\n"};
    for (const char* p : {"Cargo.lock.svg", "marked.svg", "long.svg", "changed.svg", "marked_now.svg"}) want[p] = drawn;
    want["marked.txt"] = "generated closed";
    a["zero.txt"] = {rows(30, 20)}, b["zero.txt"] = {rows(29, 20) + zero}, want["zero.txt"] = binary + error;
    a["utf16.txt"] = {"one\n"}, b["utf16.txt"] = {"\xFF\xFEo\0n\0e\0\n\0"s}, want["utf16.txt"] = binary + error;
    a["late.txt"] = {rows(385, 21)}, b["late.txt"] = {rows(385, 21) + zero};
    a["cr.txt"] = {"one\n"}, b["cr.txt"] = {"one\rtwo\r"}, want["cr.txt"] = "characters partly shown";
    a["empty.txt"] = {""}, b["empty.txt"] = {zero}, want["empty.txt"] = binary;
    a["was.bin"] = {zero}, b["was.bin"] = {zero + "x"}, want["was.bin"] = binary;
    a["back.txt"] = {zero}, b["back.txt"] = {text}, want["back.txt"] = binary;
    a["package-lock.json"] = {"1\n"}, b["package-lock.json"] = {zero}, want["package-lock.json"] = binary;
    a["header.h"] = {"// Generated by x, do not edit.\n"}, b["header.h"] = {zero}, want["header.h"] = binary;
    // The page prints the pointer, and the file itself is usually binary.
    a["pointer.zip"] = {"version https://git-lfs.github.com/spec/v1\noid sha256:" + std::string(64, '0') + "\nsize 1\n"}, b["pointer.zip"] = {zero}, want["pointer.zip"] = binary;
    a["no_lines"] = {""};
    const auto r = repo.scan(a, b);
    expect(r, want, "drawn files");
    for (const auto& i : r.items)
        if (i.path == "text.pdf") check(i.proof == "text with the name of a PDF file, the page shows no content", "the reason for a PDF file, got " + i.proof);
        else if (i.path == "zero.txt") check(i.proof == "binary file, the page shows no content, and that was not so before this change", "the reason for a zero byte, got " + i.proof);

    const std::string code = rows(30, 20), edited = rows(30, 20, 10);
    expect(repo.scan({{"config.js", {code}}}, {{"config.svg", {edited}}}), {{"config.svg", drawn + error}}, "moved to the name of a picture");
    expect(repo.scan({{"config.js", {code}}}, {{"config.pdf", {edited}}}), {{"config.pdf", binary + error}}, "moved to the name of a PDF file");
    expect(repo.scan({{"a.svg", {code}}}, {{"b.png", {edited}}}), {{"b.png", drawn}}, "a picture moves");
    expect(repo.scan({{"config.js", {code}}}, {{"config.svg", {edited}}, {".gitattributes", {"*.svg linguist-generated\n"}}}), {{"config.svg", drawn + error}}, "a mark on a moved picture");
    // The old content was a picture already, and a changed picture is no error.
    const std::string svg = "<?xml version=\"1.0\"?>\n<!-- made by hand -->\n<svg xmlns=\"http://www.w3.org/2000/svg\">\n" + rows(30, 20) + "</svg>\n";
    expect(repo.scan({{"a.svg.in", {svg}}}, {{"a.svg", {svg + "<!-- -->\n"}}}), {{"a.svg", drawn}}, "a template of a picture moves");
    expect(repo.scan({{"a.xml", {"%PDF-1.4\n" + code}}}, {{"a.pdf", {"%PDF-1.4\n" + edited}}}), {{"a.pdf", binary}}, "a PDF file gets its name");

    // Pull request #38: the page draws none of the first seven, and has no button for their lines.
    const std::string script = "module.exports = { limit: 10 };\n// \0\n"s, wide = "\xFF\xFE<\0s\0v\0g\0/\0>\0"s;
    expect(repo.scan({{"was.svg", {svg}}, {"was.png", {text}}},
                     {{"was.svg", {svg + "<!-- \0 -->\n"s}}, {"was.png", {script}}, {"script.png", {script}}, {"script.gif", {script}}, {"script.svg", {script}},
                      {"wide.svg", {wide}}, {"named.svg", {pictures.at("png")}}, {"png.jpg", {pictures.at("png")}}, {"avif.png", {"\0\0\0 ftypavif\0\0\0\0"s}}}),
           {{"was.svg", binary}, {"was.png", binary}, {"script.png", binary}, {"script.gif", binary}, {"script.svg", binary}, {"wide.svg", binary}, {"named.svg", binary}},
           "binary files with the name of a picture");

    expect(repo.scan({{"a.svg", {code}}}, {{"a.lock", {edited}}, {".gitattributes", {"*.lock linguist-generated\n"}}}), {{"a.lock", "generated closed"}}, "a picture was not open");
    // Three files with the same content, and only the page of one of them was open.
    expect(repo.scan({{"a.png", {code}}, {"a.pdf", {code}}, {"b.js", {code}}}, {{"a.png", {code + zero}}, {"a.pdf", {code + zero}}, {"b.js", {code + zero}}}),
           {{"a.png", binary}, {"a.pdf", binary}, {"b.js", binary + error}}, "the same text under three names");
    const auto icons = repo.scan({{"a.svg", {text}}, {"b.pdf", {text}}}, {{"x.min.js", {std::string(300, 'x') + "\n"}}});
    check(icons.notices().empty(), "a removed picture was no open file");
}

// Settings of this machine do not change what GitHub shows.
static void own_settings() {
    Repo repo("settings");
    const Tree mark{{".gitattributes", {"*.gen linguist-generated\n"}}};
    Tree a = mark, b = mark;
    for (std::string p : {"a", "b", "c"}) {
        a[p + ".txt"] = {p + rows(30, 20)};
        b[p + ".gen"] = {p + rows(30, 20) + "1\n"};
    }
    const std::map<std::string, std::string> moved{{"a.gen", "generated closed*"}, {"b.gen", "generated closed*"}, {"c.gen", "generated closed*"}};
    auto user_sets = [](const std::string& key, const std::string& value) {
        set_env("GIT_CONFIG_KEY_0", key), set_env("GIT_CONFIG_VALUE_0", value), set_env("GIT_CONFIG_COUNT", "1");
    };
    user_sets("diff.renameLimit", "1");
    expect(repo.scan(a, b), moved, "diff.renameLimit");
    // Git stops looking for moved files when there are more of them than the limit.
    Tree before, after = mark;
    std::map<std::string, std::string> all;
    for (int i = 100; i < 250; ++i) {
        const std::string n = std::to_string(i), text = n + std::string(60, char('a' + i % 26)) + "\n" + n + "\n" + n + "\n";
        before[n + ".txt"] = {text}, after[n + ".gen"] = {text + "1\n"}, all[n + ".gen"] = "generated closed*";
    }
    expect(repo.scan(before, after), all, "150 moved files");
    user_sets("core.bigFileThreshold", "100");
    expect(repo.scan({{"a.gen", {rows(30, 20)}}}, {{"a.gen", {rows(30, 20, 6)}}, {".gitattributes", mark.at(".gitattributes")}}), {{"a.gen", "generated closed*"}},
           "core.bigFileThreshold");
    // An attributes file of the user, one in the folder, and empty lines without the space in front.
    std::ofstream(repo.dir / "mine", std::ios::binary) << "*.txt -diff\n*.js linguist-generated\n";
    user_sets("core.attributesFile", (repo.dir / "mine").generic_string());
    expect(repo.scan({{"a.txt", {"1\n"}}, {"a.js", {"1\n"}}}, {{"a.txt", {"2\n"}}, {"a.js", {"2\n"}}}), {}, "core.attributesFile");
    user_sets("diff.suppressBlankEmpty", "true");
    std::ofstream(repo.dir / ".gitattributes", std::ios::binary) << "*.txt -diff\n";
    const std::string old = repo.commit({{"a.txt", {"\n1\n"}}});
    const auto own = rsu::Git(repo.dir.string()).changes(old, repo.commit({{"a.txt", {"\n2\n"}}}));
    check(own.size() == 1 && own[0].lines == 4 && own[0].bytes == 24 && !own[0].binary, "diff.suppressBlankEmpty, and -diff in a file of the folder");
    fs::remove(repo.dir / ".gitattributes");
    // Every diff uses the driver called "default" when its file has no other one.
    user_sets("diff.default.binary", "true");
    expect(repo.scan({{"a.txt", {"1\n"}}}, {{"a.txt", {"2\n"}}}), {}, "diff.default.binary");
    // The same lines at another place in the file, and the context is a line shorter.
    user_sets("diff.indentHeuristic", "false");
    const std::string four = "    call();\n    call();\n  a longer line of text\n/* a */\n";
    const auto slid = rsu::Git(repo.dir.string()).changes(repo.commit({{"a.c", {four}}}), repo.commit({{"a.c", {four + four}}}));
    check(slid.size() == 1 && slid[0].lines == 9 && slid[0].added == 4, "diff.indentHeuristic");
    for (const std::string key : {"diff.default.xfuncname", "diff.default.funcname"}) {
        user_sets(key, "^zzz");
        std::string why;
        try {
            rsu::Git(repo.dir.string());
        } catch (const rsu::CheckError& e) {
            why = e.what();
        }
        check(why == "the settings of git have diff.default.funcname or diff.default.xfuncname, remove it first", key + ", got " + why);
    }
    set_env("GIT_CONFIG_COUNT", "0");
}

// Diffs seen open or closed on github.com while they were loaded together with
// another file: files in the pull request, diff lines, diff bytes, closed.
static void size_limits() {
    struct Seen { size_t files; long lines, bytes; bool closed; };
    const Seen seen[] = {
        {3, 458, 14040, false}, {3, 759, 21885, false}, {3, 1027, 47849, true}, {3, 2831, 128927, true},
        {4, 671, 21840, false}, {4, 749, 25190, false}, {4, 751, 9018, true}, {4, 101, 30000, false},
        {4, 201, 30100, true}, {4, 868, 28236, true}, {5, 531, 16259, false}, {5, 521, 21303, false},
        {5, 461, 20383, false}, {5, 633, 33667, true}, {5, 1049, 36988, true}, {6, 404, 16360, false},
        {6, 620, 28498, true}, {6, 858, 44721, true}, {7, 422, 15238, false}, {7, 441, 21025, true},
        {7, 529, 15222, true}, {8, 101, 16000, false}, {8, 101, 16500, true}, {8, 636, 18925, true},
        {12, 486, 16869, true}, {15, 400, 8796, false}, {15, 401, 8824, true}, {30, 6, 16016, true},
        {30, 201, 15018, false}, {41, 447, 9708, true}};
    for (const Seen& s : seen)
        check(rsu::too_large(s.lines, s.bytes, s.files) == s.closed,
              std::to_string(s.lines) + " lines, " + std::to_string(s.bytes) + " bytes, " + std::to_string(s.files) + " files");
    check(!rsu::too_large(3383, 157831, 2) && !rsu::too_large(20000, 180000, 1), "two files are loaded one by one");
    check(rsu::too_large(20001, 180000, 1), "over 20,000 lines is always closed");
    check(!rsu::too_large(1000, 0, 3) && rsu::too_large(1001, 0, 3) && !rsu::too_large(0, 17142, 7) && rsu::too_large(0, 17143, 7), "3,000 lines and 120,000 bytes for all files together");
}

static void links() {
    Repo repo("links");
    Tree a{{"to_link", {rows(500, 20)}}, {"short", {"../short", "120000"}}, {"long", {"../long", "120000"}}, {"x", {"1\n"}}};
    Tree b{{"to_link", {"target", "120000"}}, {"short", {rows(399, 20)}}, {"long", {rows(400, 20)}}, {"x", {"2\n"}}};
    // Four files, so the limit is 750 lines and none of them is over it.
    const std::string kind = "file-type partly shown";
    expect(repo.scan(a, b), {{"to_link", kind}, {"short", kind}, {"long", kind}}, "links");
    for (int i = 0; i < 6; ++i) b["more" + std::to_string(i)] = {"1\n"};
    auto r = repo.scan(a, b);
    expect(r, {{"to_link", kind}, {"short", kind}, {"long", kind + ", large may be closed"}}, "links in a longer list");
    check(rsu::text_report(r, true).find("to_link  +1 -500") != std::string::npos, "the lines a link replaced are counted");
}

// Changes that the page shows, but not all of what they are. Public pull requests and #44 showed what it leaves out.
static void half_shown() {
    Repo repo("half");
    const auto proofs = [&](const Tree& a, const Tree& b) {
        std::string s;
        for (const rsu::Item& i : repo.scan(a, b).items) s += i.path + " " + name(i.kind) + " " + name(i.shown) + ": " + i.proof + "\n";
        return s;
    };
    const auto same = [&](const Tree& a, const Tree& b, const std::string& want, const std::string& title) {
        const std::string got = proofs(a, b);
        check(got == want, title + " should be\n" + want + "got\n" + got);
    };
    const std::string script = rows(30, 20), edited = script + "x\n", c1(40, '1'), c2(40, '2');
    const auto mode = [](const std::string& path, const std::string& from, const std::string& to) { return path + " executable partly shown: moved file that " + (to == "100755" ? "became" : "is no longer") + " executable (mode " + to + ", it was " + from + "), the page does not say so\n"; };

    // "File renamed without changes."
    same({{"a.sh", {script}}}, {{"b.sh", {script, "100755"}}}, mode("b.sh", "100644", "100755"), "a moved file that can be run now");
    same({{"a.sh", {script}}}, {{"b.sh", {edited, "100755"}}}, mode("b.sh", "100644", "100755"), "a moved and edited file that can be run now");
    same({{"a.sh", {script, "100755"}}}, {{"b.sh", {script}}}, mode("b.sh", "100755", "100644"), "a moved file that can no longer be run");
    same({{"a.sh", {script, "100755"}}}, {{"b.sh", {edited, "100755"}}}, "", "a moved file with its old mode");
    same({{"a.sh", {script}}}, {{"b.sh", {edited}}}, "", "a moved file that is no program");
    same({{"a.sh", {script}}}, {{"a.sh", {edited, "100755"}}}, "", "the page shows a new mode when the name stays");
    same({{"a.sh", {script}}}, {{"b.sh", {script, "120000"}}}, "a.sh deleted closed: the page says the file was deleted and keeps its content closed\nb.sh symlink partly shown: new symbolic link, only an icon in the file tree says so\n", "a link takes the content of a file");

    // The name of the file it points to looks like a text file with one line.
    same({{"a", {"x", "120000"}}, {"c", {"x", "120000"}}, {"d", {"x", "120000"}}, {"f", {"1\n"}}}, {{"a", {"y", "120000"}}, {"b", {"../../x", "120000"}}, {"c", {"x", "120000"}}, {"e", {"x", "120000"}}, {"f", {"2\n"}}},
         "a symlink partly shown: symbolic link with a new target, only an icon in the file tree says that it is one\nb symlink partly shown: new symbolic link, only an icon in the file tree says so\n", "links");

    // Three lines about a file that is somewhere else.
    const auto pointer = [](char id, const std::string& more = "") { return "version https://git-lfs.github.com/spec/v1\n" + more + "oid sha256:" + std::string(64, id) + "\nsize 5\n"; };
    const std::string lfs = " lfs partly shown: Git LFS pointer, the page shows it and not the content of the file\n";
    std::string longest;
    for (int i = 0; i < 9; ++i) longest += "ext-" + std::to_string(i) + "-x sha256:" + std::string(64, 'b') + "\n";
    same({{"a.bin", {pointer('1')}}, {"b.js", {script}}, {"d.bin", {pointer('1')}}, {"e.bin", {pointer('1')}}, {"f.bin", {pointer('1')}}},
         {{"a.bin", {pointer('2')}}, {"b.js", {pointer('3')}}, {"c.bin", {pointer('4', longest)}}, {"d.bin", {script}}, {"f.bin", {pointer('1') + "x\n"}}, {"g.bin", {pointer('1')}}},
         "a.bin" + lfs + "b.js" + lfs + "c.bin" + lfs, "Git LFS pointers, one for a file that was text before");
    same({}, {{"a.bin", {pointer('1', longest + "ext-9-x sha256:" + std::string(64, 'b') + "\n")}}}, "a.bin" + lfs, "a pointer with all ten extensions");
    const auto sized = [&](size_t size) { return pointer('1', "ext-0-" + std::string(size - pointer('1').size() - 79, 'x') + " sha256:" + std::string(64, 'b') + "\n"); };
    check(sized(1023).size() == 1023 && sized(1024).size() == 1024, "the sizes of the next pointers");
    same({}, {{"a.bin", {sized(1023)}}, {"b.bin", {sized(1024)}}}, "a.bin" + lfs, "Git LFS takes no pointer of 1,024 bytes");
    same({}, {{"a.png", {pointer('1')}}, {"b.pdf", {pointer('1')}}, {"c.sh", {pointer('1'), "100755"}}, {"d.lock", {pointer('1')}}, {".gitattributes", {"d.lock linguist-generated\n"}}},
         "a.png picture partly shown: the page draws it as a picture, its lines come after a click\n"
         "b.pdf binary closed: text with the name of a PDF file, the page shows no content\n"
         "c.sh executable partly shown: new file that is executable (mode 100755), the page does not say so\nc.sh" + lfs +
             "d.lock" + lfs + "d.lock generated closed: linguist-generated is set for it in .gitattributes\n", "pointers that have something else as well");

    // For a submodule under a new name the page says "updated from 0000000".
    same({{"a", {c1, "160000"}}}, {{"b", {c1, "160000"}}}, "b submodule partly shown: moved here and still at 1111111111, the page says that it was updated\n", "a submodule with a new name");
    same({{"a", {c1, "160000"}}}, {{"a", {c2, "160000"}}}, "a submodule partly shown: moved from 1111111111 to 2222222222, the page does not show the changed lines\n", "a submodule at another commit");
}

// UTF-8 for a list of characters.
static std::string text_of(const std::vector<unsigned>& characters) {
    std::string s;
    for (const unsigned u : characters) {
        if (u < 0x80) { s += char(u); continue; }
        const int more = u < 0x800 ? 1 : u < 0x10000 ? 2 : 3;
        s += char((more == 1 ? 0xC0 : more == 2 ? 0xE0 : 0xF0) | u >> 6 * more);
        for (int k = more - 1; k >= 0; --k) s += char(0x80 | (u >> 6 * k & 0x3F));
    }
    return s;
}

// Characters that leave no trace on the page, and those that an emoji or a script needs.
static void characters() {
    using Text = std::vector<unsigned>;
    const auto found = [](const std::string& line, bool first = false) {
        std::string s;
        for (const auto& [at, u] : rsu::not_shown(line, first)) s += (s.empty() ? "" : " ") + std::to_string(at) + ":" + rsu::code_point(u);
        return s;
    };
    const auto print = [](const Text& t) {
        std::string s;
        for (const unsigned u : t) s += (s.empty() ? "" : " ") + rsu::code_point(u);
        return s;
    };
    // Every character of #46 between two letters. The page has a sign for the ones in the second list.
    const std::vector<std::pair<unsigned, unsigned>> none{{0x0D, 0x0D}, {0x1D, 0x1D}, {0xAD, 0xAD}, {0x34F, 0x34F}, {0x61C, 0x61C}, {0x115F, 0x1160}, {0x17B4, 0x17B5}, {0x180B, 0x180F}, {0x200B, 0x200F}, {0x2028, 0x2029},
                                                          {0x2060, 0x2065}, {0x206A, 0x206F}, {0x3164, 0x3164}, {0xFE00, 0xFE0F}, {0xFEFF, 0xFEFF}, {0xFFA0, 0xFFA0}, {0xFFF0, 0xFFF8}, {0x1D173, 0x1D17A}, {0xE0000, 0xE0000},
                                                          {0xE0002, 0xE007E}, {0xE0080, 0xE0FFF}};
    std::set<unsigned> all;
    for (const auto& [from, to] : none)
        for (unsigned u = from; u <= to; ++u) all.insert(u);
    std::string wrong;
    for (unsigned u = 1; u <= 0xE1100; u += u == 0xD7FF ? 0x801 : 1)
        if (found(text_of({'a', u, 'b'})) != (all.count(u) ? "1:" + rsu::code_point(u) : "")) wrong += " " + rsu::code_point(u);
    check(wrong.empty(), "characters between two letters, wrong:" + wrong.substr(0, 300));

    for (const Text& t : std::vector<Text>{
             {}, {'a'}, {'#', ' ', 0xC, 0xC},
             {0x2764, 0xFE0F}, {0x2764, 0xFE0E, 'a'}, {0xA9, 0xFE0F}, {0xAE, 0xFE0F}, {'1', 0xFE0F, 0x20E3}, {'#', 0xFE0F, 0x20E3}, {'*', 0xFE0F, 0x20E3}, {'0', 0xFE0F, 0x20E3}, {'9', 0xFE0F, 0x20E3},
             {0x2229, 0xFE00}, {0x1000, 0xFE00}, {0x845B, 0xFE00}, {0x845B, 0xE0100}, {0x3400, 0xE01EF}, {0x9FFF, 0xE0100}, {0xF900, 0xE0100}, {0xFAFF, 0xE0100}, {0x20000, 0xE0100}, {0x3FFFF, 0xE0100},
             {0x1F468, 0x200D, 0x1F469}, {0x1F3F3, 0xFE0F, 0x200D, 0x1F308}, {0x2764, 0xFE0F, 0x200D, 0x1F525}, {0x1F469, 0x1F3FD, 0x200D, 0x2695, 0xFE0F}, {0x1F000, 0x200D, 0x2190}, {0x2BFF, 0x200D, 0x1FAFF},
             {0x1F3F4, 0xE0067, 0xE0062, 0xE0065, 0xE006E, 0xE0067, 0xE007F}, {0x1F3F4, 0xE0075, 0xE0073, 0xE0063, 0xE0061, 0xE007F, 'a'}, {0x1F3F4, 0xE0030, 0xE0039, 0xE0061, 0xE007A, 0xE0061, 0xE0061, 0xE007F}, {0x1F3F4, 0xE0061, 0xE007F},
             {0x6CC, 0x200C, 0x62E}, {'P', 0x200C, 0x647}, {0x647, 0x200D}, {0x200D, 0x647}, {0x915, 0x94D, 0x200D, 0x937}, {0x915, 0x94D, 0x200C}, {0x590, 0x200C}, {0x109F, 0x200C}, {0x1700, 0x200D}, {0x1CFF, 0x200D},
             {0xA800, 0x200C}, {0xABFF, 0x200C}, {0xFB1D, 0x200C}, {0xFDFF, 0x200C}, {0xFE70, 0x200C}, {0xFEFC, 0x200C}, {0x10800, 0x200C}, {0x11FFF, 0x200C}, {0x1E800, 0x200C}, {0x1EFFF, 0x200C},
             {0xE01, 0x200B, 0xE02}, {0x1780, 0x200B, '('}, {'1', 0x200B, 0x17FF}, {0xE00, 0x200B}, {0x109F, 0x200B}, {0x1950, 0x200B}, {0x1AAF, 0x200B}, {0xA9E0, 0x200B}, {0xAADF, 0x200B},
             {0x200F, '(', 'a', ')', 0x200E, 0x5D0}, {0x61C, '1', 0x627}, {0x200E, 0x590}, {0x200E, 0x8FF}, {0x200E, 0xFB1D}, {0x200E, 0xFDFF}, {0x200E, 0xFE70}, {0x200E, 0xFEFC}, {0x200E, 0x10800}, {0x200E, 0x10FFF}, {0x200E, 0x1E800}, {0x200E, 0x1EFFF},
             {0x115F, 0x1161}, {0x115F, 0x11A7}, {0x1100, 0x1160}, {0x115E, 0x1160}, {0x1780, 0x17B4}, {0x17B3, 0x17B5}, {0x1820, 0x180B}, {0x18AF, 0x180E, 'a'}, {0x1820, 0x180F}})
        check(found(text_of(t)).empty(), "needed here: " + print(t) + ", got " + found(text_of(t)));

    // The same characters one step away from what they are for.
    for (const auto& [t, want] : std::vector<std::pair<Text, std::string>>{
             {{'/', '/', ' ', 'a', '\r', 'b', '\r'}, "4:U+000D"}, {{'\r', 'a'}, "0:U+000D"},
             {{0xFE0F}, "0:U+FE0F"}, {{'"', 0xFE0F, 0xFE00, '"'}, "1:U+FE0F 4:U+FE00"}, {{0x2764, 0xFE0F, 0xFE0F}, "6:U+FE0F"}, {{'1', 0xFE0F}, "1:U+FE0F"}, {{'x', 0xFE0F, 0x20E3}, "1:U+FE0F"}, {{0xFE0F, 0x20E3}, "0:U+FE0F"}, {{0x80, 0xFE0F, 0x20E3}, "2:U+FE0F"}, {{0x123, 0xFE0F, 0x20E3}, "2:U+FE0F"}, {{0x202E, 0xFE0F}, "3:U+FE0F"}, {{'a', 0x200C, 0xFE00}, "1:U+200C 4:U+FE00"}, {{'1', 0xFE0E, 0x20E3}, "1:U+FE0E"}, {{0xAA, 0xFE0F}, "2:U+FE0F"},
             {{0xE9, 0xFE00}, "2:U+FE00"}, {{0xFFF, 0xFE00}, "3:U+FE00"}, {{0x200B, 0xFE0F}, "0:U+200B 3:U+FE0F"}, {{0x2764, 0xE0100}, "3:U+E0100"}, {{0x845B, 0xE0100, 0xE0101}, "7:U+E0101"}, {{0x845B, 0xE01F0}, "3:U+E01F0"}, {{0x845B, 0xE00FF}, "3:U+E00FF"},
             {{0x33FF, 0xE0100}, "3:U+E0100"}, {{0xA000, 0xE0100}, "3:U+E0100"}, {{0xF8FF, 0xE0100}, "3:U+E0100"}, {{0xFB00, 0xE0100}, "3:U+E0100"}, {{0x1FFFF, 0xE0100}, "4:U+E0100"}, {{0x40000, 0xE0100}, "4:U+E0100"},
             {{0x1F468, 0x200D}, "4:U+200D"}, {{0x200D, 0x1F468}, "0:U+200D"}, {{0x1F468, 0x200D, 'a'}, "4:U+200D"}, {{0x1F468, 0x200C, 0x1F469}, "4:U+200C"}, {{0x1F468, 0x200D, 0x200D, 0x1F468}, "4:U+200D 7:U+200D"}, {{0x4E00, 0x200D, 0x4E01}, "3:U+200D"},
             {{0x218F, 0x200D, 0x2190}, "3:U+200D"}, {{0x2C00, 0x200D, 0x2190}, "3:U+200D"}, {{0x2190, 0x200D, 0x1FB00}, "3:U+200D"}, {{0x2190, 0x200D, 0x218F}, "3:U+200D"},
             {{0x6CC, 0x200C, 0x200C, 0x62E}, "5:U+200C"}, {{0x6CC, 0x200C, 0x200C, 'a'}, "5:U+200C"}, {{0x58F, 0x200C}, "2:U+200C"}, {{0x10A0, 0x200C}, "3:U+200C"}, {{0x16FF, 0x200D}, "3:U+200D"}, {{0x1D00, 0x200D}, "3:U+200D"}, {{0xA7FF, 0x200C}, "3:U+200C"},
             {{0xAC00, 0x200C}, "3:U+200C"}, {{0xFB1C, 0x200C}, "3:U+200C"}, {{0xFE6F, 0x200C}, "3:U+200C"}, {{0xFEFD, 0x200C}, "3:U+200C"}, {{0x107FF, 0x200C}, "4:U+200C"}, {{0x12000, 0x200C}, "4:U+200C"}, {{0x1E7FF, 0x200C}, "4:U+200C"}, {{0x1F000, 0x200C}, "4:U+200C"},
             {{0xE01, 0x200B, 0x200B, 0xE02}, "6:U+200B"}, {{0x627, 0x200B, 0x628}, "2:U+200B"}, {{0x4E00, 0x200B, 0x4E01}, "3:U+200B"}, {{0xDFF, 0x200B}, "3:U+200B"}, {{0x10A0, 0x200B}, "3:U+200B"}, {{0x177F, 0x200B}, "3:U+200B"}, {{0x1800, 0x200B}, "3:U+200B"},
             {{0x194F, 0x200B}, "3:U+200B"}, {{0x1AB0, 0x200B}, "3:U+200B"}, {{0xA9DF, 0x200B}, "3:U+200B"}, {{0xAAE0, 0x200B}, "3:U+200B"},
             {{0x200F, 0x200F, 0x5D0}, "3:U+200F"}, {{0x58F, 0x200E}, "2:U+200E"}, {{0x900, 0x200E}, "3:U+200E"}, {{0xFB1C, 0x200E}, "3:U+200E"}, {{0xFE6F, 0x200E}, "3:U+200E"}, {{0xFEFD, 0x200E}, "3:U+200E"}, {{0x107FF, 0x200E}, "4:U+200E"},
             {{0x11000, 0x200E}, "4:U+200E"}, {{0x1E7FF, 0x200E}, "4:U+200E"}, {{0x1F000, 0x200E}, "4:U+200E"},
             {{0x115F, 0x1160}, "0:U+115F 3:U+1160"}, {{0x115F, 0x11A8}, "0:U+115F"}, {{0x10FF, 0x1160}, "3:U+1160"}, {{0x177F, 0x17B4}, "3:U+17B4"}, {{0x17B6, 0x17B5}, "3:U+17B5"}, {{0x17B3, 0x17B4, 0x17B5}, "6:U+17B5"},
             {{0x181F, 0x180B}, "3:U+180B"}, {{0x18B0, 0x180B}, "3:U+180B"},
             {{0x1F3F4, 0xE0067, 0xE0062}, "4:U+E0067 8:U+E0062"}, {{0x1F3F4, 0xE0067, 'a', 0xE007F}, "4:U+E0067"}, {{0x1F3F5, 0xE0067, 0xE007F}, "4:U+E0067"}, {{0x1F3F4, 0xE0041, 0xE007F}, "4:U+E0041"}, {{0x1F3F4, 0xE002F, 0xE007F}, "4:U+E002F"}, {{0x1F3F4, 0xE003A, 0xE007F}, "4:U+E003A"}, {{0x1F3F4, 0xE0060, 0xE007F}, "4:U+E0060"},
             {{0x1F3F4, 0xE007B, 0xE007F}, "4:U+E007B"}, {{0x1F3F4, 0xE007F, 0x200B}, "8:U+200B"},
             {{0x1F3F4, 0xE0061, 0xE0061, 0xE0061, 0xE0061, 0xE0061, 0xE0061, 0xE0061, 0xE007F}, "4:U+E0061 8:U+E0061 12:U+E0061 16:U+E0061 20:U+E0061 24:U+E0061 28:U+E0061"},
             {{'a', 0x202E, 0x2066, 0xE0001, 0x200B}, "11:U+200B"}})
        check(found(text_of(t)) == want, print(t) + " should give \"" + want + "\", got \"" + found(text_of(t)) + "\"");

    const std::string mark = text_of({0xFEFF});
    check(found(mark + "a", true).empty() && found(mark, true).empty() && found(mark + "a") == "0:U+FEFF" && found(mark + mark, true) == "3:U+FEFF" && found("a" + mark, true) == "1:U+FEFF", "a byte order mark belongs to the start of a file");
    check(found("a\xE2\x80") == "" && found("\xE2\x80 \xE2\x80\x8B") == "3:U+200B" && found("\xF3\xA0") == "" && found("\xA9" + text_of({0xFE0F})) == "1:U+FE0F" && found("\xF3" + text_of({0xFE0F})) == "1:U+FE0F", "bytes that are not UTF-8");
    check(found("a\r").empty() && found("a\r\r").empty() && found("\r").empty(), "line ends");

    // The same rule for text in GB18030. The code of a character with four bytes counts up through all that have no shorter one.
    for (const auto& [bytes, want] : std::vector<std::pair<std::string, unsigned>>{
             {"\x81\x30\x81\x30", 0x80}, {"\x81\x30\x84\x37", 0xA5}, {"\x81\x30\x84\x38", 0xA9}, {"\x81\x30\xC4\x34", 0x325}, {"\x81\x30\xC4\x35", 0x34F}, {"\x81\x30\xD2\x39", 0x3DF},
             {"\x81\x30\xD3\x30", 0x452}, {"\x81\x36\xA6\x34", 0x201C}, {"\x81\x36\xA6\x35", 0x2028}, {"\x81\x36\xA7\x39", 0x2036}, {"\x81\x36\xA8\x30", 0x203C},
             {"\x81\x36\xB3\x31", 0x20AB}, {"\x81\x36\xB3\x32", 0x20AD}, {"\x81\x36\xC7\x31", 0x2174}, {"\x81\x36\xC7\x32", 0x2194}, {"\x81\x37\xA8\x38", 0x2550},
             {"\x81\x37\xA8\x39", 0x2643}, {"\x81\x39\xA8\x35", 0x3017}, {"\x81\x39\xA8\x36", 0x312A}, {"\x81\x39\xEE\x38", 0x33E8}, {"\x81\x39\xEE\x39", 0x3400},
             {"\x82\x35\x8F\x32", 0x4DCB}, {"\x82\x35\x8F\x33", 0x9FA6}, {"\x83\x36\xC7\x38", 0xD7FF}, {"\x83\x36\xC7\x39", 0xE76C}, {"\x84\x30\x81\x30", 0xF857},
             {"\x84\x30\x81\x31", 0xF900}, {"\x84\x30\x9C\x37", 0xFA14}, {"\x84\x30\x9C\x38", 0xFA2A}, {"\x84\x31\x86\x35", 0xFE37}, {"\x84\x31\x86\x36", 0xFE6C},
             {"\x84\x31\x95\x34", 0xFF00}, {"\x84\x31\x95\x35", 0xFF5F}, {"\x84\x31\xA2\x33", 0xFFDF}, {"\x84\x31\xA2\x34", 0xFFE6}, {"\x84\x31\xA4\x39", 0xFFFF},
             {"\x90\x30\x81\x30", 0x10000}, {"\xE3\x32\x9A\x35", 0x10FFFF}, {"\xD3\x36\xB1\x38", 0xE0118}, {"\x81\x36\xA4\x37\x81", 0x200B}, {"\x95\x32\x82\x36", 0x20000}}) {
        unsigned u = 0;
        const size_t n = rsu::gb18030_character(bytes, 0, u);
        check(n == 4 && u == want, rsu::visible(bytes) + " should be " + rsu::code_point(want) + ", got " + rsu::code_point(u));
    }
    for (const auto& [bytes, want] : std::vector<std::pair<std::string, size_t>>{
             {"a\x81\x30\x81", 1}, {"\x7F", 1}, {"\x80\x40", 0}, {"\xFF\x40", 0}, {"\x81", 0}, {"\x81\x3F", 0}, {"\x81\x40", 2}, {"\x81\x7E", 2}, {"\x81\x7F", 0}, {"\x81\x80", 2}, {"\xFE\xFE", 2}, {"\xFE\xFF", 0},
             {"\x81\x36\xA4", 0}, {"\x81\x2F\x81\x30", 0}, {"\x81\x3A\x81\x30", 0}, {"\x81\x30\x80\x30", 0}, {"\x81\x30\xFF\x30", 0}, {"\x81\x30\xFE\x39", 4}, {"\x81\x30\x81\x2F", 0}, {"\x81\x30\x81\x3A", 0},
             {"\x84\x31\xA4\x39", 4}, {"\x84\x31\xA5\x30", 0}, {"\x8F\x39\xFE\x39", 0}, {"\xE3\x32\x9A\x36", 0}, {"\xFE\x39\xFE\x39", 0}}) {
        unsigned u = 0;
        const size_t n = rsu::gb18030_character(bytes, 0, u);
        check(n == want && (n || u == static_cast<unsigned char>(bytes[0])), rsu::visible(bytes) + " should have " + std::to_string(want) + " bytes, got " + std::to_string(n));
    }
    const auto gb = [](const std::string& line, bool first = false) {
        std::string s;
        for (const auto& [at, u] : rsu::not_shown(line, first, rsu::Encoding::Gb18030)) s += (s.empty() ? "" : " ") + std::to_string(at) + ":" + rsu::code_point(u);
        return s;
    };
    const std::string ideographic = "\xD3\x36\xAF\x34", emoji = "\x84\x31\x82\x35", joiner = "\x81\x36\xA4\x39", runner = "\x94\x39\xC3\x33";
    // U+E0100 belongs to a Chinese character, U+FE0F to a symbol or a letter from U+1000 on, U+200D stands between symbols.
    for (const std::string c : {"\x81\x40", "\xA0\xFE", "\xAA\x40", "\xAA\xA0", "\xFE\xA0", "\xB0\xA1", "\xF7\xFE", "\xB0\xA0"}) check(gb(c + ideographic).empty(), rsu::visible(c) + " is a Chinese character");
    for (const std::string c : {"\xA1\x40", "\xA9\xA0", "\xA1\xA1", "\xA9\xFE", "\xAA\xA1", "\xAF\xFE", "\xF8\xA1", "\xFE\xFE"}) check(gb(c + ideographic) == "2:U+E0100", rsu::visible(c) + " is no Chinese character");
    for (const std::string c : {"\xA1\xE1", "\xA2\xD9", "\xA5\xA2", "\xA8\x49", "\xA8\x4C", "\xA8\xA0", "\xA9\x40", "\xC4\xE3"}) check(gb(c + emoji).empty(), rsu::visible(c) + " can have U+FE0F");
    for (const std::string c : {"\xA6\xC1", "\xA7\xA1", "\xA8\xA1", "\xA8\xBF", "a"}) check(gb(c + emoji) == std::to_string(c.size()) + ":U+FE0F", rsu::visible(c) + " needs no U+FE0F");
    for (const std::string c : {"\xA1\xE1", "\xA8\x49"}) check(gb(runner + joiner + c + emoji).empty(), "U+200D before " + rsu::visible(c));
    for (const std::string c : {"\xA2\xD9", "\xA9\x40", "\xC4\xE3", "\xA6\xC1"}) check(gb(runner + joiner + c) == "4:U+200D", "U+200D before " + rsu::visible(c) + ", which is no symbol");
    check(gb("\x94\x39\xC8\x32\xD3\x36\xA0\x31\xD3\x36\x9F\x36\xD3\x36\xA1\x37\xD3\x36\xA0\x36\xD3\x36\xA1\x33\xD3\x36\xA2\x35").empty() && gb("\x81\x31\x94\x34\x81\x36\xA4\x38\x81\x31\x84\x36").empty() && gb("1" + emoji + "\x81\x36\xB8\x36").empty(), "a flag, Persian and a keycap in GB18030");
    check(gb("\x84\x31\x95\x33" "a", true).empty() && gb("\x84\x31\x95\x33" "a") == "0:U+FEFF" && gb("a\x81\x36\xA7\x31") == "" && gb("a\r").empty() && gb("a\rb") == "1:U+000D", "a byte order mark, a direction mark and line ends in GB18030");
    check(gb("\xFF" + ideographic) == "1:U+E0100" && gb("\xC4" + ideographic).empty(), "bytes that are not GB18030");

    // What the report says about them.
    Repo repo("characters");
    const auto proofs = [&](const Tree& a, const Tree& b) {
        std::string s;
        for (const rsu::Item& i : repo.scan(a, b).items) s += rsu::visible(i.path) + " " + name(i.kind) + " " + name(i.shown) + " " + std::to_string(i.line) + ": " + i.proof + "\n";
        return s;
    };
    const auto same = [&](const Tree& a, const Tree& b, const std::string& want, const std::string& title) {
        const std::string got = proofs(a, b);
        check(got == want, title + " should be\n" + want + "got\n" + got);
    };
    const std::string zero = text_of({0x200B}), hidden = text_of({0xE0118, 0xE0163, 0xE0100}), script = rows(30, 20);
    const auto one = [](const std::string& path, const std::string& line, const std::string& proof) { return path + " characters partly shown " + line + ": " + proof + "\n"; };
    same({}, {{"a.js", {"1\nconst a" + zero + " = 1;\n"}}}, one("a.js", "2", "line 2 has U+200B, the page does not show it"), "one character");
    same({}, {{"a.js", {"const a = \"" + hidden + "\";\n"}}}, one("a.js", "1", "line 1 has 3 characters that the page does not show, the first is U+E0118"), "three in one line");
    same({{"a.js", {script}}}, {{"a.js", {"x" + zero + "\n" + script + "y" + hidden + "\n"}}}, one("a.js", "1", "2 lines have 4 characters that the page does not show, the first is U+200B in line 1"), "two parts of a diff");
    same({{"a.js", {script}}}, {{"a.js", {script + "y" + hidden + "\n"}}}, one("a.js", "31", "line 31 has 3 characters that the page does not show, the first is U+E0118"), "the last line");
    same({{"a.js", {zero + "\n" + script}}}, {{"a.js", {zero + "\n" + script + "x\n"}}}, "", "it was there before");
    same({{"a.js", {"x\n" + zero + "\n1\n"}}}, {{"a.js", {"y\n" + zero + "\n1\n"}}}, "", "it stands next to the change");
    same({{"a.js", {script + zero + "\n"}}}, {{"a.js", {script}}}, "", "the change removes it");
    same({{"a.js", {"1\n"}}}, {{"a.js", {mark + "1\n"}}}, "", "a byte order mark");
    same({{"a.js", {"1\n"}}}, {{"a.js", {"1\n" + mark + "2\n"}}}, one("a.js", "2", "line 2 has U+FEFF, the page does not show it"), "a byte order mark in the second line");
    same({}, {{"a.js", {"a\r\nb\r\n"}}, {"b.js", {"++ " + zero}}}, one("b.js", "1", "line 1 has U+200B, the page does not show it"), "Windows line ends, and a line that looks like the header of a diff");
    same({{"a.js", {script}}}, {{"b.js", {script + zero + "\n"}}}, one("b.js", "31", "line 31 has U+200B, the page does not show it"), "a moved file");
    same({{"a", {"x", "120000"}}}, {{"a", {zero + "\n"}}}, "a file-type partly shown 1: a symbolic link became a file, the page does not show where the link pointed and may call the file deleted\n" + one("a", "1", "line 1 has U+200B, the page does not show it"), "a link becomes a file");
    same({{"a", {zero + "\n"}}}, {{"a", {"x", "120000"}}}, "a file-type partly shown 1: a file became a symbolic link, the page does not show the content it had\n", "a file becomes a link");
    const std::string new_link = "a symlink partly shown 1: new symbolic link, only an icon in the file tree says so\n";
    same({}, {{"a", {"b" + zero, "120000"}}}, new_link + one("a", "1", "line 1 has U+200B, the page does not show it"), "the target of a new link");
    same({{"a", {"b", "120000"}}}, {{"a", {"b" + zero, "120000"}}}, "a symlink partly shown 1: symbolic link with a new target, only an icon in the file tree says that it is one\n" + one("a", "1", "line 1 has U+200B, the page does not show it"), "a new target");
    same({{"a", {"b\n"}}}, {{"a", {"b" + zero, "120000"}}}, "a file-type partly shown 1: a file became a symbolic link, the page does not show the content it had\n" + one("a", "1", "line 1 has U+200B, the page does not show it"), "a file becomes a link to an odd name");
    same({}, {{"Cargo.lock", {zero + "\n"}}, {"a.svg", {zero + "\n"}}, {"b.bin", {zero + "\n\0"s}}},
         one("Cargo.lock", "1", "line 1 has U+200B, the page does not show it") + "Cargo.lock generated closed 1: GitHub detects it as generated (lock file): Cargo.lock\n"
             "a.svg picture partly shown 1: the page draws it as a picture, its lines come after a click\nb.bin binary closed 1: binary file, the page shows no content\n", "files that are closed, drawn or binary");
    // The page guesses the encoding of a file that is not in UTF-8 (#49), so nobody knows which characters it finds there.
    const std::string sjis = "\x82\xCD\x8F\x82\xA4\n", korean = "\xBC\xB3\xC1\xA4\n";
    same({}, {{"a.txt", {"1\n" + sjis}}}, one("a.txt", "2", "the file is not in UTF-8, line 2 may have characters that the page does not show"), "two bytes of Shift JIS look like U+034F");
    same({}, {{"a.txt", {"1\n" + sjis + "2\n" + sjis + sjis}}}, one("a.txt", "2", "the file is not in UTF-8, 3 lines may have characters that the page does not show, the first is line 2"), "three lines of Shift JIS");
    same({}, {{"a.js", {"x" + hidden + "\n// \xFF\n"}}}, one("a.js", "1", "the file is not in UTF-8, line 1 may have characters that the page does not show"), "one wrong byte does not keep a line out of the report");
    same({{"a.js", {"\xFF\n" + script + "1\n"}}}, {{"a.js", {"\xFF\n" + script + "1" + zero + "\n"}}}, one("a.js", "32", "the file is not in UTF-8, line 32 may have characters that the page does not show"), "the wrong byte is not in the diff");
    same({{"a.js", {"\xFF\n1\n"}}}, {{"a.js", {"1" + zero + "\n"}}}, one("a.js", "1", "line 1 has U+200B, the page does not show it"), "the change removes the wrong byte");
    same({}, {{"a.txt", {korean}}}, "", "nothing in the file looks like such a character");
    same({}, {{"a\x82\xCD\x8F.js", {"1\n"}}}, one("a\\x82\\xcd\\x8f.js", "1", "its name is not in UTF-8 and may have characters that the page does not show"), "a name that is not in UTF-8");
    // The page reads GB18030 as what it is, and there these characters leave no trace either (#49).
    const std::string chinese = "\xC4\xE3\xBA\xC3", gb_zero = "\x81\x36\xA4\x37", gb_hidden = "\xD3\x36\xB1\x38\xD3\x36\xB9\x33\xD3\x36\xAF\x34";
    same({}, {{"a.txt", {chinese + gb_zero + "\n"}}}, one("a.txt", "1", "the file is not in UTF-8, line 1 may have characters that the page does not show"), "U+200B in GB18030");
    same({}, {{"a.txt", {chinese + "\n\"" + gb_hidden + "\"\n" + gb_zero + "\n"}}}, one("a.txt", "2", "the file is not in UTF-8, 2 lines may have characters that the page does not show, the first is line 2"), "variation selectors in GB18030");
    same({}, {{"a.txt", {chinese + "\n\xA8\x4A\x84\x31\x82\x35\n"}}}, "", "an arrow that is an emoji in GB18030");
    same({}, {{"a.txt", {chinese + "\n\xFF\n" + gb_zero + "\n"}}}, one("a.txt", "3", "the file is not in UTF-8, line 3 may have characters that the page does not show"), "one byte that is not GB18030 does not keep a line out of the report");
    same({}, {{"a.txt", {"\x84\x31\x95\x33" + chinese + "\xD3\x36\xAF\x34\n\x81\x32\xCE\x39" + gb_zero + "\n"}}}, "", "a byte order mark, a Chinese character with a variation selector and a Thai text in GB18030");
    // In a file that is nearly all ASCII the page takes the byte AD for U+00AD, which leaves no trace (#51).
    const auto ad = [&](const std::string& text, bool listed, const std::string& title) {
        same({}, {{"a.txt", {"1\n" + text}}}, listed ? one("a.txt", "2", "the file is not in UTF-8, line 2 may have characters that the page does not show") : "", title);
    };
    ad("const a = \"\xAD\xAD\xAD\";\n", true, "three bytes AD in ASCII");
    ad("\xAD", true, "the byte AD alone in a line");
    ad("const a = \"\xAD\"; // \xE9\n", true, "the byte AD and a letter of one byte");
    ad("\xB0\xAD\n", false, "a letter of two bytes that ends with AD");
    ad("\xC2\xAD\n\xFF\n", true, "U+00AD in UTF-8");
    ad("// \xAC\n", false, "another byte");
    // In code the page also finds other encodings with letters of one byte, and EUC-KR (#53).
    const auto repeat = [](const std::string& s, int n) {
        std::string all;
        while (n--) all += s;
        return all;
    };
    const auto after = [&](const std::string& text, const std::string& last, bool listed, const std::string& title) {
        const std::string row = std::to_string(std::count(text.begin(), text.end(), '\n') + 1);
        same({}, {{"a.js", {text + last}}}, listed ? one("a.js", row, "the file is not in UTF-8, line " + row + " may have characters that the page does not show") : "", title);
    };
    const std::string french = repeat("// modifi\xE9 apr\xE8s la premi\xE8re, v\xE9rifi\xE9 \xE0 l'\xE9t\xE9\n", 3), russian = repeat("// \xDD\xF2\xEE \xF4\xE0\xE9\xEB \xED\xE5 \xED\xE0\xE9\xE4\xE5\xED\n", 5);
    const std::string word = "a = \"\xE9x\xADy\";\n", inside = "a = \"\xEF\xF0\xE8\xAD\xEC\xE5\xF0\";\n", filler = "a = \"x\xA4\xD4y\";\n", soft = "a = \"x\xA1\xA9y\";\n";
    const std::string hangul = repeat("// \xC0\xCC \xC6\xC4\xC0\xCF\xC0\xBA \xC7\xC1\xB7\xCE\xB1\xD7\xB7\xA5\xC0\xC7\n", 5), kana = repeat("// \xA4\xB3\xA4\xCE\xA5\xD5\xA5\xA1\xA4\xCF\n", 5), big5 = repeat("// \xB3\x6F\xAD\xD3\xC0\xC9\xAE\xD7 \xAD\x6E\n", 5);
    after("", word, true, "a letter in the same line of a short file");
    after(french, word, true, "a letter in the same line below French text");
    after(russian, inside, true, "the byte AD inside of a Russian word");
    // Quotes, spaces without a break and some letters of these languages stand below C0 in Windows-1250 and 1252.
    const std::string typeset = repeat("// l\x92" "objet \xAB\xA0" "cr\xE9\xE9\xA0\xBB n\x92" "existe pas\xA0: d\xE9j\xE0 l\xE0\n", 3), polish = repeat("// \xBF\xF3\xB3\xE6 \x9C\x9F \xB9 t\xEA \xB3\xB9k\xEA i s\xB3owo \xB9 \xBF\n", 5);
    const std::string czech = repeat("// \x9E\xE1" "dn\xFD \x9A p\xF8\xEDli\x9A \x9Elu\x9D n\xE1\x9A k\xF9\xF2\n", 5), german = repeat("// \x84\xFC" "ber\x93 \x84gr\xF6\xDF" "er\x93 \x84sch\xF6n\x93 \x96 f\xFCr \x82" "ja\x91\n", 5);
    for (const auto& [text, title] : {std::pair{typeset, "French with quotes"}, {polish, "Polish"}, {czech, "Czech"}, {german, "German with quotes"}}) {
        after(text, word, true, "the byte AD below "s + title);
        after(text, "a = \"\xE9\";\n", false, title + " without the byte AD"s);
    }
    for (const char sign : "\x80\x82\x84\x85\x91\x92\x93\x94\x95\x96\x97\x99\xA0\xA7\xA9\xAB\xAE\xB0\xB7\xBB"s)
        check(rsu::guess(repeat("\xE9 ", 6) + repeat(sign + " "s, 6)) == rsu::Guess::OneByte, "a sign of Windows-1252, " + rsu::visible(std::string(1, sign)));
    check(rsu::guess(repeat("\xE9 ", 18) + repeat("\xA1 ", 2)) == rsu::Guess::OneByte && rsu::guess(repeat("\xE9 ", 17) + repeat("\xA1 ", 2)) == rsu::Guess::Other, "nine of ten letters are enough");
    const std::string dos = repeat("// \x8F\xE0\xA8\xA2\xA5\xE2 \xAC\xA8\xE0, \xED\xE2\xAE \xE2\xA5\xAA\xE1\xE2\n", 5), spanish = repeat("// opci\xA2n v\xA0lida, est\xA0 aqu\xA1 el a\xA4o\n", 5);
    after(dos, "// \xAE\xAD \xAD\xA5 x\n", false, "a Russian letter in IBM866");
    after(spanish, "// \xADqu\x82 opci\xA2n!\n", false, "a Spanish sign in IBM850");
    after(hangul, filler, true, "U+3164 in EUC-KR");
    after(hangul, soft, true, "U+00AD in EUC-KR");
    after(kana, filler, false, "the same bytes are a letter in EUC-JP");
    after(kana, soft, false, "and a question mark");
    after(big5, "", false, "the byte AD is a part of letters in Big5");
    after(hangul, "a = \"\xC0\xAD\";\n", false, "and in EUC-KR");
    after("", filler, false, "one letter of two bytes says nothing about Korean");
    after(french, "a = \"\xE9\";\n", false, "French text without the byte AD");
    same({{"a.js", {french + word + rows(9, 20)}}}, {{"a.js", {french + word + rows(9, 20) + "x\n"}}}, "", "the byte AD was there before");
    same({}, {{"a.js", {french + word + "\xAD\n" + inside + zero + "\n"}}}, one("a.js", "4", "the file is not in UTF-8, 4 lines may have characters that the page does not show, the first is line 4"), "both kinds of lines, the unsure one first");
    same({}, {{"a.js", {french + "\xAD\n" + word}}}, one("a.js", "4", "the file is not in UTF-8, 2 lines may have characters that the page does not show, the first is line 4"), "both kinds of lines, the unsure one last");
    same({}, {{"a.txt", {"1\n\xAD\n" + chinese + gb_zero + "\n" + zero + "\n"}}}, one("a.txt", "2", "the file is not in UTF-8, 3 lines may have characters that the page does not show, the first is line 2"), "three encodings in one file");
    check(rsu::may_hide("\xAD") && !rsu::may_hide("") && !rsu::may_hide("a") && !rsu::may_hide(zero) && rsu::may_hide(chinese + gb_zero) && !rsu::may_hide("\x84\x31\x95\x33" "a", true) && rsu::may_hide("\x84\x31\x95\x33" "a"), "lines that are not in UTF-8");
    same({}, {{chinese + gb_zero + ".js", {"1\n"}}}, one(rsu::visible(chinese + gb_zero + ".js"), "1", "its name is not in UTF-8 and may have characters that the page does not show"), "a name in GB18030");
    same({}, {{chinese + ".js", {"1\n"}}}, "", "a name in GB18030 without such a character");
    check(rsu::is_utf8("") && rsu::is_utf8("a\n" + zero + hidden) && !rsu::is_utf8("a\xFF") && !rsu::is_utf8("\xC3") && !rsu::is_utf8("\xE2\x80") && !rsu::is_utf8(zero + "\x80" + zero), "what is UTF-8");
    // A part of a longer text ends where it ends, whatever comes after it.
    const std::string_view longer = "\x7F\xE2\x80\x8B";
    unsigned value = 0;
    check(rsu::is_utf8(longer.substr(0, 1)) && !rsu::is_utf8(longer.substr(0, 3)) && rsu::is_utf8(longer), "a part of a text");
    check(rsu::character(longer.substr(0, 3), 1, value) == 0 && value == 0xE2 && rsu::character(longer, 2, value) == 0 && value == 0x80 && rsu::character(longer, 1, value) == 3 && value == 0x200B, "a byte that starts no character is given back as it is");
    // The page prints such a name without a sign (#46).
    const std::string odd = "a" + zero + ".js", odder = "a" + hidden + ".js";
    same({}, {{odd, {"1\n"}}, {odder, {"1\n"}}}, one("a\\u200b.js", "1", "its name has U+200B, the page does not show it") + one("a\\u{e0118}\\u{e0163}\\u{e0100}.js", "1", "its name has 3 characters that the page does not show, the first is U+E0118"), "new files with odd names");
    same({{"a.js", {script}}}, {{odd, {script}}}, one("a\\u200b.js", "1", "its name has U+200B, the page does not show it"), "a file moves to an odd name");
    same({{odd, {"1\n"}}}, {{odd, {"2\n"}}}, "", "the name was there before");
    same({{odd, {""}}}, {}, "", "a file with an odd name is deleted");
    same({}, {{odd, {"x", "120000"}}}, one("a\\u200b.js", "1", "its name has U+200B, the page does not show it") + "a\\u200b.js symlink partly shown 1: new symbolic link, only an icon in the file tree says so\n", "a link with an odd name");
}

// Every reason in the report, word for word, and the cases next to each rule.
static void reasons() {
    Repo repo("reasons");
    const auto list = [&](const Tree& a, const Tree& b) {
        std::string s;
        for (const rsu::Item& i : repo.scan(a, b).items)
            s += i.path + (i.hidden_here ? " ERROR " : i.notice ? " NOTICE " : " ") + std::to_string(i.line) + ": " + i.proof + "\n";
        return s;
    };
    const auto same = [&](const Tree& a, const Tree& b, const std::string& want, const std::string& title) {
        const std::string got = list(a, b);
        check(got == want, title + ": the report should be\n" + want + "got\n" + got);
    };
    const std::string now = ", and that was not so before this change\n", c1 = "1234567890" + std::string(30, 'a'), c2 = "2345678901" + std::string(30, 'b'), go = "package x\n\nvar a = ", deleted = " 1: the page says the file was deleted and keeps its content closed\n";
    same({{"a.go", {go + "1\n"}}, {"b.html", {"<p>\n"}}, {"c.go", {go + "1\n"}}, {"package-lock.json", {"1\n"}}},
         {{"a.go", {"// Code generated by x\n" + go + "2\n"}}, {"b.html", {"<p>\n<meta name=generator content=groff>\n"}}, {"c.go", {"//\n//\n// Code generated by x\n" + go + "2\n"}}, {"package-lock.json", {"2\n"}}},
         "a.go ERROR 1: GitHub detects it as generated (Go generated header), line 1: // Code generated by x" + now + "b.html ERROR 1: GitHub detects it as generated (HTML generator tag)" + now +
             "c.go ERROR 3: GitHub detects it as generated (Go generated header), line 3: // Code generated by x" + now + "package-lock.json 1: GitHub detects it as generated (lock file): package-lock.json\n",
         "generated files");
    same({{"a", {c1, "160000"}}, {"link", {"x", "120000"}}, {"to_file", {"x", "120000"}}, {"to_link", {"1\n"}}}, {{"b", {c2, "160000"}}, {"to_file", {"1\n"}}, {"to_link", {"x", "120000"}}},
         "a 1: submodule removed, it was at 1234567890\nb 1: new submodule at 2345678901\nlink" + deleted +
             "to_file 1: a symbolic link became a file, the page does not show where the link pointed and may call the file deleted\n"
             "to_link 1: a file became a symbolic link, the page does not show the content it had\n",
         "links and submodules");
    same({{"a.png", {pictures.at("png")}}, {"b.bin", {"\0"s}}, {"c", {""}}}, {}, "a.png" + deleted + "b.bin" + deleted, "deleted files");
    same({}, {{"a.gen", {""}}, {".gitattributes", {"*.gen linguist-generated\n"}}}, "", "a new empty file with a mark");
    const std::string wide = std::string(400, 'x') + ";\n";  // more than 110 letters for each line
    same({{"a.js", {wide + "1\n"}}}, {{"a.js", {wide + "2\n"}}}, "a.js 1: GitHub detects it as generated (minified file): average line is 134 characters\n", "a file that was minified before");

    // Lines and bytes of long diffs.
    const std::string size = " diff lines, ", first = ", but it is the first file on the page, which usually opens\n";
    same({}, {{"a", {rows(19999, 2)}}}, "", "20,000 diff lines");
    same({}, {{"a", {rows(20000, 2)}}}, "a 1: 20001" + size + "80020 bytes, over the limit of 20,000 lines\n", "20,001 diff lines");
    const std::string big = rows(1200, 2), long_diff = " 1: 1201" + size + "4819 bytes";
    const auto opens = [&](const std::string& top, const std::string& other, const std::string& third) {
        const std::map<std::string, std::string> all{{top, first}, {other, "\n"}, {third, "\n"}};
        std::string want;
        for (const auto& [p, end] : all) want += p + long_diff + end;
        same({}, {{top, {big}}, {other, {big}}, {third, {big}}}, want, top + " is the first file on the page");
    };
    opens("a/x", "b", "c"), opens("b/x", "a", "c"), opens("c/x", "a", "b"), opens("B/x", "a", "c"), opens("_/x", "A/x", "z"), opens("_/x", "Z/x", "z"), opens("B/z", "c/a", "d"), opens("a", "b", "c");

    // What the first lines of the old file say about it. One change holds them all, because every call of git takes time.
    std::vector<std::pair<std::string, bool>> tops{
        {"/* x\ngenerated, do not edit\n*/\n", true}, {"/* x */\ngenerated, do not edit\n", false}, {"// x\ngenerated, do not edit\n", false},
        {"#include generated, do not edit\n", false}, {"#includx generated, do not edit\n", true}, {"# generate, do not edit\n", false}, {"# do not edit\n", false},
        {"# in this autogenerated file\n", false}, {"# 1234567autogenerated\n", true}, {"# in this autogenerated file, autogenerated\n", true}};
    for (const std::string s : {"//", "#", "/*", "*", "<!--", "--", ";", "%"}) tops.push_back({s + " generated, do not \r\n \t" + s + " edit\r\n", true});
    for (const std::string s : {"/ ", "- ", "<!- ", "", "'"}) tops.push_back({s + "generated, do not edit\n", false});
    std::string above;
    for (int i = 0; i < 19; ++i) above += "#\n";
    tops.push_back({above + "# generated, do not edit\n", true}), tops.push_back({above + "#\n# generated, do not edit\n", false});
    for (const std::string s : {"do not edit", "don't edit", "do not modify", "not be edited", "automatically generated", "auto-generated", "autogenerated", "code generated by", "file is generated by", "file was generated by", "@generated"})
        tops.push_back({"# generated " + s + "\n", true}), tops.push_back({"# generated " + s.substr(0, s.size() - 1) + "\n", false}), tops.push_back({"# generated " + s.substr(1) + "\n", false});
    Tree old, edited;
    std::string want;
    for (size_t i = 0; i < tops.size(); ++i) {
        const std::string name = std::to_string(100 + i);
        old[name] = {tops[i].first + "1\n"}, edited[name] = {tops[i].first + "2\n"};
        want += name + (tops[i].second ? " 1: linguist-generated is set for it in x, its header said that it is generated before this change\n" : " ERROR 1: linguist-generated is set for it in x, and that was not so before this change\n");
    }
    edited[".gitattributes"] = {"1* linguist-generated\n"};
    std::string got = list(old, edited);
    for (const std::string s : {".gitattributes, line 1", ".gitattributes"})
        for (size_t p = got.find(s); p != std::string::npos; p = got.find(s, p)) got.replace(p, s.size(), "x");
    check(got == want, "what the old headers say should be\n" + want + "got\n" + got);

    // The line that closed a file, when more than one .gitattributes file marks it.
    const std::string set = "linguist-generated is set for it in ";
    same({{"a/f", {"1\n"}}, {"a/.gitattributes", {"f -linguist-generated\n"}}}, {{"a/f", {"2\n"}}, {".gitattributes", {"#\na/f linguist-generated\n"}}},
         "a/.gitattributes" + deleted + "a/f ERROR 1: " + set + ".gitattributes, line 2" + now, "one of them was deleted");
    same({{"a/f", {"1\n"}}}, {{"a/f", {"2\n"}}, {"a/.gitattributes", {"#\nf linguist-generated\n"}}, {".gitattributes", {"a/f linguist-generated\n"}}}, "a/f ERROR 1: " + set + "a/.gitattributes, line 2" + now, "the closest one counts");
    Tree before, after;
    for (const std::string d : {"a/", "b/"})
        for (const std::string f : {"1", "2", "3", "4"}) before[d + f] = {"1\n"}, after[d + f] = {"2\n"}, after[d + ".gitattributes"].content += f + " linguist-generated\n";
    const auto marked = repo.scan(before, after);
    check(marked.items.size() == 8 && std::count_if(marked.items.begin(), marked.items.end(), [](const rsu::Item& i) { return i.mark_line > 0; }) == 5, "five lines are named, also from two files");

    // Notices.
    const std::string gen = "z.gen.js", mark = "*.gen.js linguist-generated\n", closed = " NOTICE 1: " + set + ".gitattributes, and this change ", code = "one two three four five six seven eight nine ten\n", back = "ten nine eight seven six five four three two one\n\0"s;
    same({{"a.js", {"1\n"}}}, {{gen, {"2\n"}}, {".gitattributes", {mark}}}, "a.js" + deleted + gen + closed + "removes a.js\n", "one removed file");
    same({{"a.js", {rows(9, 20)}}, {"b.js", {rows(8, 20)}}}, {{"c.js", {rows(9, 20)}}, {"d.js", {rows(8, 20)}}, {gen, {"2\n"}}, {".gitattributes", {mark}}}, gen + closed + "moves 2 open files. The most similar is a.js\n", "two moved files");
    same({{"a.js", {"1\n"}}, {"b.js", {"1\n"}}, {"c.js", {"1\n"}}}, {{gen, {"2\n"}}, {".gitattributes", {mark}}}, "a.js" + deleted + "b.js" + deleted + "c.js" + deleted + gen + closed + "removes 3 open files. The most similar is a.js\n", "the first of equal files");
    same({{"p/.a.js", {"1\n"}}, {"q/.b.js", {rows(9, 20)}}}, {{"r/.a.gen.js", {"2\n"}}, {".gitattributes", {mark}}}, "p/.a.js" + deleted + "q/.b.js" + deleted + "r/.a.gen.js" + closed + "removes 2 open files. The most similar is p/.a.js\n", "names that start with a dot");
    const std::string binary = " NOTICE 1: binary file, the page shows no content, and this change removes ", unseen = " 1: binary file, the page shows no content\n";
    same({{"a.js", {code}}}, {{"b.dat", {back}}}, "a.js" + deleted + "b.dat" + binary + "a.js\n", "a binary file with ten words");
    same({{"a.js", {code.substr(4)}}}, {{"b.dat", {back}}}, "a.js" + deleted + "b.dat" + unseen, "a binary file with nine words");
    same({{"a.js", {"one two three\n"}}}, {{"b.pdf", {"%PDF- one two three\n"}}}, "a.js" + deleted + "b.pdf NOTICE 1: text with the name of a PDF file, the page shows no content, and this change removes a.js\n", "a PDF file with three words");
    same({{"a", {code}}, {"b/.js", {code}}}, {{"c", {"\0"s}}, {"d.js", {"\0"s}}}, "a" + deleted + "b/.js" + deleted + "c" + unseen + "d.js" + unseen, "files without an ending");
    same({{"a.js", {code}}}, {{"s.png", {back}}, {gen, {"2\n"}}, {".gitattributes", {mark}}}, "a.js" + deleted + "s.png" + binary + "a.js\n" + gen + closed + "removes a.js\n", "a binary and a marked file");
    const auto last = repo.scan({{"a.js", {"1\n"}}}, {{"x.gen.js", {"2\n"}}, {"y.gen.js", {"3\n"}}, {".gitattributes", {mark}}});
    const auto two = last.notices();
    check(two.size() == 2 && two[0]->path == "x.gen.js", "notices of the same kind keep their order");
}

// What the limits of the page are compared with. Every line counts with its line end and the sign in
// front of it, also the ones that start with @@ and "\ No newline at end of file" with 28 bytes.
static void sizes() {
    Repo repo("sizes");
    const auto size = [&](const Tree& a, const Tree& b, const std::string& want) {
        const std::string old = repo.commit(a);
        std::string got;
        for (const rsu::Change& c : rsu::Git(repo.dir.string()).changes(old, repo.commit(b)))
            got += c.status + " "s + c.old_path + " " + c.new_path + " " + std::to_string(c.lines) + " " + std::to_string(c.bytes) + " +" + std::to_string(c.added) + " -" + std::to_string(c.removed) + (c.binary ? " binary\n" : "\n");
        check(got == want, "the sizes of the changes should be\n" + want + "got\n" + got);
    };
    const std::string ten = "0\n1\n2\n3\n4\n5\n6\n7\n8\n9\n";
    size({{"a", {"1\n2\n"}}}, {{"a", {"1\n3\n"}}}, "M a a 4 25 +1 -1\n");
    size({{"a", {"1\n2\n"}}}, {{"a", {"1\n3"}}}, "M a a 5 53 +1 -1\n");
    size({{"a", {ten}}}, {{"a", {"x\n" + ten.substr(2, 16) + "y\n"}}}, "M a a 12 62 +2 -2\n");
    size({{"a", {"\n\n"}}}, {{"a", {"\n--- a\n+++ b\ndiff --git a\nBinary files x\n"}}}, "M a a 7 64 +4 -1\n");
    size({{"a", {"1\n"}}}, {{"b", {"1\n"}}}, "R a b 0 0 +0 -0\n");
    size({{"a", {"1\n"}}, {"c", {"x\0"s}}}, {{"b", {"7\n8\n"}}, {"c", {"y\0"s}}, {"d", {""}}}, "D a a 2 17 +0 -1\nA b b 3 22 +2 -0\nM c c 0 0 +0 -0 binary\nA d d 0 0 +0 -0\n");
    size({{"a", {"1\n"}}}, {{"a", {"b", "120000"}}}, "T a a 3 45 +1 -1\n");
}

static void past_the_limit() {
    Repo repo("many");
    const std::string known = "// Code generated by x\n\n";
    Tree a{{"z.txt", {"1\n"}}, {"z.gen", {"1\n"}}, {"z.go", {known + "1\n"}}}, b{{"z.txt", {"2\n"}}, {"z.gen", {"2\n"}}, {"z.go", {known + "2\n"}}, {"zz.sh", {"x\n", "100755"}}};
    for (int i = 0; i < 2999; ++i) b["f" + std::to_string(i)] = {"1\n"};
    b[".gitattributes"] = {"*.gen linguist-generated\n"};
    auto r = repo.scan(a, b);
    expect(r, {{"z.gen", "past-limit closed, generated closed*"}, {"z.go", "past-limit closed"}, {"z.txt", "past-limit closed"}, {"zz.sh", "past-limit closed"}},
           "more than 3,000 files");
    check(r.items.back().path == "zz.sh" && r.items.back().proof == "file 3004 of 3004, the page stops after 3,000", "the number of the file, got " + r.items.back().proof);
    check(rsu::text_report(r, false).find("first 3,000 files. This pull request has 3004.") != std::string::npos, "the report says so");
    b.erase("f0"), b.erase("f1"), b.erase("f2"), b.erase("f3");
    expect(repo.scan(a, b), {{"z.gen", "generated closed*"}, {"z.go", "generated closed"}, {"zz.sh", "executable partly shown"}}, "3,000 files");

    // A rewritten file can also hide behind 3,000 others. No mark is needed there.
    auto notices = [&](const Tree& before, const Tree& after) {
        std::string s;
        for (const auto& i : repo.scan(before, after).items)
            if (i.notice) s += i.path + (i.hidden_here ? " error" : "") + i.proof.substr(i.proof.find(", and") + 5) + ";";
        return s;
    };
    Tree front;
    for (int i = 0; i < 2999; ++i) front["f" + std::to_string(i)] = {"1\n"};  // config.js makes it 3,000
    Tree late = front, before{{"config.js", {"a\nb\n"}}};
    late["z.js"] = {"1\n2\n"};
    check(notices(before, late) == "z.js this change removes config.js;", "a new file past the limit, got " + notices(before, late));
    late.erase("f0");
    late[".gitattributes"] = {"z.js linguist-generated\n"};
    check(notices(before, late) == "z.js this change removes config.js;", "a new marked file past the limit, got " + notices(before, late));
    late.erase(".gitattributes");
    late["z.js"] = {"1\n2\n\0"s};
    late["f0"] = {"1\n"};
    check(notices(before, late) == "z.js this change removes config.js;", "a new binary file past the limit, got " + notices(before, late));
    late["z.js"] = {"1\n2\n"};
    late["f"] = {"1\n"};
    check(notices({}, late).empty(), "past the limit, but nothing was removed");
    late.erase("f");
    late["z.js"] = {""};
    check(notices(before, late).empty(), "an empty file past the limit");
    late.erase("z.js");
    check(notices(before, late) == "", "no new file past the limit, got " + notices(before, late));
    for (int i = 0; i < 30; ++i) late["g" + std::to_string(i)] = {"1\n"};
    late["z.js"] = {"1\n2\n"};
    const auto r2 = repo.scan(before, late);
    check(r2.notices().size() == 31 && r2.notices()[0]->path == "z.js", "the most alike file is the first of many");
}

static void names_and_reports() {
    Repo repo("names");
    const std::string odd = "a\nb|`<x>.gen", rtl = "x\xE2\x80\xAEgpj.gen", latin = "caf\xE9.gen";
    Tree a{{odd, {"1\n"}}, {rtl, {"1\n"}}, {latin, {"1\n"}}},
        b{{odd, {"2\n"}}, {rtl, {"2\n"}}, {latin, {"2\n"}}, {".gitattributes", {"*.gen linguist-generated\n"}}};
    auto r = repo.scan(a, b);
    check(r.hidden_here() == 3, "odd names are matched against the marks");
    const std::string t = rsu::text_report(r, true), j = rsu::json_report(r), m = rsu::markdown_report(r), n = rsu::annotations(r);
    check(t.find("a\\x0ab|`<x>.gen") != std::string::npos, "text shows the newline");
    check(t.find("\xE2\x80\xAE") == std::string::npos && t.find("\\u202e") != std::string::npos, "text shows the direction override");
    check(j.find("a\\u000ab|`<x>.gen") != std::string::npos, "json escapes the newline");
    check(j.find("caf\\ufffd.gen") != std::string::npos, "json replaces bytes that are not UTF-8");
    check(m.find("a\\x0ab") == std::string::npos && m.find("a&#92;x0ab&#124;&#96;&lt;x&gt;.gen") != std::string::npos, "markdown escapes the name");
    check(n.find("::error file=a%0Ab|`<x>.gen,line=1,title=") != std::string::npos, "annotation escapes the name");

    // Invisible characters, and bytes that a terminal can take for the start of a command.
    const std::vector<std::pair<std::string, std::string>> hidden{
        {"\xC2\x9B" "2J", "\\u009b2J"}, {"\x9B" "2J", "\\x9b2J"}, {"a\xC2\xAD" "b", "a\\u00adb"}, {"\xD8\x9C" "a", "\\u061ca"}, {"\xE1\xA0\x8E", "\\u180e"},
        {"\xEF\xBB\xBF" "a", "\\ufeffa"}, {"\xEF\xBF\xB9", "\\ufff9"}, {"\xF3\xA0\x81\xA1", "\\u{e0061}"}, {"caf\xE9", "caf\\xe9"}, {"\xE2\x80", "\\xe2\\x80"},
        {"\xED\xA0\x80", "\\xed\\xa0\\x80"}, {"oct\xC3\xBC \xE6\x89\x8B \xF0\x9F\x90\x9B", "oct\xC3\xBC \xE6\x89\x8B \xF0\x9F\x90\x9B"}};
    for (const auto& [from, to] : hidden) check(rsu::visible(from) == to, "visible() should give " + to);

    // docs/json-report.md promises these names.
    const std::string all = rsu::json_report(repo.scan({{"a.js", {rows(30, 20)}}, {"b.txt", {"1\n"}}},
                                                       {{"b.txt", {"2\n"}}, {"c.js", {rows(29, 20) + "x\n"}}, {"d.sh", {"1\n", "100755"}}, {".gitattributes", {"*.js linguist-generated\n"}}}));
    const std::string after_ids = "\",\n  \"files\": 4,\n  \"unseen_files\": 2,\n  \"errors\": 1,\n  \"items\": [\n"
        "    {\"path\": \"c.js\", \"old_path\": \"a.js\", \"kind\": \"generated\", \"shown\": \"closed\", \"added\": 1, \"removed\": 1, \"error\": true, \"notice\": false, "
        "\"proof\": \"linguist-generated is set for it in .gitattributes, line 1, and that was not so before this change\"},\n"
        "    {\"path\": \"d.sh\", \"kind\": \"executable\", \"shown\": \"partly shown\", \"added\": 1, \"removed\": 0, \"error\": false, \"notice\": false, "
        "\"proof\": \"new file that is executable (mode 100755), the page does not say so\"}\n  ]\n}\n";
    check(all.size() == 107 + after_ids.size() && all.rfind("{\n  \"base\": \"", 0) == 0 && all.ends_with(after_ids), "the fields of the json report, got\n" + all);

    // The job summary draws $`x`$ as a formula. It is lost when it has more than 1 MiB.
    rsu::Report big;
    big.base = big.head = std::string(40, 'a');
    for (int i = 0; i < 300; ++i) {
        const std::string path = std::to_string(i) + "/" + std::string(4000, '_');
        big.items.push_back({rsu::Kind::Generated, rsu::Shown::Closed, path, path, 1, 1, "$`x`$ " + path});
        big.items.back().hidden_here = i < 150;
    }
    big.files = big.unseen_files = big.items.size();
    const std::string page = rsu::markdown_report(big);
    check(page.find("<span>$</span>&#96;x&#96;<span>$</span>") != std::string::npos, "markdown has no formulas");
    check(page.size() < (1 << 20), "the job summary has " + std::to_string(page.size()) + " bytes");
    check(page.find("\n\n150 more in the job log\n") != std::string::npos && page.find("</details>\n\nTo see one of these changes in a clone: `") != std::string::npos && page.ends_with(" -- <file>`\n"), "the job summary is complete");
}

// The page shows an error only when it names a line. Pull request #24 of this repository tested that.
static void lines_of_errors() {
    Repo repo("lines");
    auto notes = [&](const Tree& before, const Tree& after) { return rsu::annotations(repo.scan(before, after)); };
    auto on = [](const std::string& path, int line) { return "::error file=" + path + ",line=" + std::to_string(line) + ",title="; };
    auto has = [&](const std::string& got, const std::string& want, const std::string& title) {
        check(got.find(want) != std::string::npos, title + ": \"" + want + "\" is not in\n" + got);
    };
    const std::string go = "package x\n\nfunc A() int { return 1 }\n";
    const Tree before{{"web/a.js", {"1\n"}}, {"web/b.js", {"1\n"}}, {"web/c.js", {"1\n"}}, {"lib/d.js", {"1\n"}}, {"e.go", {go}}, {".gitattributes", {"# marks\n"}}};
    Tree after{{"web/a.js", {"2\n"}}, {"web/b.js", {"2\n"}}, {"web/c.js", {"2\n"}}, {"lib/d.js", {"2\n"}}, {"e.go", {"// x\n// Code generated by x\n" + go}}};
    after[".gitattributes"] = {"# marks\nweb/* gen\nweb/a.js -gen\nweb/a.js linguist-generated\n[attr]gen linguist-generated\n"};
    after["lib/.gitattributes"] = {"[attr]gen -linguist-generated\r\nd.js gen\r\nother linguist-generated\r\n"};
    const std::string n = notes(before, after);
    has(n, on(".gitattributes", 2) + "Closes changed files::This line marks 2 files as generated that the same pull request changes: web/b.js, web/c.js\n", "a macro");
    has(n, on(".gitattributes", 4) + "Closes a changed file::This line marks web/a.js as generated, and the same pull request changes it\n", "the last line counts");
    has(n, on("lib/.gitattributes", 2), "a macro from the top folder used in another one");
    has(n, on("e.go", 2), "the header of a file");
    has(n, on("web/a.js", 1) + "Changed and closed by the same pull request::linguist-generated is set for it in .gitattributes, line 4, and", "the file itself");
    has(n, on("lib/d.js", 1) + "Changed and closed by the same pull request::linguist-generated is set for it in lib/.gitattributes, line 2, and", "a file in a folder");
    check(n.find("gitattributes,line=") < n.find("web/a.js,line=") && n.rfind("gitattributes,line=") < n.find("e.go,line="), "marks come first, GitHub keeps 10 errors\n" + n);

    const Tree open{{"x.js", {"1\n"}}, {"y.js", {"1\n"}}}, changed{{"x.js", {"2\n"}}, {"y.js", {"2\n"}}};
    auto with = [](Tree t, const std::string& marks) { t[".gitattributes"] = {marks}; return t; };
    has(notes(open, with(changed, "\xEF\xBB\xBFy.js linguist-generated\n*.js linguist-generated\n")), on(".gitattributes", 2), "after a byte order mark");
    has(notes(with(open, "*.js linguist-generated\ny.js -linguist-generated\n"), with(changed, "*.js linguist-generated\n")), on(".gitattributes", 1) + "Closes a changed file::This line marks y.js", "an older line that counts again");

    has(notes(open, with(changed, "\t [attr]gen linguist-generated\n[attr]no -linguist-generated\n#\ny.js gen\n")), on(".gitattributes", 4) + "Closes a changed file::This line marks y.js", "two macros, one of them with spaces in front");
    Tree folder = changed;
    folder["lib/y.js"] = {"2\n"}, folder["lib/.gitattributes"] = {"#\n/y.js linguist-generated\n"};
    has(notes(with({{"lib/y.js", {"1\n"}}}, ""), folder), on("lib/.gitattributes", 2) + "Closes a changed file::This line marks lib/y.js", "a name that starts at the folder of the file");
    folder["lib/.gitattributes"] = {"\xEF\xBB\xBFy.js linguist-generated\n"};
    has(notes(with({{"lib/y.js", {"1\n"}}}, ""), with(folder, "lib/* linguist-generated\n")), on(".gitattributes", 1) + "Closes a changed file::This line marks lib/y.js", "the page loses a line after a byte order mark, so another file decides");
    has(notes(open, with(changed, "*[attr].js linguist-generated\n*y.js linguist-generated\n#\n")), on(".gitattributes", 2) + "Closes a changed file::This line marks y.js", "a pattern that looks like a macro");

    // The page shows nothing on a file that the pull request does not change.
    const std::string marks = "old/* linguist-generated\n", text = rows(30, 20);
    const std::string moved = notes(with({{"x.txt", {text}}}, marks), with({{"old/x.txt", {text + "1\n"}}}, marks));
    check(moved.find("file=.gitattributes") == std::string::npos, "no error on marks that are not changed\n" + moved);
    has(moved, on("old/x.txt", 1), "a file moved to a marked folder");

    Tree a, b;
    std::string each;
    for (int i = 10; i < 24; ++i) {
        const std::string p = std::to_string(i) + ".js";
        a[p] = {"1\n"}, b[p] = {"2\n"}, each += p + " linguist-generated\n";
    }
    const std::string many = notes(a, with(b, each));
    size_t found = 0;
    for (size_t p = many.find("=.gitattributes,"); p != std::string::npos; p = many.find("=.gitattributes,", p + 1)) ++found;
    check(found == 5, "at most five marks, so that files are named as well, got " + std::to_string(found));
    has(notes(a, with(b, "*.js linguist-generated\n")), "14.js, 15.js, 16.js, 17.js, 18.js, 19.js and 4 more\n", "ten names");
}

static void program(const std::string& exe) {
    Repo repo("program");
    const std::string d = repo.dir.string();
    auto run = [&](std::vector<std::string> a) {
        a.insert(a.begin(), {exe, "--repo", d});
        return rsu::run_process(a);
    };
    const std::string base = repo.commit({{"a", {"1\n"}}, {"b", {"1\n"}}});
    const std::string moved = repo.commit({{"a", {"1\n"}}, {"b", {"1\n"}}, {"c.go", {"// Code generated by x\n\n"}}}, base);
    const std::string open = repo.commit({{"a", {"2\n"}}, {"b", {"1\n"}}}, base);
    const std::string bad = repo.commit({{"a", {"2\n"}}, {"b", {"1\n"}}, {".gitattributes", {"a linguist-generated\n"}}}, base);
    const std::string alone = repo.commit({{"z", {"1\n"}}});

    check(run({base, open}).status == 0, "exit code 0");
    auto r = run({base, bad});
    check(r.status == 1 && r.out.find("ERROR: 1 file is changed and closed") != std::string::npos, "exit code 1");
    r = run({moved, open});
    check(r.status == 0 && r.out.find("c.go") == std::string::npos, "starts from the merge base");
    r = run({"--direct", moved, open});
    check(r.out.find("c.go") != std::string::npos, "--direct skips the merge base");
    check(run({base, alone}).status == 2, "no merge base is exit code 2");
    check(run({base, "nope"}).status == 2, "unknown commit is exit code 2");
    check(run({base}).status == 2, "one commit is exit code 2");
    check(run({"--colour", base, open}).status == 2, "unknown option is exit code 2");
    check(run({"--format", "xml", base, open}).status == 2, "unknown format is exit code 2");
    check(rsu::run_process({exe, "--repo", d + "/missing", base, open}).status == 2, "missing repository is exit code 2");
    check(run({"--format", "json", base, bad}).out.find("\"errors\": 1") != std::string::npos, "json report");

    // Git reads the names for the marks from the folder it runs in.
    fs::create_directories(repo.dir / "sub");
    const std::string top = repo.commit({{"a", {"2\n"}}, {"b", {"1\n"}}, {".gitattributes", {"/a linguist-generated\n"}}}, base);
    const auto sub = rsu::run_process({exe, "--repo", d + "/sub", base, top});
    check(sub.status == 1 && sub.out == run({base, top}).out, "the same report from a subfolder, got\n" + sub.out + sub.err);
    const std::string wide = repo.commit({{"a", {rows(1500, 8)}}, {"b", {"1\n"}}, {"c", {"1\n"}}});
    const std::string one_line = repo.commit({{"a", {rows(1500, 8) + "x\n"}}, {"b", {"2\n"}}, {"c", {"2\n"}}}, wide);
    set_env("GIT_DIFF_OPTS", "--unified=2000");
    r = run({wide, one_line});
    set_env("GIT_DIFF_OPTS", "");
    check(r.status == 0 && r.out.find("All 3 changed files are open") != std::string::npos, "GIT_DIFF_OPTS changes nothing, got\n" + r.out);

    // Nothing a file name says may reach the runner as a command.
    const std::string name = "::add-mask::x";
    // Git for Windows leaves this name out of an index, so the tree is written directly.
    auto blob = [&](const std::string& text) { return repo.git({"hash-object", "-w", "--stdin", "--no-filters"}, text); };
    const std::string tree = repo.git({"mktree", "-z"}, "100644 blob " + blob("* linguist-generated\n") + "\t.gitattributes" + '\0' +
                                                            "100644 blob " + blob("// 1\n") + "\t" + name + '\0');
    const std::string evil = repo.git({"commit-tree", tree, "-m", "x", "-p", base});
    const fs::path summary = repo.dir / "summary.md";
    set_env("GITHUB_STEP_SUMMARY", summary.string());
    r = run({"--format", "github", base, evil});
    set_env("GITHUB_STEP_SUMMARY", "");
    std::ifstream in(summary);
    const std::string page{std::istreambuf_iterator<char>(in), {}};
    const std::string got = ", got " + std::to_string(r.status) + "\n" + r.out + r.err;
#ifdef _WIN32
    const bool refused = r.status == 2 && r.out.empty();
#else
    const bool refused = false;
#endif
    if (!refused) {
        check(page.find("### rsUnseen") == 0 && page.find("<code>::add-mask::x</code>") != std::string::npos, "job summary is written" + got);
        const size_t stop = r.out.find("::stop-commands::"), at = r.out.find(name);
        const std::string token = r.out.substr(17, r.out.find('\n') - 17);
        const size_t start = r.out.find("\n::" + token + "::\n");
        check(stop == 0 && token.size() == 41 && at < start && start != std::string::npos &&
                  r.out.find("  " + name, start) == std::string::npos,
              "commands are off while names are printed" + got);
    } else {
        std::cout << "git refused the name " << name << ": " << r.err;
    }

    // Marks that only exist in this clone say nothing about GitHub.
    const std::string macro = repo.commit({{"a", {"2\n"}}, {"b", {"1\n"}}, {".gitattributes", {"[attr]gen linguist-generated\n[attr]lfs filter=lfs -text\n"}}}, base);
    auto local = [&](const std::string& marks, const std::string& head) {
        fs::create_directories(repo.dir / ".git" / "info");
        std::ofstream(repo.dir / ".git" / "info" / "attributes") << marks;
        return run({base, head}).status;
    };
    check(local("a linguist-generated\n", open) == 2, "local marks are refused");
    check(local("a gen\n", macro) == 2, "local use of a macro is refused");
    check(local("a -gen\n", macro) == 2, "local use of a macro that is switched off is refused");
    check(rsu::run_process({exe, "--repo", d + "/sub", base, macro}).status == 2, "local marks are found from a subfolder");
    check(local("a filter=lfs -text\n", macro) == 0, "other local attributes are fine");
}

// Starting another program, with more text in both directions than a pipe holds.
static void processes() {
    const auto is = [](const rsu::ProcessResult& r, int status, const std::string& out, const std::string& err, const std::string& title) {
        check(r.status == status && r.out == out && r.err == err, title + ", got " + std::to_string(r.status) + ", " + std::to_string(r.out.size()) + " bytes and " + r.err.substr(0, 200));
    };
    const std::string much = rows(40000, 80);
    is(rsu::run_process({"git", "stripspace"}, much), 0, much, "", "3 MB through another program");
    const auto missing = rsu::run_process({"rsunseen-no-such-program"});
#ifdef _WIN32
    check(missing.status != 0 && missing.err == "cannot start rsunseen-no-such-program", "a program that is not there, got " + missing.err);
#else
    check(missing.status != 0 && missing.err == "cannot start rsunseen-no-such-program: No such file or directory", "a program that is not there, got " + missing.err);
    is(rsu::run_process({"sh", "-c", "echo out; echo \"$1\" >&2; exit 7", "sh", "a  \"b\""}), 7, "out\n", "a  \"b\"\n", "both outputs and the exit code");
    is(rsu::run_process({"sh", "-c", "cat >&2"}, much), 0, "", much, "3 MB of errors");
    is(rsu::run_process({"true"}, much), 0, "", "", "a program that does not read");
    is(rsu::run_process({"sh", "-c", "kill -9 $$"}), 137, "", "", "a program that gets killed");
    is(rsu::run_process({"sh", "-c", "kill -PIPE $$; echo more"}), 141, "", "", "a broken pipe ends the other program as usual");
#endif
#ifdef __linux__
    const auto open = [] { return std::distance(fs::directory_iterator("/proc/self/fd"), fs::directory_iterator()); };
    const auto before = open();
    rsu::run_process({"true"}), rsu::run_process({"rsunseen-no-such-program"});
    check(open() == before, "no pipe stays open");
#endif
}

// Something named git in the folder that the program is started from, too little memory, and closed streams.
static void surroundings(const std::string& exe) {
    Repo repo("surroundings");
    const std::string before = repo.commit({{"a", {"1\n"}}});
    const std::string after = repo.commit({{"a", {"2\n"}}, {".gitattributes", {"a linguist-generated\n"}}, {"b", {rows(500000, 80)}}}, before);
    const std::vector<std::string> args{fs::absolute(exe).string(), "--repo", repo.dir.string(), before, after};
    const std::string want = rsu::run_process(args).out;
    check(want.find("ERROR: 1 file") != std::string::npos, "the report to compare with, got\n" + want);

    // The other "git" is this program, and it would only say that it does not know the options.
    const fs::path here = fs::current_path(), planted = repo.dir / "planted";
    fs::create_directories(planted);
#ifdef _WIN32
    fs::copy_file(exe, planted / "git.exe");
#else
    fs::copy_file(exe, planted / "git");
#endif
    fs::current_path(planted);
    const auto r = rsu::run_process(args);
    fs::current_path(here);
    check(r.status == 1 && r.out == want, "the git of the folder is not started, got " + std::to_string(r.status) + "\n" + r.err);

#ifndef _WIN32
    const auto shell = [&](const std::string& script) {
        std::vector<std::string> all{"sh", "-c", script, "sh"};
        all.insert(all.end(), args.begin(), args.end());
        return rsu::run_process(all);
    };
    for (const std::string closed : {"<&-", "2>&-", "<&- 2>&-"}) {
        const auto c = shell("\"$@\" " + closed);
        check(c.status == 1 && c.out == want, "a closed stream changes nothing, " + closed + ", got " + std::to_string(c.status) + "\n" + c.err);
    }
    for (const std::string closed : {">&-", "<&- >&-"}) {
        const auto c = shell("\"$@\" " + closed);
        check(c.status == 2 && c.err == "rsunseen: could not write the report\n", "without an output, " + closed + ", got " + std::to_string(c.status) + "\n" + c.err);
    }
#endif
#ifdef __linux__
    // A disk without room, with reports shorter and longer than what the C library keeps before it writes.
    Tree many;
    for (int i = 0; i < 400; ++i) many["file " + std::to_string(i) + ".sh"] = {"x\n", "100755"};
    const std::string full = repo.commit(many, before);
    for (const std::string options : {"", "--all", "--format json", "--format github"}) {
        const auto c = rsu::run_process({"sh", "-c", "\"$0\" --repo \"$1\" " + options + " \"$2\" \"$3\" > /dev/full", args[0], args[2], before, full});
        check(c.status == 2 && c.err == "rsunseen: could not write the report\n", "a full disk with " + options + ", got " + std::to_string(c.status) + "\n" + c.err);
    }
#endif
#if defined(__linux__) && !defined(__SANITIZE_ADDRESS__)
    // The diff has 40 MB. From some size on there is enough memory, below it the program has to say what is missing.
    size_t too_little = 0, said_so = 0;
    for (int kb = 20000; kb <= 220000; kb += 20000) {
        const auto c = shell("ulimit -v " + std::to_string(kb) + "; exec \"$@\"");
        if (c.status == 1 && c.out == want) continue;
        ++too_little;
        said_so += c.err.find("not enough memory for what git prints") != std::string::npos;
        check((c.status == 2 && c.err.rfind("rsunseen: ", 0) == 0 && c.err.find("bad_alloc") == std::string::npos && c.err.find(": ", 10) != std::string::npos) || c.status == 127, "with " + std::to_string(kb) + " KB of memory, got " + std::to_string(c.status) + "\n" + c.err);
    }
    check(too_little > 2, "the memory was too little sometimes, got " + std::to_string(too_little));
    check(said_so > 0, "the message is about the memory");
#endif
}

// Git for Windows takes a backslash in a name for a folder, and the page does not.
// The page with the changes themselves, and the ones in the job summary.
static void pages(const std::string& exe) {
    Repo repo("pages");
    std::string mini;
    for (int i = 0; i < 3000; ++i) mini += "function f" + std::to_string(i) + "(a){return a*" + std::to_string(i) + "}";
    std::string changed = mini;
    changed.insert(changed.find("return a*1500}"), "evil(a);");
    std::string many, more;
    for (int i = 0; i < 4000; ++i) many += "line " + std::to_string(i) + "\n", more += "row " + std::to_string(i) + "\n";
    const Tree old{{"a.js", {"let host = 'a.example';\nlet b = 2;\n"}}, {"zero.js", {"let x = 1;\n"}}, {"dist/x.min.js", {mini + "\n"}}, {"long.js", {many}}, {"gone.js", {"let gone = 1;\n"}},
                   {"data.bin", {std::string(800, '\1') + '\0'}}, {"seen.txt", {"1\n"}}};
    const Tree now{{"a.js", {"let host = 'b.example';\nlet b = 2;\n"}}, {"zero.js", {"let x = 7; //"s + std::string(40, '\0') + "\n"}}, {"dist/x.min.js", {changed + "\n"}}, {"long.js", {more}},
                   {"data.bin", {std::string(900, '\2') + '\0'}}, {"seen.txt", {"2\n"}}, {"run.sh", {"#!/bin/sh\n", "100755"}}, {"<script>.js", {"x\xE2\x80\x8By ``` \xC3\xBC\n"}},
                   {".gitattributes", {"a.js linguist-generated\nlong.js linguist-generated\n"}}};
    const std::string before = repo.commit(old), after = repo.commit(now, before);
    const auto run = [&](std::vector<std::string> more_options) {
        more_options.insert(more_options.begin(), {exe, "--repo", repo.dir.string()});
        more_options.insert(more_options.end(), {before, after});
        return rsu::run_process(more_options);
    };
    const auto r = run({"--format", "html"});
    const std::string& p = r.out;
    const auto in = [&](const std::string& s, const std::string& what) { check(p.find(s) != std::string::npos, "the page has " + what); };
    check(r.status == 1 && r.err.empty(), "the page has the exit code of the report");
    in("let host = &#39;<b>a</b>.example&#39;;", "the old line");
    in("let host = &#39;<b>b</b>.example&#39;;", "the new line with its changed part");
    in("<mark>\\x00</mark>", "a zero byte");
    in("bytes that are the same before and after]</u>", "a note in place of a long part");
    in("<b>evil(a);</b>return a*1500}", "the small change in a long line");
    in("<code>&lt;script&gt;.js</code>", "a name with the signs of HTML");
    in("x<mark>\\u200b</mark>y ``` &#252;", "a character without width");
    in("let gone = 1;", "the content of a deleted file");
    in("This file has no text, or more than 4 MB.", "a word about a file without text");
    in("#!/bin/sh", "the new program");
    in("more lines of this change are not here.", "a word about lines that did not fit");
    check(p.find("seen.txt") == std::string::npos, "a file that is open on the pull request page is not in it");
    check(p.find("<script") == std::string::npos && p.find("http") == p.find("http-equiv") && p.find("http", p.find("http-equiv") + 1) == std::string::npos, "no program and no address in the page");
    check(std::all_of(p.begin(), p.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80 && (c >= ' ' || c == '\n'); }), "only ASCII in the page");
    const std::string whole = run({"--format", "html", "--all"}).out;
    check(whole.find("<b>row</b> 3999") != std::string::npos && whole.find("<b>line</b> 3999") != std::string::npos && whole.find("not here") == std::string::npos, "--all prints every line");
    check(p.size() < whole.size() && p.find("<b>line</b> 2000") != std::string::npos && p.find("<b>row</b> 3999") == std::string::npos, "without it the page is shorter");

    // One line that is too long, with a letter of two bytes where it is cut.
    const std::string wide = repo.commit({{"a.js", {std::string(99999, 'x') + "\xC3\xBC" + std::string(70000, 'y') + "END\n"}}, {".gitattributes", {"a.js linguist-generated\n"}}}, before);
    const auto cut = rsu::run_process({exe, "--repo", repo.dir.string(), "--format", "html", before, wide}), full = rsu::run_process({exe, "--repo", repo.dir.string(), "--format", "html", "--all", before, wide});
    check(cut.out.find("x<u class=cut>[70005 more bytes of this line are not here. --all prints them]</u>") != std::string::npos && cut.out.find("yEND") == std::string::npos, "a line that is cut says so");
    // Exactly these parts of a long line stay, on the page and in the job summary.
    const size_t at = mini.find("return a*1500}");
    const std::string note = " bytes that are the same before and after]", front = "[" + std::to_string(at - 160) + note, back = "[" + std::to_string(mini.size() - at - 160) + note;
    in("<td>+<td><u>" + front + "</u>" + mini.substr(at - 160, 160) + "<b>evil(a);</b>" + mini.substr(at, 160) + "<u>" + back + "</u>\n", "160 letters on both sides of a change");
    in("<tr class=r><td>1<td><td>-<td><u>" + front + "</u>" + mini.substr(at - 160, 320) + "<u>" + back + "</u>\n", "the same part of the old line");
    in("<p class=cut>5001 more lines of this change are not here.", "the number of lines that did not fit");
    const std::string m1 = repo.commit({{"m.js", {mini + "\n"}}}), m2 = repo.commit({{"m.js", {changed + "\n"}}}, m1);
    const rsu::Git reader(repo.dir.string());
    const rsu::Report long_line = rsu::scan(reader, m1, m2, true);
    check(long_line.items.size() == 1 && rsu::plain_diff(reader, long_line, long_line.items[0], 20000) ==
              "@@ -1 +1 @@\n-" + front + mini.substr(at - 160, 320) + back + "\n+" + front + mini.substr(at - 160, 160) + "evil(a);" + mini.substr(at, 160) + back + "\n",
          "a long line in the job summary, got\n" + rsu::plain_diff(reader, long_line, long_line.items.at(0), 20000).substr(0, 2000));
    // The page has a code for every sign that changes the text around it. Only the parts with such a character are printed.
    const std::string s1 = repo.commit({{"s.txt", {rows(60, 20)}}}), s2 = repo.commit({{"s.txt", {"open\n" + rows(60, 20) + "a\xE2\x80\x8B\xEF\xBF\xB9\xE2\x81\xA6\xE2\x80\xAE\x7F\n"}}}, s1);
    const std::string signs = rsu::run_process({exe, "--repo", repo.dir.string(), "--format", "html", s1, s2}).out;
    check(signs.find("a<mark>\\u200b</mark><mark>\\ufff9</mark><mark>\\u2066</mark><mark>\\u202e</mark><mark>\\x7f</mark>\n") != std::string::npos && signs.find("<td>open") == std::string::npos, "signs that change the text, got\n" + signs.substr(signs.find("<h1>")));

    // The report counts a character in the part that is the same, so the page has to show it.
    const std::string pad(2000, 'x'), quiet = pad + "\xE2\x80\x8B" + pad;
    const std::string k1 = repo.commit({{"k.js", {quiet + "1\n"}}}), k2 = repo.commit({{"k.js", {quiet + "2\n"}}}, k1);
    check(rsu::run_process({exe, "--repo", repo.dir.string(), "--format", "html", k1, k2}).out.find("x<mark>\\u200b</mark>x") != std::string::npos, "a character in the part of a line that stayed the same");
    check(full.out.find("x&#252;y") != std::string::npos && full.out.find("yEND") != std::string::npos, "--all prints the whole line");

    const fs::path summary = repo.dir / "summary.md";
    set_env("GITHUB_STEP_SUMMARY", summary.string());
    const auto g = run({"--format", "github"});
    set_env("GITHUB_STEP_SUMMARY", "");
    std::ifstream file(summary, std::ios::binary);
    const std::string s{std::istreambuf_iterator<char>(file), {}};
    check(g.status == 1 && s.find("```diff\n@@ -1,2 +1,2 @@\n-let host = 'a.example';\n+let host = 'b.example';\n let b = 2;\n```\n") != std::string::npos, "an error with its lines in the job summary, got\n" + s.substr(0, 3000));
    check(s.find("+let x = 7; //\\x00\\x00") != std::string::npos && s.find("more lines are not here]\n```") != std::string::npos, "a zero byte and a long change in the job summary");
    check(s.find("evil(a)") == std::string::npos, "no lines for the rest");
    // Rows of ` in a change do not end the block of code.
    const std::string fence = rsu::markdown_report(rsu::scan(rsu::Git(repo.dir.string()), before, after), [](const rsu::Item&) { return "+````\n"s; });
    check(fence.find("\n`````diff\n+````\n`````\n") != std::string::npos, "a longer fence around rows of `");

    // Nothing to show, CR LF, a missing line end, a link, a moved file and one that becomes a link.
    const std::string b2 = repo.commit({{"w.svg", {"<a/>\r\n<b/>\r\n"}}, {"m.svg", {"<a/>\n<b/>\n"}}, {"n.svg", {"x"}}, {"t", {"text\n"}}, {"old/x.sh", {rows(30, 40)}}});
    const std::string a2 = repo.commit({{"w.svg", {"<a/>\r\n<c/>\r\n"}}, {"m.svg", {"<a/>\n<b/>\r\n"}}, {"n.svg", {"y"}}, {"t", {"target", "120000"}}, {"new/x.sh", {rows(30, 40), "100755"}}}, b2);
    const auto q = rsu::run_process({exe, "--repo", repo.dir.string(), "--format", "html", b2, a2});
    const auto has = [&](const std::string& t, const std::string& what) { check(q.out.find(t) != std::string::npos, "the second page has " + what); };
    has("Every line ends with CR LF.", "a word about CR LF");
    has("&lt;b/&gt;<b><mark>\\x0d</mark></b>", "a line end that changed");
    has("No newline at end of file", "a missing line end");
    has("<td>text\n", "the text that became a link");
    has("<td>target\n", "the target of the link");
    has("<span>from</span> <code>old/x.sh</code>", "the old name");
    has("No line of the file changed.", "a file that only moved");
    const auto none = rsu::run_process({exe, "--repo", repo.dir.string(), "--format", "html", b2, b2});
    check(none.status == 0 && none.out.find("No files changed.") != std::string::npos, "a page about nothing");
}

// Hooks and settings of the repository that name a program. The report does not need any of them.
#ifndef _WIN32
// Somebody stops the program while git runs. It ends by the same signal, soon, and its folder is gone.
static void stopped() {
    for (const int by : {SIGTERM, SIGINT, SIGHUP}) {
        int in[2];
        if (pipe(in)) return check(false, "a pipe");
        const pid_t child = fork();
        if (child == 0) {
            signal(by, SIG_DFL);
            rsu::stop_cleanly();
            const rsu::TempFolder folder;
            const std::string path = folder.path().string() + "\n";
            if (write(in[1], path.data(), path.size()) < 0) _exit(9);
            rsu::run_process({"sleep", "60"});
            _exit(9);
        }
        std::string path;
        for (char c; read(in[0], &c, 1) == 1 && c != '\n';) path += c;
        const bool was = !path.empty() && fs::exists(path);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        kill(child, by);
        int state = 0;
        pid_t done = 0;
        for (int i = 0; i < 100 && !(done = waitpid(child, &state, WNOHANG)); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (!done) kill(child, SIGKILL), waitpid(child, &state, 0);
        close(in[0]), close(in[1]);
        check(was && done == child && WIFSIGNALED(state) && WTERMSIG(state) == by && !fs::exists(path), "stopped by signal " + std::to_string(by) + (done ? "" : ", and it did not end"));
    }
}
#endif

// What the author changed since an older version, with a base branch that went on in between.
static void versions(const std::string& exe) {
    Repo repo("versions");
    const auto numbered = [](std::map<int, std::string> other) {
        std::string s;
        for (int i = 1; i <= 40; ++i) s += (other.count(i) ? other[i] : "row " + std::to_string(i)) + "\n";
        return s;
    };
    const Tree start{{"a.js", {numbered({})}}, {"b.txt", {"1\n"}}, {"main.txt", {"1\n"}}, {"old name.txt", {numbered({{1, "x"}})}}};
    // The base branch changes line 30, another file and a new one.
    const Tree later{{"a.js", {numbered({{30, "main"}})}}, {"b.txt", {"1\n"}}, {"main.txt", {"2\n"}}, {"more.txt", {"1\n"}}, {"old name.txt", {numbered({{1, "x"}, {30, "main"}})}}};
    const auto with = [](Tree t, const Tree& other) {
        for (const auto& [path, f] : other) t[path] = f;
        return t;
    };
    const std::string b0 = repo.commit(start), b1 = repo.commit(later, b0);
    const std::string v1 = repo.commit(with(start, {{"a.js", {numbered({{10, "one"}})}}, {"new.txt", {"1\n"}}}), b0);
    const auto run = [&](std::vector<std::string> options, const std::string& base, const std::string& head) {
        options.insert(options.begin(), {exe, "--repo", repo.dir.string()});
        options.insert(options.end(), {base, head});
        return rsu::run_process(options);
    };
    const auto files = [&](const std::string& since, const std::string& base, const std::string& head) {
        const auto r = run({"--since", since, "--format", "json"}, base, head);
        const size_t at = r.out.find("\"since_files\": [");
        return at == std::string::npos ? std::to_string(r.status) + " " + r.err : r.out.substr(at + 16, r.out.rfind(']') - at - 16);
    };
    const auto is = [](const std::string& got, const std::string& want, const std::string& what) { check(got == want, what + ", got\n" + got); };
    const auto entry = [](const std::string& path, int added, int removed, bool both = false, bool unseen = false, const std::string& old = "") {
        return "\n    {\"path\": \"" + path + "\"" + (old.empty() ? "" : ", \"old_path\": \"" + old + "\"") + ", \"added\": " + std::to_string(added) + ", \"removed\": " + std::to_string(removed) + ", \"both\": " + (both ? "true" : "false") +
               ", \"unseen\": " + (unseen ? "true" : "false") + "}";
    };
    const auto all_files = [&] {
        // Git changes the date of an object that it would write a second time.
        std::map<std::string, fs::file_time_type> all;
        for (const auto& f : fs::recursive_directory_iterator(repo.dir))
            if (f.is_regular_file()) all[f.path().generic_string()] = f.last_write_time();
        return all;
    };

    // The same change on the new state of the base branch.
    const Tree same = with(later, {{"a.js", {numbered({{10, "one"}, {30, "main"}})}}, {"new.txt", {"1\n"}}});
    const std::string v2 = repo.commit(same, b1);
    const auto had = all_files();
    const auto r = run({"--since", v1}, b1, v2);
    is(r.out, "rsUnseen: since " + v1.substr(0, 10) + ", now " + v2.substr(0, 10) + "\nThe author changed nothing since then.\nThe two versions differ in 4 files. What came from the base branch is left out here.\n", "a force push without a change");
    check(r.status == 0 && r.err.empty() && all_files() == had, "nothing is written into the repository " + r.err);
#ifndef _WIN32
    {
        // Git asks the network for the name of this machine when it has to make up an address for a commit.
        const std::string path = std::getenv("PATH");
        std::string real = rsu::run_process({"sh", "-c", "command -v git"}).out;
        real.pop_back();
        fs::create_directories(repo.dir / "bin");
        std::ofstream(repo.dir / "bin" / "git") << "#!/bin/sh\ncase \"$*\" in *fast-import*) [ -n \"$GIT_COMMITTER_NAME\" ] && [ -n \"$GIT_COMMITTER_EMAIL\" ] || { echo no address >&2; exit 7; };; esac\nexec " << real << " \"$@\"\n";
        fs::permissions(repo.dir / "bin" / "git", fs::perms::owner_all);
        const char* const keys[] = {"GIT_COMMITTER_NAME", "GIT_COMMITTER_EMAIL"};
        std::vector<std::string> usual;
        for (const char* key : keys) usual.push_back(std::getenv(key) ? std::getenv(key) : ""), rsu::set_env(key, "");
        set_env("PATH", (repo.dir / "bin").string() + ":" + path);
        const auto same = run({"--since", v1}, b1, v2);
        set_env("PATH", path);
        for (size_t i = 0; i < 2; ++i) rsu::set_env(keys[i], usual[i]);
        check(same.out == r.out && same.err.empty(), "git needs no address for its commits: " + same.err);
    }
#endif
    is(run({"--since", v2}, b1, v2).out, "rsUnseen: since " + v2.substr(0, 10) + ", now " + v2.substr(0, 10) + "\nThis is the same version as before.\n", "the same version");

    // Changes that came with the force push: in a file of both, in one that only the base branch changed, and one that the author took back.
    Tree more = with(same, {{"a.js", {numbered({{10, "one"}, {11, "two"}, {30, "main"}})}}, {"main.txt", {"3\n"}}});
    more.erase("new.txt");
    const std::string v3 = repo.commit(more, b1);
    is(files(v1, b1, v3), entry("a.js", 1, 1) + "," + entry("main.txt", 1, 1) + "," + entry("new.txt", 0, 1) + "\n  ", "changes under a force push");
    // The base branch was merged into the branch.
    const std::string merged = repo.git({"commit-tree", v3 + "^{tree}", "-p", v1, "-p", b1, "-m", "x"});
    is(files(v1, b1, merged), files(v1, b1, v3), "a merge gives the same as a force push");
    // And back to an older state of the base branch.
    is(files(v2, b1, v1), "", "a force push to an older state");
    // Only one more commit.
    const std::string v4 = repo.commit(with(start, {{"a.js", {numbered({{10, "one"}, {20, "two"}})}}, {"new.txt", {"1\n"}}}), v1);
    const auto next = run({"--since", v1}, b1, v4);
    is(next.out, "rsUnseen: since " + v1.substr(0, 10) + ", now " + v4.substr(0, 10) + "\nThe author changed 1 file since then.\n\n  a.js  +1 -1\n\nTo read these changes: add --format html > page.html and open that file\n", "one more commit");

    // Both changed line 30.
    const std::string c1 = repo.commit(with(start, {{"a.js", {numbered({{30, "one"}})}}}), b0), c2 = repo.commit(with(later, {{"a.js", {numbered({{30, "main and one"}})}}}), b1);
    is(files(c1, b1, c2), entry("a.js", 1, 5, true) + "\n  ", "the same line on both sides");
    const auto both = run({"--since", c1, "--format", "html"}, b1, c2).out;
    for (const std::string s : {"&lt;&lt;&lt;&lt;&lt;&lt;&lt; before\n", "&gt;&gt;&gt;&gt;&gt;&gt;&gt; base-branch\n", "<td>one\n", "<td>main and one\n", "the base branch changed the same place"})
        check(both.find(s) != std::string::npos, "the page of a place that both changed has " + s);

    // A file that moves in the new version, and one that the base branch moved.
    Tree moved = same;
    moved["new name.txt"] = {numbered({{1, "x"}, {2, "y"}, {30, "main"}})};
    moved.erase("old name.txt");
    is(files(v1, b1, repo.commit(moved, b1)), entry("new name.txt", 1, 1, false, false, "old name.txt") + "\n  ", "a file that moved");
    Tree base_moved = later;
    base_moved["lib/a.js"] = base_moved["a.js"], base_moved.erase("a.js");
    const std::string b2 = repo.commit(base_moved, b0);
    is(files(v1, b2, repo.commit(with(base_moved, {{"lib/a.js", {numbered({{10, "one"}, {30, "main"}})}}, {"new.txt", {"1\n"}}}), b2)), "", "a file that the base branch moved");

    // The author takes the change back, and the file has another name by then.
    const std::string back = repo.commit(with(base_moved, {{"new.txt", {"1\n"}}}), b2);
    is(files(v1, b2, back), entry("lib/a.js", 1, 1) + "\n  ", "a change that is gone from a file that the base branch moved");
    // A new file in a folder that the base branch moved.
    Tree folder = start, elsewhere = start;
    for (const std::string n : {"1", "2", "3"}) folder["in/" + n] = {numbered({{1, n}})}, elsewhere["out/" + n] = {numbered({{1, n}})};
    const std::string f0 = repo.commit(folder), f1 = repo.commit(elsewhere, f0), f2 = repo.commit(with(folder, {{"in/4", {"4\n"}}}), f0), f3 = repo.commit(with(elsewhere, {{"out/4", {"4\n"}}}), f1);
    is(files(f2, f1, f3), "", "a new file in a folder that the base branch moved");
    // Nothing from the author in either version.
    is(files(b0, b1, b1), "", "a version without a change");
    // A submodule, a deleted file and a mode.
    const std::string m1 = repo.commit(with(start, {{"sub", {b0, "160000"}}, {"run.sh", {"1\n"}}, {"new.txt", {"1\n"}}}), b0);
    const std::string m2 = repo.commit(with(later, {{"sub", {b1, "160000"}}, {"run.sh", {"1\n", "100755"}}}), b1);
    const auto m = run({"--since", m1}, b1, m2);
    check(m.out.find("\n  sub  +1 -1\n") != std::string::npos && m.out.find("\n  new.txt  +0 -1\n      the file is not there any more\n") != std::string::npos && m.out.find("\n  run.sh  +0 -0\n      the mode was 100644 and is 100755\n") != std::string::npos,
          "a submodule, a deleted file and a mode, got\n" + m.out + m.err);
    // Variables that say where the repository of the user is.
    rsu::set_env("GIT_DIR", (repo.dir / ".git").string());
    is(files(v1, b1, v3), entry("a.js", 1, 1) + "," + entry("main.txt", 1, 1) + "," + entry("new.txt", 0, 1) + "\n  ", "GIT_DIR");
    rsu::set_env("GIT_DIR", "");
    // More files than the job summary has lines for.
    Tree crowd = later;
    for (int i = 0; i < 25; ++i) crowd["many/" + std::to_string(i)] = {"1\n"};
    const rsu::Git reader(repo.dir.string());
    const rsu::Report report = rsu::scan(reader, b1, repo.commit(crowd, b1), true);
    const rsu::Since since = rsu::since(reader, b0, b0, report);
    const std::string brief = rsu::since_summary(report, since, [&](const rsu::Since::File& f) { return rsu::since_diff(reader, since, f, 20000); }, 0);
    check(since.files.size() == 25 && brief.find("\n5 more files have their lines only on the page that `--format html` writes.\n") != std::string::npos, "a long list in the job summary, got\n" + brief.substr(0, 3000));

    // What the page closes stands first, with the reason, and the exit code stays the one of the whole pull request.
    const std::string closed = repo.commit(with(same, {{".gitattributes", {"b.txt linguist-generated\n"}}, {"b.txt", {"2\n"}}}), b1);
    const auto e = run({"--since", v1}, b1, closed);
    check(e.status == 1 && e.out.find("\n  b.txt  +1 -1\n      ERROR, closed by the same pull request: linguist-generated is set for it in .gitattributes, line 1") < e.out.find("\n  .gitattributes  +1 -0\n") &&
              e.out.find("1 of them has something that the page of the pull request does not show.\n") != std::string::npos,
          "a closed file comes first, got\n" + e.out);
    const std::string still = repo.commit(with(same, {{".gitattributes", {"b.txt linguist-generated\n"}}, {"b.txt", {"2\n"}}, {"new.txt", {"2\n"}}}), b1);
    const auto kept = run({"--since", closed}, b1, still);
    check(kept.status == 1 && kept.out.find("1 file that did not change since then is still closed by this pull request. The report without --since names it.\n\n  new.txt  +1 -1\n") != std::string::npos, "an error from before, got\n" + kept.out);

    // The page prints lines as they are, and the job summary has both reports.
    const std::string odd = repo.commit(with(same, {{"new.txt", {"<b> ``` \xE2\x80\x8B\n"}}, {"zero", {"a\0b\n"s}}, {"x\n::error::y", {"1\n"}}}), b1);
    const auto html = run({"--since", v1, "--format", "html"}, b1, odd);
    for (const std::string s : {"<title>What the author changed since " + v1.substr(0, 10) + "</title>", "&lt;b&gt; ``` <mark>\\u200b</mark>"s, "a<mark>\\x00</mark>b"s, "x<mark>\\x0a</mark>::error::y"s, "<h2>The other files: 1</h2>"s, "<h2>Not all of it stands on the page of the pull request: 2</h2>"s})
        check(html.out.find(s) != std::string::npos, "the page has " + s + "\n" + html.out.substr(html.out.find("<h1>")));
    const fs::path summary = repo.dir / "summary.md";
    set_env("GITHUB_STEP_SUMMARY", summary.string());
    const auto g = run({"--since", v1, "--format", "github"}, b1, odd);
    set_env("GITHUB_STEP_SUMMARY", "");
    std::ifstream file(summary, std::ios::binary);
    const std::string s{std::istreambuf_iterator<char>(file), {}};
    check(s.rfind("### rsUnseen\n", 0) == 0 && s.find("\n### Since " + v1.substr(0, 10) + "\n\nThe author changed 3 files since then.\n") != std::string::npos && s.find("\n````diff\n@@ -1 +1 @@\n-1\n+<b> ``` \\u200b\n````\n") != std::string::npos,
          "both reports in the job summary, got\n" + s);
    check(g.out.rfind("::stop-commands::", 0) == 0 && g.out.find("\nrsUnseen: since ") < g.out.find("\nrsUnseen: " + b1.substr(0, 10)) && g.out.find("\n::error::y") == std::string::npos, "both reports in the job log, got\n" + g.out);

    // What cannot be done.
    const auto why = [&](const std::string& since, const std::string& want) {
        const auto f = run({"--since", since}, b1, v2);
        check(f.status == 2 && f.out.empty() && f.err.rfind("rsunseen: " + want, 0) == 0, "--since " + since + " says " + want + ", got " + f.err);
    };
    why("", "--since needs a commit");
    why(std::string(40, '1'), "could not find commit 1111111111");
    why("-x", "\"-x\" is not a commit name");
    why(repo.commit({{"a", {"1\n"}}}), "could not find a commit that is in the history of both");

    // Programs that the repository names for merges, and its filters.
    const std::string started = (repo.dir / "started").generic_string();
    std::ofstream(repo.dir / ".git" / "config", std::ios::binary | std::ios::app)
        << "[merge \"x\"]\n\tname = x\n\tdriver = echo >>'" << started << "'; exit 1\n\trecursive = x\n[merge]\n\tdefault = x\n\trenormalize = true\n[filter \"x\"]\n\tclean = echo >>'" << started << "'; cat\n\tsmudge = echo >>'" << started
        << "'; cat\n\tprocess = echo >>'" << started << "'\n\trequired = true\n";
    fs::create_directories(repo.dir / ".git" / "info");
    std::ofstream(repo.dir / ".git" / "info" / "attributes", std::ios::binary) << "* merge=x filter=x\n";
    const std::string line = "* merge=x filter=x\n";
    const std::string h0 = repo.commit(with(start, {{".gitattributes", {line}}})), h1 = repo.commit(with(later, {{".gitattributes", {line}}}), h0);
    const std::string o = repo.commit(with(start, {{".gitattributes", {line}}, {"a.js", {numbered({{10, "one"}})}}}), h0), n = repo.commit(with(later, {{".gitattributes", {line}}, {"a.js", {numbered({{10, "two"}, {30, "main"}})}}}), h1);
    is(files(o, h1, n), entry("a.js", 1, 1) + "\n  ", "a repository with programs for merges");
    check(!fs::exists(started), "no program of the repository is started for a merge");
    // To see that the ones above can start at all.
    rsu::run_process({"git", "-C", repo.dir.string(), "merge-tree", "--write-tree", "--merge-base=" + h0, o, h1});
    check(fs::exists(started), "git alone starts them");

#ifndef _WIN32
    // A folder with the signs that separate folders in a list.
    const fs::path copy = repo.dir / "a:b\"c\\d";
    fs::create_directories(copy);
    fs::copy(repo.dir / ".git", copy / ".git", fs::copy_options::recursive);
    const auto there = rsu::run_process({exe, "--repo", copy.string(), "--since", o, "--format", "json", h1, n});
    check(there.status == 0 && there.out.find(entry("a.js", 1, 1)) != std::string::npos, "a folder with : and \" in its name, got " + there.err);
#endif
    const fs::path own = repo.dir / "tmp";
    fs::create_directories(own);
    const std::string usual = fs::temp_directory_path().string();
    for (const char* key : {"TMPDIR", "TMP"}) set_env(key, own.string());
    const std::string in_own = files(o, h1, n);
    for (const char* key : {"TMPDIR", "TMP"}) set_env(key, usual);
    check(in_own == entry("a.js", 1, 1) + "\n  " && fs::is_empty(own), "no folder stays among the temporary files");

    Repo ids("versions-long");
    fs::remove_all(ids.dir / ".git");
    ids.git({"init", "-q", "--object-format=sha256"});
    const std::string l0 = ids.commit(start), l1 = ids.commit(later, l0), l2 = ids.commit(with(start, {{"a.js", {numbered({{10, "one"}})}}}), l0), l3 = ids.commit(with(later, {{"a.js", {numbered({{10, "two"}, {30, "main"}})}}}), l1);
    const auto lr = rsu::run_process({exe, "--repo", ids.dir.string(), "--since", l2, "--format", "json", l1, l3});
    check(lr.status == 0 && lr.out.find(entry("a.js", 1, 1)) != std::string::npos, "SHA-256, got " + lr.err);
}

static void no_programs(const std::string& exe) {
    Repo repo("no-programs");
    const std::string before = repo.commit({{"a.js", {"1\n"}}, {"b.txt", {"1\n"}}});
    const std::string after = repo.commit({{"a.js", {"2\n"}}, {"b.txt", {"2\n"}}, {".gitattributes", {"a.js linguist-generated\n*.txt diff=x\n"}}}, before);
    const std::vector<std::string> args{exe, "--repo", repo.dir.string(), before, after};
    const auto want = rsu::run_process(args);
    const std::string started = (repo.dir / "started").generic_string(), script = (repo.dir / "script.sh").generic_string();
    fs::create_directories(repo.dir / "hooks");
    for (const char* name : {"script.sh", "hooks/post-index-change", "hooks/reference-transaction"}) {
        std::ofstream(repo.dir / name, std::ios::binary) << "#!/bin/sh\necho \"$0\" >>'" << started << "'\n";
        fs::permissions(repo.dir / name, fs::perms::owner_all);
    }
    std::ofstream config(repo.dir / ".git" / "config", std::ios::binary | std::ios::app);
    config << "[core]\n\tfsmonitor = " << script << "\n\tpager = " << script << "\n\thooksPath = " << (repo.dir / "hooks").generic_string() << "\n\teditor = " << script
           << "\n[pager]\n\tdiff-tree = " << script << "\n\tcheck-attr = " << script << "\n\tconfig = " << script << "\n[diff]\n\texternal = " << script
           << "\n[diff \"x\"]\n\tcommand = " << script << "\n\ttextconv = " << script << "\n[diff \"default\"]\n\tcommand = " << script << "\n\ttextconv = " << script << "\n";
    config.close();
    const auto r = rsu::run_process(args);
    check(want.status == 1 && r.status == 1 && r.out == want.out && !fs::exists(started), "no program of the repository is started, got " + std::to_string(r.status) + (fs::exists(started) ? ", and one was" : "") + "\n" + r.err);
}

// A clone without all files. Its settings name a program for the download, and nothing may start it.
static void no_download(const std::string& exe) {
    Repo repo("no-download");
    const std::string before = repo.commit({{"a.js", {"1\n"}}, {"b.svg", {"<svg/>\n"}}});
    const std::string after = repo.commit({{"a.js", {"2\n"}}, {"b.svg", {"<svg></svg>\n"}}}, before);
    repo.git({"config", "uploadpack.allowFilter", "true"});
    repo.git({"update-ref", "refs/heads/all", after});
    for (const std::string filter : {"blob:none", "tree:0"}) {
        const fs::path clone = repo.dir / "clone", started = repo.dir / "started";
        fs::remove_all(clone);
        const std::string url = fs::path(repo.dir).generic_string();
        repo.git({"clone", "-q", "--no-checkout", "--filter=" + filter, "file://" + std::string(url[0] == '/' ? "" : "/") + url, clone.generic_string()});
        const auto set = [&](const std::string& key, const std::string& value) { repo.git({"-C", clone.generic_string(), "config", key, value}); };
        set("remote.origin.url", "ssh://nobody@example.invalid/x");
        set("core.sshCommand", "echo >'" + started.generic_string() + "'; false");
        const auto files = [&] {
            std::set<std::string> all;
            for (const auto& f : fs::recursive_directory_iterator(clone / ".git")) all.insert(f.path().generic_string());
            return all;
        };
        const auto had = files();
        const auto r = rsu::run_process({exe, "--repo", clone.generic_string(), before, after});
        check(r.status == 2 && r.err.find("nothing is downloaded here") != std::string::npos && !fs::exists(started) && files() == had,
              "nothing is downloaded with " + filter + ", got " + std::to_string(r.status) + (fs::exists(started) ? ", and a program was started" : "") + "\n" + r.err);
    }
}

static void backslashes() {
    Repo repo("backslashes");
    const auto scan = [&](const std::string& marks, const std::string& file = ".gitattributes", const std::string& old = "\n") -> std::string {
        try {
            std::string all;
            for (const auto& [path, what] : said(repo.scan({{"web\\config.js", {"1\n"}}, {"other/a", {"1\n"}}, {file, {old}}}, {{"web\\config.js", {"2\n"}}, {"other/a", {"2\n"}}, {file, {marks}}}))) all += path + " " + what + "\n";
            return all;
        } catch (const rsu::CheckError& e) {
            return e.what();
        }
    };
#ifdef _WIN32
    const std::string no = "git for Windows takes the \\ in web\\config.js for a folder, so its marks are not known here";
    const std::string open = no, closed = no;
#else
    const std::string open, closed = "web\\config.js generated closed*\n";
#endif
    for (const auto& [marks, want] : {std::pair{"web/*.js linguist-generated\n"s, open}, {"web\\\\config.js linguist-generated\n", closed}}) {
        const std::string got = scan(marks);
        check(got == want, "a backslash in a name with " + marks + "got " + got);
    }
    const std::string below = scan("*.js linguist-generated\n", "web/.gitattributes"), beside = scan("*.js linguist-generated\n", "other/.gitattributes");
    check(below == open, "a backslash in a name, and marks in the folder that it looks like, got " + below);
    const std::string kept = scan("*.js linguist-generated\n", "web/.gitattributes", "*.js linguist-generated\n");
    check(kept == open, "a backslash in a name, and old marks in the folder that it looks like, got " + kept);
    check(beside.empty(), "a backslash in a name, and marks in another folder, got " + beside);
    const auto r = repo.scan({{"web\\config.js", {"1\n"}}}, {{"web\\config.js", {"2\n"}}});
    check(r.items.empty(), "a backslash in a name without marks");
}

#ifdef _WIN32
// Names with letters outside of ASCII in the places where only Windows has another encoding, and a console.
static void windows(const std::string& exe) {
    const auto utf8 = [](const fs::path& p) {
        const std::u8string s = p.generic_u8string();
        return std::string(s.begin(), s.end());
    };
    const std::string name = "\xC3\xBC \xC5\x9F.js";
    Repo repo("windows");
    const std::string before = repo.commit({{name, {"1\n"}}});
    const std::string after = repo.commit({{name, {"2\n"}}, {".gitattributes", {"*.js linguist-generated\n"}}}, before);
    const fs::path letters = repo.dir / fs::path(u8"\u00fc \u015f \u624b");
    fs::create_directories(letters / "tmp");
    repo.git({"clone", "-q", "--no-checkout", repo.dir.generic_string(), utf8(letters / "clone")});
    const auto run = [&](std::vector<std::string> more) {
        more.insert(more.begin(), {exe, "--repo", utf8(letters / "clone")});
        more.insert(more.end(), {before, after});
        return rsu::run_process(more);
    };
    const std::string want = rsu::run_process({exe, "--repo", utf8(repo.dir), before, after}).out;
    check(want.find(name + "  +1 -1\n") != std::string::npos && want.find(".gitattributes, line 1") != std::string::npos, "the report to compare with, got\n" + want);

    const std::wstring usual = fs::temp_directory_path().wstring();
    for (const wchar_t* key : {L"TMP", L"TEMP"}) _wputenv_s(key, (letters / "tmp").c_str());
    auto r = run({});
    for (const wchar_t* key : {L"TMP", L"TEMP"}) _wputenv_s(key, usual.c_str());
    check(r.status == 1 && r.out == want && fs::is_empty(letters / "tmp"), "temporary files in a folder with other letters, got " + std::to_string(r.status) + "\n" + r.out + r.err);

    _wputenv_s(L"GITHUB_STEP_SUMMARY", (letters / "summary.md").c_str());
    r = run({"--format", "github"});
    _wputenv_s(L"GITHUB_STEP_SUMMARY", L"");
    check(r.status == 1 && fs::exists(letters / "summary.md") && fs::file_size(letters / "summary.md") > 100, "a job summary in a folder with other letters, got " + std::to_string(r.status) + "\n" + r.err);

    fs::create_directories(letters / "clone" / ".git" / "info");
    std::ofstream(letters / "clone" / ".git" / "info" / "attributes") << "* linguist-generated\n";
    r = run({});
    check(r.status == 2 && r.err.find("sets linguist-generated on this machine only") != std::string::npos && r.err.find("\xC3\xBC") != std::string::npos, "local marks in a folder with other letters, got " + std::to_string(r.status) + "\n" + r.err);

    // What a console shows, and the exit code. Without a handle the program gets no output at all.
    const auto start = [&](const std::string& last, HANDLE to, DWORD& code) {
        const auto quoted = [](const fs::path& p) { return L"\"" + p.wstring() + L"\" "; };
        std::wstring line = quoted(fs::absolute(exe)) + L"--repo " + quoted(repo.dir) + fs::path(before).wstring() + L" \"" + fs::path(std::u8string(last.begin(), last.end())).wstring() + L"\"";
        STARTUPINFOW si{};
        si.cb = sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = si.hStdError = to;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) return false;
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        return true;
    };
    DWORD code = 0;
    check(start(after, nullptr, code) && code == 2, "without an output, got " + std::to_string(code));

    const bool own = GetConsoleCP() == 0 && AllocConsole();
    const UINT page = GetConsoleOutputCP();
    SetConsoleOutputCP(437);
    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    const auto shown = [&](const std::string& last) -> std::string {
        // A screen of its own, so that nothing is left on the one that somebody looks at.
        const HANDLE screen = CreateConsoleScreenBuffer(GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, CONSOLE_TEXTMODE_BUFFER, nullptr);
        if (screen == INVALID_HANDLE_VALUE) return "no console";
        SetConsoleScreenBufferSize(screen, {200, 300});
        CONSOLE_SCREEN_BUFFER_INFO info{};
        std::wstring all;
        if (start(last, screen, code) && GetConsoleScreenBufferInfo(screen, &info)) {
            for (SHORT y = 0; y <= info.dwCursorPosition.Y; ++y) {
                std::wstring row(size_t(info.dwSize.X), L' ');
                DWORD n = 0;
                ReadConsoleOutputCharacterW(screen, row.data(), DWORD(row.size()), {0, y}, &n);
                all += row.substr(0, row.find_last_not_of(L' ') + 1) + L"\n";
            }
        }
        CloseHandle(screen);
        return utf8(fs::path(all));
    };
    const HANDLE closed = CreateFileW(L"CONOUT$", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
    const DWORD trouble = GetLastError();
    code = 77;
    const bool started = closed != INVALID_HANDLE_VALUE && start(after, closed, code);
    check(started && code == 2, "a console that takes no text, got " + std::to_string(code) + (started ? "" : ", not started, " + std::to_string(trouble)));
    CloseHandle(closed);
    std::string text = shown(after);
    check(code == 1 && text.find("  " + name + "  +1 -1\n") != std::string::npos, "other letters on a console, got " + std::to_string(code) + "\n" + text);
    text = shown(name);
    check(code == 2 && text.find("rsunseen: could not find commit " + name) != std::string::npos, "other letters in an error on a console, got " + std::to_string(code) + "\n" + text);
    SetConsoleOutputCP(page);
    if (own) FreeConsole();
}
#endif

// What stops a check, and what is left behind.
static void stops() {
    Repo repo("stops");
    const auto why = [](const std::function<void()>& f) -> std::string {
        try {
            return f(), "";
        } catch (const rsu::CheckError& e) {
            return e.what();
        }
    };
    const auto is = [](const std::string& got, const std::string& want) { check(got == want, "the reason should be " + want + ", got " + got); };
    const std::string one = repo.commit({{"a", {"1\n"}}}), other = repo.commit({{"b", {"1\n"}}});
    const rsu::Git git(repo.dir.string());
    is(why([&] { git.commit("nope"); }), "could not find commit nope");
    is(why([&] { git.commit("-x"); }), "\"-x\" is not a commit name");
    is(why([&] { git.merge_base(one, other); }), "could not find a commit that is in the history of both");
    is(git.merge_base(one, repo.commit({{"a", {"2\n"}}}, one)), one);
    is(why([&] { git.each_file(std::string(40, '1'), [](const std::string&, const std::string&) {}); }).substr(0, 27), "could not list the files: f");
    is(why([&] { rsu::Git((repo.dir / "nope").string()); }).substr(0, 32), "could not read the repository: f");
    check(rsu::is_binary(std::string(7999, 'x') + '\0') && !rsu::is_binary(std::string(8000, 'x') + '\0'), "a zero byte counts in the first 8,000");

    const fs::path file = repo.dir / ".git" / "info" / "attributes";
    fs::create_directories(file.parent_path());
    const auto local = [&](const std::string& text) { std::ofstream(file, std::ios::binary) << text; };
    for (const std::string s : {"a linguist-generated", "a -linguist-generated", "a !linguist-generated", "a linguist-generated=true"}) {
        local(s + "\n");
        const std::string got = why([&] { rsu::Git(repo.dir.string()); }), end = " sets linguist-generated on this machine only, remove it first";
        check(got.ends_with(end) && got.find("attributes sets") != std::string::npos, s + " in info/attributes, got " + got);
    }
    for (const std::string s : {"a -diff", "* !diff", "*.pdf diff=pdf", "a text binary", "[attr]x -diff", "[attr]binary text", "# a\na\tdiff", "\"a b\"diff", " \"a \\\"b\"-diff"}) {
        local(s + "\n");
        const std::string got = why([&] { rsu::Git(repo.dir.string()); }), end = " on this machine only, remove it first";
        check(got.ends_with(end) && got.find(s.find("binary") == std::string::npos ? "attributes sets diff on" : "attributes sets binary on") != std::string::npos,
              s + " in info/attributes, got " + got);
    }
    local("# a diff linguist-generated\n  # binary\n\ndiff text\nbinary -text\nlinguist-generated merge=ours\n\"a diff \\\" binary \"text\n");
    is(why([&] { rsu::Git(repo.dir.string()); }), "");
    // The macro of this machine would take the place of the one in the repository.
    local("[attr]gen text\n");
    is(why([&] { rsu::Git(repo.dir.string()).marks(repo.commit({{"a", {"1\n"}}, {".gitattributes", {"[attr]gen linguist-generated\n"}}}), {"a"}); }),
       "info/attributes uses gen on this machine only, remove it first");
    const std::string macro = repo.commit({{"a", {"1\n"}}, {".gitattributes", {" [attr]gen linguist-generated\n"}}});
    for (const std::string l : {"a gen\n", "\"a\"gen\n", "\xEF\xBB\xBF[attr]gen text\n"}) {
        local(l);
        is(why([&] { rsu::Git(repo.dir.string()).marks(macro, {"a"}); }), "info/attributes uses gen on this machine only, remove it first");
    }
    local("a merge=ours\n");
    is(why([&] { rsu::Git(repo.dir.string()).marks(repo.commit({{"a", {"1\n"}}, {".gitattributes", {"b c\n[attr]gen linguist-generated\n"}}}), {"a"}); }), "");
    fs::remove(file);

    // Git gets the end of a .gitattributes file from a file of its own.
    const std::string usual = fs::temp_directory_path().string();
    const fs::path own = repo.dir / "tmp";
    fs::create_directories(own);
    for (const char* key : {"TMPDIR", "TMP"}) set_env(key, own.string());
    const auto line = [&] { return repo.scan({{"a", {"1\n"}}}, {{"a", {"2\n"}}, {".gitattributes", {"b text\na linguist-generated\n"}}}).items.at(0).mark_line; };
    const bool used = fs::equivalent(fs::temp_directory_path(), own) && line() == 2;
    check(used && fs::is_empty(own), "no file stays in the folder for temporary files");
    // The folder can be missing or a file, and git runs in another folder than this program.
    const fs::path relative = "rsunseen-test-relative";
    fs::create_directories(relative);
    for (const std::string& folder : {(repo.dir / "nope").string(), (repo.dir / ".git" / "HEAD").string(), relative.string(),
#ifdef __linux__
                                      "/proc"s,  // a folder that takes no files, not even from root
#endif
         }) {
        for (const char* key : {"TMPDIR", "TMP"}) set_env(key, folder);
        const size_t got = line();
        check(got == 2, "the line of a mark when temporary files go to " + folder + ", got " + std::to_string(got));
    }
    check(fs::is_empty(relative), "no file stays in a relative folder");
    fs::remove_all(relative);
    for (const char* key : {"TMPDIR", "TMP"}) set_env(key, usual);

#ifndef _WIN32
    // Another git first in PATH, which only says that it has another version.
    const std::string path = std::getenv("PATH");
    std::string real = rsu::run_process({"sh", "-c", "command -v git"}).out;
    real.pop_back();
    fs::create_directories(repo.dir / "bin");
    std::ofstream(repo.dir / "bin" / "git") << "#!/bin/sh\n[ \"$1\" = --version ] || exec " << real << " \"$@\"\necho \"$RSUNSEEN_TEST_GIT\"\n[ -n \"$RSUNSEEN_TEST_GIT\" ] || echo broken >&2 && [ -n \"$RSUNSEEN_TEST_GIT\" ]\n";
    fs::permissions(repo.dir / "bin" / "git", fs::perms::owner_all);
    set_env("PATH", (repo.dir / "bin").string() + ":" + path);
    const auto version = [&](const std::string& s) { return set_env("RSUNSEEN_TEST_GIT", s), why([&] { rsu::Git(repo.dir.string()); }); };
    for (const std::string s : {"git version 2.41.0", "git version 2.43.0.windows.1", "git version 3.0.0", "git version 2.39.5 (Apple Git-154)", "git version 2.40.9", "git version 1.50.0", "git version x"}) {
        const bool good = s.find(" 2.4") != std::string::npos ? s.find("2.40") == std::string::npos : s.find(" 3.") != std::string::npos;
        is(version(s), good ? "" : "git 2.41 or newer is needed, this is \"" + s + "\"");
    }
    is(version(""), "git is not available: broken");

    // The same with one answer that is cut off or wrong.
    set_env("RSUNSEEN_TEST_ASK", "nothing asks this");
    std::ofstream(repo.dir / "bin" / "git") << "#!/bin/sh\ncase \"$*\" in *\"$RSUNSEEN_TEST_ASK\"*) printf \"$RSUNSEEN_TEST_GIT\"; exit 0;; esac\nexec " << real << " \"$@\"\n";
    const auto broken = [&](const std::string& ask, const std::string& answer, const std::function<void()>& f) { return set_env("RSUNSEEN_TEST_ASK", ask), set_env("RSUNSEEN_TEST_GIT", answer), why(f); };
    const auto open = [&] { rsu::Git(repo.dir.string()); };
    const auto open_folder = [&] { rsu::Git((repo.dir / "tmp").string()); };
    const std::string third = repo.commit({{"b", {"x y z\n"}}});
    const auto changes = [&] { git.changes(one, third); };
    const auto files = [&] { git.each_file(one, [](const std::string&, const std::string&) {}); };
    const std::string unexpected = "git printed something unexpected", id = repo.git({"rev-parse", one + ":a"}), unread = "could not read file " + id;
    const auto blob = [&] { git.blobs({id}); };
    is(broken("nothing asks this", "", [&] { open(), open_folder(), changes(), files(), blob(); }), "");
    for (const std::string s : {"", "\\n"}) {
        is(broken("--git-path", s, open), unexpected);
        is(broken("--show-toplevel", s, open_folder), unexpected);
    }
    for (const std::string s : {"x", ":100644", "x\\0", ":100644 100644 1 1\\0a\\0", ":100644 100644 1 1 M\\0", ":100644 100644 1 1 R100\\0a\\0"}) is(broken("--raw", s, changes), unexpected);
    for (const std::string s : {"", "diff --git a/a b/a\\n", "diff --git a/a b/a\\ndiff --git a/b b/b\\ndiff --git a/c b/c\\n"}) is(broken(" -p ", s, changes), "the diff does not match the list of changes");
    for (const std::string s : {"100644", "100644 blob 1\\0", "a\\t\\0"}) is(broken("ls-tree", s, files), unexpected);
    for (const std::string& s : std::vector<std::string>{"", id, id + " missing\\n", id + " blob 3\\n1\\n", id + " blob 18446744073709551615\\n1\\n\\n", id + " tree 2\\n1\\n\\n", "1" + id.substr(1) + "x blob 2\\n1\\n\\n"}) is(broken("cat-file", s, blob), unread);
    is(broken("--git-path", "x\\n", open), "");
    // The end of a .gitattributes file goes to the usual folder when there is one.
    set_env("TMPDIR", own.string());
    is(broken("core.attributesFile=" + own.string(), "", [&] { repo.scan({{"a", {"1\n"}}}, {{"a", {"2\n"}}, {".gitattributes", {"a linguist-generated\n"}}}); }), "git gave no attributes for a");
    set_env("TMPDIR", usual);
    is(broken("cat-file", id + " blob 2\\n1\\n", blob), "");
    is(broken("--batch-check", "", [&] { git.each({id}, [](const std::string&, const std::string&) {}); }), unread);
    is(broken("check-attr", "a\\0linguist-generated\\0", [&] { git.marks(one, {"a"}); }), unexpected);
    is(broken("check-attr", "b\\0linguist-generated\\0set\\0", [&] { git.marks(one, {"a"}); }), "git gave no attributes for a");
    is(broken("check-attr", "", [&] { git.marks(one, {"a"}); }), "git gave no attributes for a");
    set_env("PATH", path);
#endif
}

static void options(const std::string& exe) {
    Repo repo("options");
    const std::string d = repo.dir.string();
    const auto run = [&](std::vector<std::string> a) {
        a.insert(a.begin(), exe);
        rsu::ProcessResult r = rsu::run_process(a);
        std::erase(r.err, '\r');  // Windows writes one in front of every line end
        return r;
    };
    const auto shows = [](const rsu::ProcessResult& r, int status, const std::string& out, const std::string& err, const std::string& title) {
        check(r.status == status && r.out == out && r.err == err, title + ", got " + std::to_string(r.status) + "\n" + r.out + r.err);
    };
    Tree a, b{{".gitattributes", {"*.js linguist-generated\n"}}};
    for (int i = 10; i < 31; ++i) a[std::to_string(i) + ".js"] = {"// @generated\n1\n"}, b[std::to_string(i) + ".js"] = {"// @generated\n2\n"};
    a["x.js"] = {"1\n"}, b["x.js"] = {"2\n"};
    const std::string base = repo.commit(a), head = repo.commit(b, base), same = repo.commit(a, base);

    const auto help = run({"--help"});
    check(help.status == 0 && help.err.empty() && help.out.rfind("usage: rsunseen [options] <base> <head>\n       rsunseen --audit [options] [<from>] <branch>\n\nLists the changes", 0) == 0, "--help, got\n" + help.out);
    for (const char* s : {"\nkeeps closed or does not show.", "\n  --repo <dir> ", "\n  --format <name> ", "\n  --all ", "\n  --direct ", "\n  --version ", "\n  --help ", "\nexit code: 0 ", "\n           1 a file", "\n           2 the check"})
        check(help.out.find(s) != std::string::npos, "--help has a line that starts with "s + s);
    shows(run({"-h"}), 0, help.out, "", "-h"), shows(run({}), 2, "", help.out, "no commits"), shows(run({base, head, head}), 2, "", help.out, "three commits");
    const auto version = run({"--version"});
    check(version.status == 0 && version.out.rfind("rsunseen ", 0) == 0 && version.out.ends_with(" (Linguist rules "s + rsu::kLinguistVersion + ")\n"), "--version, got " + version.out);
    shows(run({"-x", base, head}), 2, "", "rsunseen: unknown or incomplete option -x\n", "an option that does not exist");
    shows(run({base, head, "--repo"}), 2, "", "rsunseen: unknown or incomplete option --repo\n", "an option without its value");
    shows(run({"--format", "xml", base, head}), 2, "", "rsunseen: unknown format xml\n", "an unknown format");
    shows(run({"--repo", d, "", head}), 2, "", "rsunseen: \"\" is not a commit name\n", "an empty name");

    const auto text = run({"--repo", d, base, head}), all = run({"--repo", d, "--all", base, head}), page = run({"--repo", d, "--format", "github", base, head});
    check(text.status == 1 && text.out.find("\n  and 1 more, use --all to list them\n") != std::string::npos && text.out.find("30.js") == std::string::npos, "20 files, got\n" + text.out);
    check(all.status == 1 && all.out.find("use --all") == std::string::npos && all.out.find("30.js") != std::string::npos, "--all, got\n" + all.out);
    check(page.status == 1 && page.out.find("\n" + all.out) != std::string::npos && page.out.find("::\n::error file=.gitattributes,line=1,") != std::string::npos, "the job log has every file and the errors, got\n" + page.out);
    shows(run({"--repo", d, "--format", "text", base, same}), 0, "rsUnseen: " + base.substr(0, 10) + ".." + same.substr(0, 10) + "\nNo files changed.\n", "", "a change without files");
    const fs::path here = fs::current_path();
    fs::current_path(repo.dir);
    const auto inside = rsu::run_process({fs::absolute(here / exe).string(), base, head});
    fs::current_path(here);
    shows(inside, 1, text.out, "", "the current folder is the repository");
    set_env("GITHUB_STEP_SUMMARY", d);
    const auto lost = run({"--repo", d, "--format", "github", base, head});
    set_env("GITHUB_STEP_SUMMARY", "");
    check(lost.status == 2 && lost.err == "rsunseen: could not write the job summary\n", "a job summary that cannot be written, got " + lost.err);
#ifdef __linux__
    const auto full = rsu::run_process({"sh", "-c", "\"$0\" \"$@\" > /dev/full", exe, "--repo", d, base, head});
    shows(full, 2, "", "rsunseen: could not write the report\n", "a full disk");
#endif
}

// A repository can be reached through a linked folder, be a worktree or a
// submodule, have letters like these in its path, or end too early.
static void places(const std::string& exe) {
    Repo repo("places");
    const std::string before = repo.commit({{"sub/a", {"1\n"}}});
    const std::string after = repo.commit({{"sub/a", {"2\n"}}, {".gitattributes", {"/sub/a linguist-generated\n"}}}, before);
    repo.git({"update-ref", "HEAD", after});
    repo.git({"reset", "-q", "--hard"});
    const auto utf8 = [](const fs::path& p) {
        const std::u8string s = p.generic_u8string();
        return std::string(s.begin(), s.end());
    };
    const auto run = [&](const fs::path& p) { return rsu::run_process({exe, "--repo", utf8(p), before, after}); };
    const std::string want = run(repo.dir).out;
    const auto same = [&](const fs::path& p, const std::string& title) {
        const auto r = run(p);
        check(r.status == 1 && r.out == want, title + ", got " + std::to_string(r.status) + "\n" + r.out + r.err);
    };
    const auto local_marks = [&](const fs::path& p, const fs::path& info, const std::string& title) {
        fs::create_directories(info);
        std::ofstream(info / "attributes") << "* linguist-generated\n";
        check(run(p).status == 2, "local marks are found " + title);
        fs::remove(info / "attributes");
    };
    check(want.find("ERROR: 1 file") != std::string::npos, "the report to compare with, got\n" + want);

    // The folder above the link belongs to another repository.
    Repo other("places-link");
    const fs::path link = other.dir / "link";
#ifdef _WIN32
    const auto made = rsu::run_process({"cmd", "/c", "mklink", "/J", link.string(), (repo.dir / "sub").string()});
    check(made.status == 0, "mklink failed: " + made.out + made.err);
#else
    fs::create_directory_symlink(repo.dir / "sub", link);
#endif
    same(link, "through a linked folder");
    repo.git({"clone", "-q", "--bare", repo.dir.generic_string(), (other.dir / "bare").generic_string()});
    same(other.dir / "bare", "in a bare repository");
    local_marks(link, repo.dir / ".git" / "info", "through a linked folder");
    fs::remove(link);

    const fs::path tree = other.dir / "tree";
    repo.git({"worktree", "add", "-q", "--detach", tree.generic_string(), after});
    same(tree, "in a worktree");
    same(tree / "sub", "in a subfolder of a worktree");
    local_marks(tree / "sub", repo.dir / ".git" / "info", "in a worktree");

    other.git({"-c", "protocol.file.allow=always", "submodule", "--quiet", "add", repo.dir.generic_string(), "mod"});
    same(other.dir / "mod", "in a submodule");
    same(other.dir / "mod" / "sub", "in a subfolder of a submodule");
    local_marks(other.dir / "mod" / "sub", other.dir / ".git" / "modules" / "mod" / "info", "in a submodule");

    const fs::path letters = other.dir / fs::path(u8"\u00fc \u015f \u624b");
    repo.git({"worktree", "add", "-q", "--detach", utf8(letters), after});
    same(letters, "in a folder with other letters");
    same(letters / "sub", "in a subfolder of it");

    // "after" and "before" meet at "mark", but the history of one side ends above it. The
    // merge of an old branch leads to "root", where the file was closed already.
    Repo cut("places-cut");
    const std::string set = "a linguist-generated\n";
    const std::string root = cut.commit({{"a", {"1\n"}}, {".gitattributes", {set}}}), mark = cut.commit({{"a", {"1\n"}}}, root);
    const std::string ours = cut.commit({{"a", {"1\n"}}, {"b", {"1\n"}}}, mark);
    const std::string first = cut.commit({{"a", {"2\n"}}, {".gitattributes", {set}}}, mark);
    const std::string old = cut.commit({{"a", {"1\n"}}, {".gitattributes", {set}}, {"c", {"1\n"}}}, root);
    const std::string merged = cut.git({"commit-tree", first + "^{tree}", "-m", "x", "-p", first, "-p", old});
    const auto compare = [&](const std::string& a, const std::string& b) { return rsu::run_process({exe, "--repo", utf8(cut.dir), a, b}); };
    const auto shallow = [&](const std::string& id) { std::ofstream(cut.dir / ".git" / "shallow", std::ios::binary) << id << "\n"; };
    check(compare(ours, merged).status == 1, "the file is closed by the change");
    shallow(first);
    const auto r = compare(ours, merged);
    check(r.status == 2 && r.err.substr(0, r.err.find_first_of("\r\n")) == "rsunseen: could not find the merge base (a shallow clone needs more history, for example fetch-depth: 0)", "a shallow clone without the merge base, got " + std::to_string(r.status) + "\n" + r.out + r.err);
    const auto nothing = compare(ours, first);
    check(nothing.status == 2 && nothing.err.substr(0, nothing.err.find_first_of("\r\n")) == "rsunseen: could not find the merge base (a shallow clone needs more history, for example fetch-depth: 0)", "a shallow clone without any common commit, got " + nothing.err);
    shallow(mark);
    check(compare(ours, first).status == 1, "a shallow clone that starts at the merge base");
}

// The report is about two commits, not about the folder and the notes of this machine.
static void only_commits(const std::string& exe) {
    Repo repo("commits");
    const std::string d = repo.dir.string();
    const auto run = [&](const std::string& a, const std::string& b) { return rsu::run_process({exe, "--repo", d, a, b}); };
    // In the folder two of them have other bytes than in the commit.
    const std::string set = "*.bat text eol=crlf\n*.u16 text working-tree-encoding=UTF-16LE\n*.txt -diff\n";
    std::string crlf;
    for (int i = 0; i < 40; ++i) crlf += row(i, 20) + "\r\n";
    std::string lf = crlf;
    std::erase(lf, '\r');
    const Tree old{{".gitattributes", {set}}, {"a.bat", {rows(900, 20)}}, {"a.u16", {"1\n2\n"}}, {"a.txt", {crlf}}};
    const std::string before = repo.commit(old);
    const std::string after = repo.commit({{".gitattributes", {set}}, {"a.bat", {rows(901, 20)}}, {"a.u16", {"1\n3\n"}}, {"b.txt", {lf + "1\n"}}}, before);
    repo.git({"update-ref", "HEAD", after});
    repo.git({"reset", "-q", "--hard"});
    // Git trusts the index only when it is newer than the file.
    for (const char* name : {"a.bat", "a.u16"}) fs::last_write_time(repo.dir / name, fs::last_write_time(repo.dir / name) - std::chrono::seconds(10));
    repo.git({"update-index", "-q", "--refresh"});
    const auto nothing = [&](const std::string& title) {
        const auto r = run(before, after);
        check(r.status == 0 && r.out.find("All 3 changed files are open") != std::string::npos, title + ", got " + std::to_string(r.status) + "\n" + r.out + r.err);
    };
    nothing("the files in the folder have other line ends");
    std::ofstream(repo.dir / ".gitattributes", std::ios::binary) << "* -diff\n";
    nothing("another .gitattributes in the folder");

    const std::string blob = repo.git({"rev-parse", after + ":a.bat"}), other = repo.git({"hash-object", "-w", "--stdin"}, "1\n");
    repo.git({"replace", blob, other});
    nothing("a replaced file");
    repo.git({"replace", "-d", blob});
    repo.git({"replace", after, repo.commit({{"z", {"1\n"}}}, before)});
    nothing("a replaced commit");
    repo.git({"replace", "-d", after});
    fs::create_directories(repo.dir / ".git" / "info");
    std::ofstream(repo.dir / ".git" / "info" / "grafts", std::ios::binary) << after << "\n";
    nothing("a commit that lost its parents on this machine");
    fs::remove(repo.dir / ".git" / "info" / "grafts");

    // Two branches that were merged into each other, as in pull request #61. git starts from the newer one.
    const auto step = [&](const std::string& tree, const std::vector<std::string>& parents, int time) {
        set_env("GIT_COMMITTER_DATE", std::to_string(1700000000 + time) + " +0000");
        std::vector<std::string> args{"commit-tree", repo.commit(old, before) + "^{tree}", "-m", tree};
        for (const std::string& p : parents) args.insert(args.end(), {"-p", p});
        const std::string id = repo.git(args);
        set_env("GIT_COMMITTER_DATE", "");
        return id;
    };
    const std::string main = step("main", {before}, 1), feature = step("feature", {before}, 2);
    const std::string main2 = step("main 2", {main, feature}, 3), feature2 = step("feature 2", {feature, main}, 4);
    auto r = run(main2, feature2);
    std::erase(r.err, '\r');  // Windows writes one in front of every line end
    check(r.status == 0 && r.err == "rsunseen: these commits have 2 merge bases, and this starts from " + feature.substr(0, 10) + ". The page of a pull request that is older than one of them can start from another one and list other files.\n" && r.out.find(feature.substr(0, 10)) != std::string::npos,
          "two merge bases, got " + r.out + r.err);
    check(rsu::run_process({exe, "--repo", d, "--format", "github", main2, feature2}).err.empty() && rsu::run_process({exe, "--repo", d, "--direct", main2, feature2}).err.empty() &&
              run(main2, feature).err.empty(),
          "no word about merge bases when it does not matter");
}

static void rules() {
    const std::vector<std::pair<std::string, bool>> paths{
        {"package-lock.json", true}, {"a/pnpm-lock.yaml", true}, {"yarn.lock", false}, {"Gemfile.lock", false},
        {"go.sum", false}, {"Cargo.lock.d/x.c", true}, {"xflake.lock", false}, {"a/flake.lock", true},
        {"node_modules/a/b.js", true}, {"vendor/github.com/a/b.go", true}, {"vendor/modules.txt", false},
        {"a/.idea/x", true}, {"x.idea/x", false}, {"Form1.Designer.cs", true}, {"Designer.cs", false},
        {"public/404.html", false}, {"a.js.map", true}, {".pnp.cjs", true}, {"gradlew", true}, {"mise.lock", true},
        {"mise.dev.lock", true}, {"misex.lock", false}, {"JuliaManifest-v1.10.toml", true}, {"Manifest-v1.toml", false}};
    for (const auto& [p, want] : paths) check(bool(rsu::generated_by_path(p)) == want, "path rule for " + p);

    auto content = [](const std::string& p, const std::string& d) { return bool(rsu::generated_by_content(p, d)); };
    check(content("a.go", "package x\n// Code generated by y\n"), "Go header on line 2");
    check(!content("a.go", " // Code generated by y\n\n"), "indented Go header");
    check(!content("a.go", "// Code generated by y"), "one-line Go file");
    check(content("a.js", std::string(222, 'x') + "\n"), "minified, average 111");
    check(!content("a.js", std::string(221, 'x') + "\n"), "average 110 is not minified");
    check(content("a.cs", "#region x\n// <auto-generated>\n"), "C# comment after #region");
    check(!content("a.cs", "#if X\n// <auto-generated>\n"), "C# comment after #if");
    check(!content("a.cs", "using X;\n// <auto-generated>\n"), "C# comment after code");
    check(content("a.html", "<html>\n<meta name=\"generator\" content=\"groff 1\">\n"), "HTML generator");
    check(!content("a.html", "<html>\n<meta name=\"generator\" content=\"Hugo\">\n"), "other HTML generator");
    check(!content("a.txt", "// Code generated by y\n\n"), "header in a text file");
    check(!content("a.go", ""), "empty file");

    // Linguist looks for line starts and ends in a name, and git allows a line break there.
    for (const auto& [p, want] : std::vector<std::pair<std::string, bool>>{{"a\n.idea/x.js", true}, {"a\nPods/x.js", true}, {"a\nesy.lock", true},
             {"flake.lock\nb", true}, {"x/gradlew\n", true}, {"mise.a\nb.lock", true}, {"mise.a\nb.lock\nc", true}, {"mise.a/b.lock", false},
             {"a.js.map\nb.js", false}, {"a\n.zep.c", false}, {"a.nib\n", false}, {"a\nb.js", false}})
        check(bool(rsu::generated_by_path(p)) == want, "path rule for " + rsu::visible(p));
    check(rsu::has_content_rule("ppport.h\nx") && content("ppport.h\nx", "1\n2\n3\n4\n5\n6\n7\n8\nAutomatically created by Devel::PPPort\n10\n"), "ppport.h and a line break");

    const std::string shown = rsu::visible(rsu::generated_by_content("a.go", "// Code generated " + std::string("\xE6\x89\x8B") + row(1, 178) + std::string("\xE6\x89\x8B") + "\n").text);
    check(shown.size() == 199 && shown.find("\\x") == std::string::npos, "a long line is not cut inside a letter, got " + shown);

    // Pull request #30: 80 letters of two bytes or 50 of three were open, 160 of one byte were closed.
    auto letters = [](const std::string& c, int n) {
        std::string line = "// ", all;
        for (int i = 0; i < n; ++i) line += c;
        for (int i = 0; i < 10; ++i) all += line + "\n";
        return all;
    };
    for (const char* p : {"a.js", "a.css"}) check(!content(p, letters("\xC3\xBC", 80)), "the line length of "s + p + " counts letters, not bytes");
    check(!content("a.js", letters("\xE6\x89\x8B", 50)) && !content("a.js", letters("a", 80)) && content("a.js", letters("a", 160)), "line lengths of #30");
}

// One name for every rule, and the names next to it that no rule takes.
static void generated_names() {
    const auto name = [](const std::string& path, const std::string& want) {
        const auto hit = rsu::generated_by_path(path);
        const std::string got = hit.rule;
        check(got == want && hit.line == 0, "the rule for the name " + rsu::visible(path) + " should be \"" + want + "\", got \"" + got + "\"");
    };
    const std::string hex = "0123456789abcdef", hash = hex + hex + hex + hex;
    const std::vector<std::pair<std::string, std::vector<std::string>>> rules{
        {"Xcode file", {"a.nib", "a.b.nib", ".a.nib", "..a.nib", "a/x.xcworkspacedata", "x.xcuserstate"}},
        {"IntelliJ file", {".idea/x", "x.idea/.idea/y"}},
        {"CocoaPods", {"Pods/a.c", "a/Pods/a.c"}},
        {"Carthage build", {"Carthage/Build/a", "a/Carthage/Build/a"}},
        {"__generated__ directory", {"a__generated__/b"}},
        {"SpecFlow file", {"a.Feature.cs"}},
        {"node_modules", {"xnode_modules/a"}},
        {"Go vendor directory", {"vendor/a.b.org/x", "vendor/a-b.com", "vendor/a--b.com", "vendor/a-b-c.com", "xvendor/a.com", "vendor/a/vendor/b.com", "vendor/0azAZ9.io", "vendor/a.edu", "vendor/a.gov",
                                 "vendor/a.in", "vendor/a.me", "vendor/a.net", "vendor/a.fm"}},
        {"Yarn Plug'n'Play", {"a/.pnp.cjs"}},
        {"Godeps", {"xGodeps/a"}},
        {"Zephir output", {"a.zep.c", "a.zep.h", "a.zep.php"}},
        {"coverage report", {"htmlcov/a", "a/htmlcov/a"}},
        {"source map", {"a.JS.map", "a.css.MAP"}},
        {"Gradle wrapper", {"a/Gradlew", "GRADLEW.bat"}},
        {"Maven wrapper", {"mvnw", "a/MVNW.cmd"}},
        {"secrets baseline", {"a/.secrets.baseline"}},
        {"Julia manifest", {"Manifest.toml", "a/JuliaManifest.toml", "Manifest-v10.9.toml"}},
        {"Pascal type library", {"a_TLB.pas"}},
        {"sqlx query", {".sqlx/query-" + hash + ".json", "a/.sqlx/query-" + hash + ".json"}},
        {"generated .NET file name", {"a.DESIGNER.vb", "a.generated.cs", "a.g.cs", "a.g.i.cs", "TemporaryGeneratedFile_x.cs"}},
        {"MoonBit interface", {"a/pkg.generated.mbti"}},
        {"lock file", {"esy.lock", "a/esy.lock", "a_1.esy.lock", "a/b.esy.lock", "esyxlock", "a/mise.lock", "mise.lock.lock", "a\nmise.lock", "mise.a.lock", "misex/mise.lock"}},
        {"", {".nib", "..nib", "nib", "a.nib/b", "a.NIB", "xPods/a.c", "xCarthage/Build/a", "__generated__", "node_modules", "Godeps", "feature.cs", "vendor/a.co", "vendor/a.ed", "vendor/a.go", "vendor/a.i",
              "vendor/a.m", "vendor/a.ne", "vendor/a.or", "vendor/a.f", "vendor/-a.com", "vendor/a-.com", "vendor/.com", "vendor/a_b.com", "vendor/a/b.com", "vendor/a", "vendor/a-", "vendor/", "vendor/a@com", "x.pnp.cjs",
              ".zep.c", "a.zep.d", "a.zep.ph", "xhtmlcov/a", "a.map", "a.ts.map", "a.js.ma", "gradlew.sh", "mvnw.bat", "x.secrets.baseline", "Manifest-v1.10.1.toml", "Manifest-v.1.toml", "Manifest-v1..toml",
              "Manifest-1.10.toml", "Manifest-va.1.toml", "Manifest-v1.a.toml", "xManifest.toml", "ManifestA.toml", "Manifest.tom", "Manifest1toml", "Manifes.toml", "Manifest.xtoml", "atlb.pas", "x.sqlx/query-" + hash + ".json", ".sqlx/query-" + hash + "0.json",
              ".sqlx/query-" + hash.substr(1) + ".json", ".sqlx/query-" + hash.substr(1) + "g.json", ".sqlx/query-" + hash.substr(1) + "A.json", ".sqlx/query_" + hash + ".json", ".sqlx/query-" + hash + "_json", "a.g.i", "a.i.cs", "ag.cs", "designer.vb",
              "a.designer.c", "generated.cs", "temporary.cs", "xpkg.generated.mbti", ".esy.lock", "a-b.esy.lock", "a.b.esy.lock", "xesy.lock", "sy.lock", "esy.loc", "esy.locks", "a/.esy.lock",
              "mise..lock", "mise.lockx", "xmise.lock", "mise/.lock", "mise.a", "mise.loc", "misx.lock", "misex/misx.lock", "mise.locx", "mise.lock.locx", "ab-esy.lock", "JulixManifest.toml", "Manifesx.toml", "Manifest-x1.10.toml", "Manifest991.10.toml", ".sqlx/query-" + hash.substr(1) + "Z.json",
              ".ideas/x", "Podsx/a", "a/Podsx/a", "Carthage/Buildx/a", ".pnpx/a", "htmlcovx/a", "TemporaryGeneratedFile.cs"}}};
    for (const auto& [rule, names] : rules)
        for (const std::string& p : names) name(p, rule);
    // Linguist looks for the first group anywhere in a path, and takes the others only as a whole name.
    for (const std::string n : {"composer.lock", "Cargo.lock", "Cargo.toml.orig", "deno.lock", "Gopkg.lock", "glide.lock", "Package.resolved", "poetry.lock", "pdm.lock", "uv.lock", "pixi.lock",
                                "npm-shrinkwrap.json", "package-lock.json", "pnpm-lock.yaml", "Pipfile.lock"})
        name("x" + n + "x/y", "lock file"), name(n.substr(0, n.size() - 1), ""), name(n.substr(1), "");
    for (const std::string n : {"flake.lock", "MODULE.bazel.lock", "bun.lock", "bun.lockb", "apm.lock.yaml", ".terraform.lock.hcl"})
        name("a/" + n, "lock file"), name("x" + n, ""), name(n + "x", "");
}

// The same for what a file says. The number is the line that the report names.
static void generated_text() {
    const auto lines = [](int count, const std::string& text) { return std::string(size_t(count) - 1, '\n') + text; };
    const auto line = [](int count, const std::string& text) { return std::string(size_t(count) - 1, '\n') + text + "\n"; };
    const auto coffee = [](const std::string& text) { return "(function() {\n" + text + "\n}).call(this);\n"; };
    const auto gone = [](const std::string& s) { return s.substr(0, s.size() - 1); };
    const auto text = [](const std::string& path, const std::string& data, const std::string& want) {
        const auto hit = rsu::generated_by_content(path, data);
        const std::string got = hit ? hit.rule + ":"s + std::to_string(hit.line) : "";
        check(got == want, "the rule for the text of " + path + " should be \"" + want + "\", got \"" + got + "\" for\n" + data);
    };
    // Every ending, the first line that is too far down, and a text without its last letter.
    const auto near_top = [&](const std::vector<std::string>& paths, int last, const std::string& say, const std::string& rule) {
        for (const std::string& p : paths) text(p, line(last, say), rule + ":" + std::to_string(last));
        text(paths[0], line(last + 1, say), ""), text(paths[0], line(1, gone(say)), ""), text("a.txt", line(1, say), "");
    };
    near_top({"a.go"}, 40, "// Code generated ", "Go generated header");
    near_top({"a.proto"}, 20, "This file was autogenerated by go-to-protobuf", "go-to-protobuf header");
    near_top({"a.py", "a.java", "a.h", "a.cc", "a.cpp", "a.m", "a.rb", "a.php"}, 3, "Generated by the protocol buffer compiler.  DO NOT EDIT!", "protocol buffer code");
    near_top({"a.rb"}, 3, "Code generated by protoc-gen-twirp_ruby, DO NOT EDIT.", "Twirp code");
    near_top({"a.rb", "a.py", "a.go", "a.js", "a.m", "a.java", "a.h", "a.cc", "a.cpp", "a.php"}, 6, "Autogenerated by Thrift Compiler", "Thrift code");
    near_top({"a.html", "a.HTM", "a.xhtml"}, 2, "<!-- Generated by pkgdown: do not edit by hand -->", "pkgdown page");
    near_top({"a.html", "a.HTM", "a.xhtml"}, 31, "<!-- Generated by Doxygen 1.9.1 -->", "Doxygen page");
    near_top({"a.dart"}, 3, "// Generated code. Do not modify", "Dart generated header");
    near_top({"a.dsp", "a.DSP"}, 3, "# Microsoft Developer Studio Generated Build File", "Visual Studio 6 project");
    near_top({"a.js", "a.py", "a.lua", "a.cpp", "a.h", "a.java", "a.cs", "a.php"}, 3, "Generated by Haxe", "Haxe output");
    near_top({"a.java", "a.JAVA"}, 2, "This file is generated by jOOQ.", "jOOQ code");
    // Some rules want a second line, even an empty one.
    for (const auto& [p, say, rule] : std::vector<std::array<std::string, 3>>{{"a.go", "// Code generated ", "Go generated header"}, {"a.proto", "This file was autogenerated by go-to-protobuf", "go-to-protobuf header"},
             {"a.py", "Generated by the protocol buffer compiler.  DO NOT EDIT!", "protocol buffer code"}, {"a.rb", "Code generated by protoc-gen-twirp_ruby DO NOT EDIT.", "Twirp code"}, {"a.dart", "Generated code; do not modify", "Dart generated header"}})
        text(p, say, ""), text(p, say + "\n", rule + ":1");
    text("a.rb", "Code generated by protoc-gen-twirp_rub, DO NOT EDIT.\n", "");
    text("a.js", std::string(222, 'x') + "\n", "minified file:0");
    text("a.go", "\t// Code generated by x\n", "");

    // One line only, and it has to be there.
    const auto only = [&](const std::vector<std::string>& paths, int at, const std::string& say, const std::string& rest, const std::string& rule) {
        for (const std::string& p : paths) text(p, lines(at, say + rest), rule + ":" + std::to_string(at));
        text(paths[0], lines(at + 1, say + rest), ""), text(paths[0], lines(at, gone(say) + rest), ""), text("a.txt", lines(at, say + rest), "");
        if (at > 1) text(paths[0], lines(at - 1, say + "\n" + rest), "");
        if (!rest.empty()) text(paths[0], lines(at, say + gone(rest)), "");
    };
    only({"a.js"}, 6, "GENERATED CODE -- DO NOT EDIT!", "\n", "protocol buffer code");
    only({"a.js"}, 1, "/* parser generated by jison ", "\n", "Jison parser");
    only({"a.js"}, 1, "/* generated by jison-lex ", "\n", "Jison parser");
    only({"a.js"}, 1, "// Generated by ", "", "CoffeeScript output");
    only({"a.c", "a.cpp"}, 1, "/* Generated by Cython", "\n", "Cython output");
    only({"a.ts"}, 1, "// Code generated by protoc-gen-ts_proto. DO NOT EDIT.", "\n\n\n\n", "protocol buffer code");
    only({"a.mod"}, 1, "PCBNEW-LibModule-V", "\n", "module file");
    only({"a.mod"}, 1, "GFORTRAN module version '", "\n", "module file");
    only({"a.meta"}, 1, "fileFormatVersion: ", "\n", "Unity meta file");
    only({"a.rb"}, 3, "# This file is automatically generated by Racc", "", "Racc parser");
    only({"a.java"}, 1, "/* The following code was generated by JFlex ", "\n", "JFlex lexer");
    only({"a.java"}, 1, "// This is a generated file. Not intended for manual editing.", "\n", "Grammar-Kit parser");
    only({"a.Rd"}, 1, "% Generated by roxygen2: do not edit by hand", "\n", "roxygen2 page");
    only({"a.html", "a.HTM", "a.xhtml"}, 3, "<!-- This is an automatically generated file.", "", "generated page");
    only({"a.cpp", "a.hpp", "a.h", "a.cc"}, 1, "// Generated by the gRPC", "\n", "gRPC code");
    only({"a.py"}, 1, "# Generated by the gRPC Python", "\n", "gRPC code");
    only({"ppport.h", "a/xppport.h"}, 9, "Automatically created by Devel::PPPort", "\n\n", "ppport.h");
    only({"a.frm", "a.FRM"}, 1, "TYPE=VIEW", "", "MySQL view");
    only({"a.g"}, 2, "generated by Xtest", "\n", "ANTLR output");
    only({"a.h"}, 1, "/* DO NOT EDIT THIS FILE - it is machine generated */", "\n#include <jni.h>\n", "JNI header");
    only({"a.map", "a.MAP"}, 1, "/** Begin line maps. **/{", "", "source map");
    only({"a.map"}, 1, "{\"version\":3,", "", "source map");
    only({"a.map"}, 1, "{\"version\":09,", "", "source map");
    text("a.map", "{\"version\":,", ""), text("a.map", "{\"version\":a,", "");
    text("a.h", "/* DO NOT EDIT THIS FILE - it is machine generated */\n#include <jni.>\n", ""), text("a.h", "/* DO NOT EDIT THIS FILE - it is machine generated */\n#include <jni.h\"\n", "");
    text("a.yml", "\n\nrecorded_with: VCR\n", "VCR cassette:3"), text("a.yml", "\nrecorded_with: VCR 1\n", "VCR cassette:2");
    for (const char* t : {"\nrecorded_with: VCR\n\n", "\n\nrecorded_with: VCR", "recorded_with: VCR\n", "\nrecorded_with: VC\n"}) text("a.yml", t, "");
    text("a.rb", "\n\n # This file is automatically generated by Racc", "");
    text("a.rbi", "# typed:\n\n# DO NOT EDIT MANUALLY\n\n# Please run `bin/tapioca", "Tapioca file:3");
    text("a.RBI", "# typed:\n\n# DO NOT EDIT MANUALLY\n\n# Please instead update this file by running `bin/tapioca\n", "Tapioca file:3");
    for (const char* t : {"# typed\n\n# DO NOT EDIT MANUALLY\n\n# Please run `bin/tapioca", "# typed:\n\n# DO NOT EDIT MANUALL\n\n# Please run `bin/tapioca", "# typed:\n\n# DO NOT EDIT MANUALLY\n\n# Please run `bin/tapioc",
                          "# typed:\n\n# DO NOT EDIT MANUALLY\n\n# Please instead update this file by running `bin/tapioc", "# typed:\n# DO NOT EDIT MANUALLY\n\n\n# Please run `bin/tapioca",
                          "# typed:\n\n# DO NOT EDIT MANUALLY\n# Please run `bin/tapioca\n", "# typed:\n\n# DO NOT EDIT MANUALLY\n"})
        text("a.rbi", t, "");

    // The end of a JavaScript or CSS file.
    for (const std::string t : {"//# sourceMappingURL=a", "//@ sourceMappingURL=a", "/*# sourceMappingURL=a */", "//# sourceURL", "x sourceURL="}) {
        for (const char* p : {"a.js", "a.css", "a.JS"}) text(p, t, "source map comment:1"), text(p, "x\n\n" + t + "\n", "source map comment:3");
        text("a.js", t + "\n\n", ""), text("a.ts", t, "");
    }
    for (const char* t : {"//! sourceMappingURL=a", "/x# sourceMappingURL=a", "x/# sourceMappingURL=a", " //# sourceMappingURL=a", "//#  sourceMappingURL=a", "//# sourceMappingUR", "//# sourceUR", "x sourceURL", "//#", "/", ""})
        text("a.js", t, "");

    // CoffeeScript, with three points for its helper names.
    const std::string rule = "CoffeeScript output:1";
    for (const std::string w : {"_fn", "_i", "_len", "_ref", "_results"}) {
        text("a.js", coffee("var " + w + w + "\nvar " + w), rule), text("a.js", coffee("var " + w + " " + w), "");
        text("a.js", coffee("var " + gone(w) + " " + gone(w) + " " + gone(w)), "");
    }
    for (const std::string w : {"__bind", "__extends", "__hasProp", "__indexOf", "__slice"}) text("a.js", coffee("var " + w), rule), text("a.js", coffee("var " + gone(w)), "");
    const std::string three = "var _i, _len, _ref;";
    text("a.js", coffee("var x_i, y_i, z_i"), rule), text("a.js", coffee("var\t_i, _len, _ref;"), "");
    text("a.js", coffee(three), rule), text("a.JS", coffee(three), ""), text("a.js", coffee("let _i, _len, _ref;"), "");
    text("a.js", " " + coffee(three), ""), text("a.js", coffee(three) + "\n", ""), text("a.js", coffee(three) + "x", ""), text("a.js", "(function() {" + three, "");
    text("a.js", "(function() {\n" + three + "\n}).call(that);\n", "");

    // PEG.js, in the first comment with stars.
    for (const std::string t : {"/* Generated by PEG.js", "/** Generated by PEG.js */", "// x\n/* a * b\n * xGenerated by PEG.js */", "\n\n\n\n/*Generated by PEG.js", "/x/* Generated by PEG.js", "a/* Generated by PEGxjs", "/* a **/ Generated by PEG.js", "aaa*/ /* Generated by PEG.js"})
        text("a.js", t, "PEG.js parser:1"), text("a.ts", t, "");
    for (const char* t : {"\n\n\n\n\n/*Generated by PEG.js", "/* a */ Generated by PEG.js", "Generated by PEG.js", "/* Generated by PEG.j", "/* Generated by PEG.jx", "/* Generated by PEx.js", "//* Generated by PEG.js", "/", "/*", "/**"}) text("a.js", t, "");

    const std::string xml = "<?xml?>\n<doc>\n<assembly>\n";
    text("a.xml", xml + "</doc>\n", ".NET documentation:2"), text("a.XML", "\n<doc>\n<assembly></doc>\n", ".NET documentation:2");
    for (const std::string& t : {xml, xml + "</doc>", xml + "</doc>\n\n", "<doc>\n<assembly>\n</doc>\n"s, "\n<doc>\nassembly\n</doc>\n"s, "\n\n<assembly>\n</doc>\n"s, "\n<doc></doc>\n<assembly>"s, "\n<doc \n<assembly>\n</doc>\n"s, "\n<doc>\n<assembly \n</doc>\n"s, "\n<doc>\n<assembly>\n</doc \n"s}) text("a.xml", t, "");

    for (const char* p : {"a.ps", "a.eps", "a.pfa"}) text(p, "currentfile eexec\n", "PostScript font data:0"), text(p, "%%Creator: draw", "PostScript creator:1");
    for (const char* t : {" \n x\n \tcurrentfile eexec ", "x currentfile eexec \ncurrentfile eexec \n", "  currentfile eexec\t", "/sfnts [\n<", "x\n/sfnts \t[ <", "/sfnts x\n/sfnts [ <"}) text("a.ps", t, "PostScript font data:0");
    for (const char* t : {"currentfile eexec", "currentfile eexecx", "x currentfile eexec ", "/sfnts[ <", "/sfnts [<", "/sfnts [x<", "/sfnts ( <", "/sfnts [ x", "/sfnts [ ", "/sfnts ", "/sfnts", "x /sfnts [ <"}) text("a.ps", t, "");
    for (const std::string w : {"draw", "mpage", "ImageMagick", "inkscape", "MATLAB", "PCBNEW", "pnmtops", "(Unknown)", "Serif Affinity", "Filterimage -tops"})
        text("a.ps", "%%Creator: " + w, "PostScript creator:1"), text("a.ps", "%%Creator: " + gone(w), "");
    text("a.ps", lines(10, "%%Creator: 0"), "PostScript creator:10"), text("a.ps", lines(11, "%%Creator: 0"), ""), text("a.ps", "%%Creator: x9", "PostScript creator:1");
    text("a.ps", "%%Creator: x\n%%Creator: 1", ""), text("a.ps", " %%Creator: 1", ""), text("a.ps", "%%Creator:1", ""), text("a.txt", "%%Creator: 1", "");
    text("a.ps", "%%Creator: EAGLE\n\n\n\n%%Title: EAGLE Drawing x", "PostScript creator:5"), text("a.ps", "%%Title: EAGLE Drawing x\n%%Creator: EAGLE", "PostScript creator:1"), text("a.ps", "%%Creator: EAGLE\n\n\n\n\n%%Title: EAGLE Drawing x", "");
    text("a.ps", "%%Creator: EAGLE", ""), text("a.ps", "%%Creator: EAGL\n%%Title: EAGLE Drawing x", ""), text("a.ps", "%%Creator: EAGLE\n%%Title: EAGLE Drawing", "");

    // C# and Visual Basic, above the first code.
    const std::string net = "auto-generated comment:", mark = "// <auto-generated>", quote = "' <autogenerated>";
    for (const auto& [t, at] : std::vector<std::pair<std::string, int>>{{mark, 1}, {"// <autogenerated", 1}, {"/* x\n<auto-generated */", 2}, {"/* <auto-generated", 1}, {"\xEF\xBB\xBF" + mark, 1}, {"/* x */" + mark, 1}, {" \n// x\n" + mark, 3},
             {"//x\r" + mark, 1}, {"#ifx\n" + mark, 2}, {"#\n" + mark, 2}, {"# end\n" + mark, 2}, {"#endx if\n" + mark, 2}, {"#end \n" + mark, 2}, {"#end x\n" + mark, 2}, {"#end ifx\n" + mark, 2}, {"/*/ x */" + mark, 1}, {"# \tregion\r\n" + mark, 2},
             {"// x\n\xEF\xBB\xBF" + mark, 2}, {"#abc if\n" + mark, 2}, {"#enx if\n" + mark, 2}, {"/* x * <auto-generated */", 1}, {"/* x */ " + mark, 1}, {"// <autogenerate\n// <autogenerated>", 2}, {"// <auto-generate\n" + mark, 2}})
        text("a.cs", t, net + std::to_string(at)), text("a.txt", t, "");
    for (const std::string t : {"#if\n", "# IF x\n", "#elif x\n", "#else\n", "#endif\n", "#end if\n", "#End \t If\n", "#end\tif x\n", "#if-x\n", "x", "/ ", "' x\n", "rem x\n", "/* x */ x\n", "//x\rx ", "/**/x */ "}) text("a.cs", t + mark, "");
    text("a.cs", std::string(40, '\n') + "// x\nx <auto-generated>", "");
    text("a.cs", "// <auto-generate", ""), text("a.cs", "// <autogenerate", ""), text("a.cs", "", ""), text("a.CS", mark, net + "1"), text("a.cs", "#", "");
    for (const auto& [t, at] : std::vector<std::pair<std::string, int>>{{quote, 1}, {"' x\n" + quote, 2}, {"REM <autogenerated", 1}, {"rem\t<autogenerated", 1}, {"Rem\n" + quote, 2}, {"Rem\r\n" + quote, 2}, {"#Region\n" + quote, 2}}) text("a.VB", t, net + std::to_string(at));
    for (const std::string& t : {mark, "remx <autogenerated"s, "rem"s, "re <autogenerated"s, "x\n" + quote, "\"" + quote}) text("a.vb", t, "");

    // HTML, with what Linguist takes for the attributes of a tag.
    const auto meta = [&](const std::string& attributes, bool want) { text("a.html", "<meta " + attributes + ">\n", want ? "HTML generator tag:0" : ""); };
    for (const char* a : {"name=generator content=groff", "content='groff' name='generator'", "NAME = \"Generator\" Value = \"GROFF 1.2\"", "name=generator content=groff/", "name=generator content=groff /", "\tname=generator\ncontent=groff",
                          "x name=generator y=z content=groff", "name=x name=generator content=groff", "name='' name=generator content=groff", "name=generator value=x content=groff", "name=generator content=x value=groff", "name= generator content= 'groff'",
                          "name=generator content='org \t mode'", "name=generator content='org mode 9'", "name='generator'content=x content=groff",
                          "content=groff name=generator/", "content='' name='generator' content=groff", "name=generator content=groff content=''", "name=generator\"x content=groff", "name=generator'x content=groff", "name=generator content='groff name=x'"})
        meta(a, true);
    for (const char* a : {"name=generator", "content=groff", "name=generators content=groff", "name=generator content=x", "name=generator content='groff", "name=generator content=", "name=generator content", "name=generator xcontent=groff",
                          "xname=generator content=groff", "name=generator content=''", "name=generator content='orgmode'", "name=generator content='org-mode'", "name=generator content='org modes'", "name=generator content='org'", "name=generator contentx=groff",
                          "name=generator content=groff content='x'", "abcd=generator content=groff", "name:generator content=groff", "name=generator content='orx mode'", "name=generator content='org modx'"})
        meta(a, false);
    // Ruby's strip takes zero bytes and spaces away from both ends. Further in, a zero byte belongs to the word next to it.
    for (const std::string& s : {"\0name=generator content=groff"s, "\0\t\0 \0name=generator content=groff"s, "content=groff name=generator\0"s, "content=groff name=generator \0\t\0"s, "content=groff name=generator\0 /"s, "content=groff name=generator\0 "s, "content=groff name=generator\0/"s}) meta(s, true);
    for (const std::string& s : {"content=groff x\0name=generator"s, "content=groff name=generator\0 x"s, "content=groff name=generator//"s}) meta(s, false);
    for (const std::string w : {"jlatex2html", "latex2html", "groff", "makeinfo", "texi2html", "ronn"})
        meta("name=generator content=" + w, true), meta("name=generator content=" + w + ":", true), meta("name=generator content=" + w + "_", false), meta("name=generator content=" + gone(w), false);
    const std::string tag = "<meta name=generator content=groff>";
    text("a.html", lines(31, tag), "HTML generator tag:0"), text("a.html", lines(32, tag), ""), text("a.html", tag, ""), text("a.html", "<metax>\n<meta name=x>" + tag, "HTML generator tag:0");
    text("a.html", "<meta name=generator content=groff\n", ""), text("a.html", "<metaname=generator content=groff>\n", ""), text("a.html", "<meta\n", "");
    // Each tag ends at the next >, also when there is another <meta before it. Looking from every <meta took minutes.
    text("a.html", "<meta <meta name=generator content=groff>\n", "HTML generator tag:0"), text("a.html", "<meta name=generator <meta content=groff>\n", "HTML generator tag:0");
    text("a.html", "<meta name=generator><meta content=groff>\n", ""), text("a.html", "<meta x=\"<meta name=generator content=groff>\n", "HTML generator tag:0");
    std::string many_tags;
    for (int i = 0; i < 85000; ++i) many_tags += "<meta ";
    const auto start = std::chrono::steady_clock::now();
    text("a.html", many_tags + ">\n", ""), text("a.html", many_tags + "name=generator content=groff>\n", "HTML generator tag:0");
    check(std::chrono::steady_clock::now() - start < std::chrono::seconds(20), "85,000 tags without an end take too long");
    text("a.html", "<metx name=generator content=groff>\n", ""), text("a.html", "<meta x><metx name=generator content=groff>\n", ""), text("a.html", lines(30, "<meta name=generator> content=groff>"), "");
    for (const char* t : {"<!--\t Generated  by Doxygen 1 -->\n", "<!--Generated by Doxygen 1 -->\n", "<!-- Generated by Doxygen -->\n", "<!-- Generated by Doxygen1 -->\n", "<!-- Generated by Doxygen 1 x -->\n", "<!-- Generated by Doxyge 1 -->\n", "<!-- Generated by Doxygen x-->\n", "<!-x Generated by Doxygen 1 -->\n", "<!-- <!-x Generated by Doxygen 1 -->\n", "<!--xGenerated by Doxygen 1 -->\n"}) text("a.html", t, "");
    text("a.html", "<!-- x <!-- \tgenerated by doxygen  9-->\n", "Doxygen page:1"), text("a.html", "<!-- Generated by pkgdown: do not edit by hand -->", "");
    for (const std::string page : {"400", "404", "406-unsupported-browser", "422", "500"}) {
        const std::string says = "x\n<!-- This file lives in public/" + page + ".html -->";
        for (const std::string folder : {"", "a/"}) text(folder + "public/" + page + ".html", says, "Rails error page:2");
        text("apublic/" + page + ".html", says, ""), text("public/" + page + ".htm", says, ""), text("public/401.html", says, ""), text("public/" + page + ".html", "x", ""), text("public/" + page + ".html", gone(says), "");
    }

    // Between the two halves stand two or three characters that are no letters.
    for (const char* t : {"generated code. do not modify", "generated code--do not modify", "generated code.. do not modify", "GENERATED CODE\xC2\xB7\xC2\xB7\xC2\xB7" "DO NOT MODIFY", "generated code generated code; do not modify"}) text("a.dart", t + "\n"s, "Dart generated header:1");
    for (const char* t : {"generated code do not modify", "generated code... do not modify", "generated code_ do not modify", "generated code\xC2\xB7\xC2\xB7\xC2\xB7\xC2\xB7" "do not modify", "generated code a do not modify", "generated code", "generated code. do not"}) text("a.dart", t + "\n"s, "");

    for (const char* p : {"a.yy", "a.yyp"}) for (const char* t : {"{\n\n\n", " \n\t\n[\n", "1.0.9x|{\n\n\n", "9.9.0 x |{\n\n\n"}) text(p, t, "GameMaker file:1");
    for (const char* t : {"{\n\n", "\n\n\n{", "x{\n\n\n", "1.0.0|{\n\n\n", "x.0.0x|{\n\n\n", "1x0.0x|{\n\n\n", "1.x.0x|{\n\n\n", "1.0x0x|{\n\n\n", "1.0.xx|{\n\n\n", "1.0.0x|\n\n\n", "1.0.0\n\n\n", "\n\n\n"}) text("a.yy", t, "");

    for (const char* p : {"a.c", "a.h"}) for (const char* t : {"/* GIMP RGB C-Source image dump (a.c) */", "/* GIMP R-9 C-Source image dump ( C-Source image dump (a.c) */", "/*  GIMP header image file format (RGB): a.h  */", "/*  GIMP header image file format (R-9 a): .h.h  */", "/* GIMP R C-Source image dump (a.c) */", "/* GIMP abcdefghijklmnopqrstuvwxyz0123456789 C-Source image dump (a.c) */"}) text(p, t, "GIMP image:1");
    for (const char* t : {"/* GIMP  C-Source image dump (a.c) */", "/* GIMP R_ C-Source image dump (a.c) */", "/* GIMP RGB C-Source image dump (.c) */", "/* GIMP RGB C-Source image dump (a.c) *", "/*  GIMP header image file format (): a.h  */", "/*  GIMP header image file format (R_): a.h  */",
                          "/*  GIMP header image file format (RGB):ab.h  */", "/*  GIMP header image file format (RGB): .h  */", "/*  GIMP header image file format (RGB): a.h  *", "/*  GIMP header image file format (RGB"}) text("a.c", t, "");
    text("a.cpp", "/* GIMP RGB C-Source image dump (a.c) */", ""), text("a.c", "\n/* GIMP RGB C-Source image dump (a.c) */", "");

    for (const std::string e : {".js", ".css", ".map", ".xml", ".cs", ".vb", ".ps", ".eps", ".pfa", ".go", ".proto", ".py", ".java", ".h", ".cc", ".cpp", ".m", ".rb", ".php", ".ts", ".yml", ".g", ".c", ".mod", ".meta", ".Rd", ".hpp", ".dart",
                                ".yy", ".yyp", ".dsp", ".lua", ".html", ".HTM", ".xhtml", ".rbi", ".frm"})
        check(rsu::has_content_rule("a" + e), "the text of " + e + " files is looked at");
    check(!rsu::has_content_rule("a.txt") && !rsu::has_content_rule("a.js/b") && !rsu::has_content_rule("xpport.h\nx"), "other files are not read");
    check(rsu::generated_by_content("a.go", "\n// Code generated by x \t\r\n").text == "// Code generated by x", "the report shows the line without spaces at its end");
    check(rsu::generated_by_content("a.go", "// Code generated " + std::string(300, 'x') + "\n").text.size() == 200, "and no more than 200 letters of it");
    check(rsu::generated_by_content("a.js", std::string(222, 'x') + "\n").text == "average line is 111 characters", "the report says how long the lines are");
}

// Whole reports, without a repository.
static void reports() {
    using rsu::Kind, rsu::Shown;
    const auto same = [](const std::string& got, const std::string& want, const std::string& title) { check(got == want, title + ", got\n" + got); };
    const auto item = [](Kind kind, Shown shown, const std::string& path, long added, long removed, const std::string& proof) {
        rsu::Item i{kind, shown, path, "", added, removed, proof};
        return i;
    };
    const auto report = [](const std::vector<rsu::Item>& items, size_t files) {
        rsu::Report r;
        r.base = "0123456789abcdef", r.head = "fedcba9876543210", r.files = files, r.unseen_files = items.size(), r.items = items;
        return r;
    };
    // The two lines for new readers have checks of their own, so the others leave them out.
    const std::string means = "\"Closed\" means that the page shows a button or a short message, and not the change.\n", see = "git diff 0123456789 fedcba9876 -- <file>";
    const auto brief = [&](std::string s) {
        for (const std::string& line : {means, "\nTo see one of these changes: " + see + "\n", "\nTo see one of these changes in a clone: `" + see + "`\n"})
            if (const size_t p = s.find(line); p != std::string::npos) s.erase(p - (s[0] == '#' && line == means), line.size() + (s[0] == '#' && line == means));
        return s;
    };
    const std::string top = "rsUnseen: 0123456789..fedcba9876\n", open = " open on the page, going by the rules this tool knows.\n", unseen = " something the page does not show, or may not show.\n";
    same(rsu::text_report(report({}, 0), false), top + "No files changed.\n", "a report about nothing");
    same(rsu::text_report(report({}, 1), false), top + "The only changed file is" + open, "one open file");
    same(rsu::text_report(report({}, 2), false), top + "All 2 changed files are" + open, "two open files");
    same(rsu::text_report(report({}, 3000), false), top + "All 3000 changed files are" + open, "as many files as the page lists");
    const std::string many = "The page lists the first 3,000 files. This pull request has 3001.\n";
    same(brief(rsu::text_report(report({}, 3001), false)), top + "All 3001 changed files are" + open + many, "one file more than the page lists");
    same(brief(rsu::markdown_report(report({}, 3001))), "### rsUnseen\n\nAll 3001 changed files are" + open + "\n" + many, "the same in the job summary");
    same(rsu::json_report(report({}, 0)), "{\n  \"base\": \"0123456789abcdef\",\n  \"head\": \"fedcba9876543210\",\n  \"files\": 0,\n  \"unseen_files\": 0,\n  \"errors\": 0,\n  \"items\": []\n}\n", "json about nothing");
    same(rsu::annotations(report({}, 1)), "", "no errors");

    // Every group, with the counts where there are lines to count.
    std::vector<rsu::Item> all{item(Kind::PastLimit, Shown::Closed, "a", 1, 2, "p1"), item(Kind::Deleted, Shown::Closed, "b", 0, 0, "p2"), item(Kind::FileType, Shown::Partly, "c", 1, 0, "p3"),
                               item(Kind::Executable, Shown::Partly, "d", 0, 0, "p4"), item(Kind::Submodule, Shown::Partly, "e", 1, 1, "p5"), item(Kind::Picture, Shown::Partly, "f", 0, 3, "p6"),
                               item(Kind::Binary, Shown::Closed, "g", 1, 1, "p7"), item(Kind::Large, Shown::MayClose, "h", 1, 1, "p8"), item(Kind::Large, Shown::Closed, "i", 1, 1, "p9"),
                               item(Kind::Generated, Shown::Closed, "j", 1, 1, "p10"), item(Kind::Symlink, Shown::Partly, "k", 1, 0, "p11"), item(Kind::Lfs, Shown::Partly, "l", 2, 2, "p12"), item(Kind::Characters, Shown::Partly, "m", 3, 2, "p13")};
    all[9].old_path = "old\n";
    same(brief(rsu::text_report(report(all, 14), false)),
         top + "13 of 14 changed files have" + unseen +
             "\nClosed as generated: 1\n  j  +1 -1\n      renamed from old\\x0a\n      p10\n"
             "\nToo large for the page: 1\n  i  +1 -1\n      p9\n"
             "\nClosed as large, unless the page loads the file on its own: 1\n  h  +1 -1\n      p8\n"
             "\nBinary, no content shown: 1\n  g\n      p7\n"
             "\nDrawn as a picture, changed lines not shown: 1\n  f  +0 -3\n      p6\n"
             "\nSubmodules, changed lines not shown: 1\n  e\n      p5\n"
             "\nGit LFS, content not shown: 1\n  l  +2 -2\n      p12\n"
             "\nCharacters that the page does not show: 1\n  m  +3 -2\n      p13\n"
             "\nFile modes not shown: 1\n  d\n      p4\n"
             "\nSymbolic links, shown like text files: 1\n  k  +1 -0\n      p11\n"
             "\nChanged into a symbolic link or back, old content not shown: 1\n  c  +1 -0\n      p3\n"
             "\nDeleted, old content closed: 1\n  b  +0 -0\n      p2\n"
             "\nPast the 3,000 files the page lists: 1\n  a  +1 -2\n      p1\n",
         "every group");
    const std::string json = rsu::json_report(report(all, 13));
    for (const char* kind : {"past-limit\", \"shown\": \"closed", "deleted\", \"shown\": \"closed", "file-type\", \"shown\": \"partly shown", "submodule\", \"shown\": \"partly shown", "symlink\", \"shown\": \"partly shown", "lfs\", \"shown\": \"partly shown", "characters\", \"shown\": \"partly shown", "picture\", \"shown\": \"partly shown",
                             "binary\", \"shown\": \"closed", "large\", \"shown\": \"may be closed", "large\", \"shown\": \"closed"})
        check(json.find("\"kind\": \""s + kind + "\"") != std::string::npos, "json has the kind "s + kind);
    const std::string table = "\n| File | Change | Why |\n| --- | --- | --- |\n";
    same(brief(rsu::markdown_report(report({all[9], all[6]}, 2))),
         "### rsUnseen\n\n2 of 2 changed files have" + unseen + "\n<details><summary>Closed as generated: 1</summary>\n" + table + "| <code>j</code><br>from <code>old&#92;x0a</code> | +1 -1 | p10 |\n\n</details>\n" +
             "\n<details><summary>Binary, no content shown: 1</summary>\n" + table + "| <code>g</code> |  | p7 |\n\n</details>\n",
         "two groups in the job summary");

    // GitHub drops a summary of more than 1 MiB, and one name can be that long.
    const std::string size = rsu::markdown_report(report({all[6], item(Kind::Generated, Shown::Closed, std::string(300000, '_'), 1, 1, ""), all[9]}, 3));
    check(size.size() < (1 << 20) && size.find("\n\n2 more in the job log\n") != std::string::npos && size.find("| p7 |") != std::string::npos, "a very long name, the job summary has " + std::to_string(size.size()) + " bytes");

    // Errors and notices come first, and no group lists them again.
    rsu::Item error = item(Kind::Generated, Shown::Closed, "x%,:\r\n", 1, 1, "why %,:\r\n"), notice = item(Kind::Generated, Shown::Closed, "n1", 1, 0, "p"), better = item(Kind::Binary, Shown::Closed, "n2", 0, 0, "q");
    error.hidden_here = true, error.line = 7, notice.notice = better.notice = true, better.likeness = 1, better.line = 3;
    same(brief(rsu::text_report(report({error}, 1), false)), top + "1 of 1 changed file has" + unseen + "\nERROR: 1 file is changed and closed by the same pull request\n  x%,:\\x0d\\x0a  +1 -1\n      why %,:\\x0d\\x0a\n", "one error");
    same(brief(rsu::text_report(report({error, notice, error, better}, 4), false)),
         top + "4 of 4 changed files have" + unseen + "\nERROR: 2 files are changed and closed by the same pull request\n  x%,:\\x0d\\x0a  +1 -1\n      why %,:\\x0d\\x0a\n  x%,:\\x0d\\x0a  +1 -1\n      why %,:\\x0d\\x0a\n" +
             "\nNOTICE: 2 new files may take the place of removed or moved ones, and the page does not show them\n  n2\n      q\n  n1  +1 -0\n      p\n",
         "two errors and two notices");
    same(brief(rsu::text_report(report({notice}, 2), false)), top + "1 of 2 changed files have" + unseen + "\nNOTICE: 1 new file may take the place of a removed or moved one, and the page does not show it\n  n1  +1 -0\n      p\n", "one notice");
    same(brief(rsu::markdown_report(report({error, notice}, 2))),
         "### rsUnseen\n\n2 of 2 changed files have" + unseen + "\n#### Changed and closed by the same pull request: 1\n" + table + "| <code>x%,:&#92;x0d&#92;x0a</code> | +1 -1 | why %,<span>:</span>\\\\x0d\\\\x0a |\n" +
             "\n#### New files that may take the place of removed or moved ones: 1\n" + table + "| <code>n1</code> | +1 -0 | p |\n",
         "an error and a notice in the job summary");
    const std::string red = "::error file=x%25%2C%3A%0D%0A,line=7,title=Changed and closed by the same pull request::why %25,:\\x0d\\x0a\n", yellow = ",title=New files that may take the place of removed or moved ones::";
    same(rsu::annotations(report({notice, error}, 2)), red + "::warning file=n1,line=1" + yellow + "p\n", "an error and a warning");
    same(rsu::annotations(report({notice, better}, 2)), "::warning file=n2,line=3" + yellow + "q. The job summary lists 2 such files.\n", "one warning for two notices");
    const std::string flags = rsu::json_report(report({error, notice}, 2));
    check(flags.find("\"error\": true, \"notice\": false, \"proof\": \"why %,:\\u000d\\u000a\"},\n") != std::string::npos && flags.ends_with("\"error\": false, \"notice\": true, \"proof\": \"p\"}\n  ]\n}\n"), "json of an error and a notice, got\n" + flags);

    const std::string first = rsu::text_report(report({error}, 1), false), summary = rsu::markdown_report(report({error}, 1));
    check(first.rfind(top + "1 of 1 changed file has" + unseen + means + "\nERROR", 0) == 0 && first.ends_with("\n\nTo see one of these changes: " + see + "\n"), "what closed means, and how to see a change");
    check(summary.find("\n\n" + means + "\n####") != std::string::npos && summary.ends_with("\n\nTo see one of these changes in a clone: `" + see + "`\n"), "the same in the job summary");
    rsu::Item link = error;
    link.kind = rsu::Kind::Symlink, link.shown = rsu::Shown::Partly, link.hidden_here = false;
    check(rsu::text_report(report({link}, 1), false).find(means) == std::string::npos && rsu::text_report(report({link}, 1), false).find(see) != std::string::npos, "nothing is closed");
    check(rsu::text_report(report({}, 1), false).find(see) == std::string::npos && rsu::markdown_report(report({}, 1)).find(see) == std::string::npos, "nothing to see");

    // How many rows there are, and what stands below them.
    const auto rows_of = [](const std::string& s, const std::string& what) {
        size_t n = 0;
        for (size_t p = s.find(what); p != std::string::npos; p = s.find(what, p + 1)) ++n;
        return n;
    };
    for (const size_t n : {20, 21, 100, 101}) {
        std::vector<rsu::Item> closed(n, all[9]), news(n, notice), errors(n, error);
        const std::string more = n > 20 ? "  and " + std::to_string(n - 20) + " more, use --all to list them\n" : "";
        for (const auto& v : {closed, news}) {
            const std::string text = rsu::text_report(report(v, n), false), page = rsu::markdown_report(report(v, n));
            check(rows_of(text, "\n      p") == 20 && (more.empty() ? text.find("--all") == std::string::npos : text.ends_with(more + "\nTo see one of these changes: " + see + "\n")), "20 of " + std::to_string(n) + " rows, got\n" + text);
            check(rows_of(rsu::text_report(report(v, n), true), "\n      p") == n && rsu::text_report(report(v, n), true).find("more") == std::string::npos, "--all lists " + std::to_string(n) + " rows");
            check(rows_of(page, "\n| <code>") == std::min<size_t>(n, 100) && rows_of(page, "\nand 1 more in the job log\n") == (n > 100 ? 1 : 0), "100 of " + std::to_string(n) + " rows in the job summary, got\n" + page);
        }
        check(rows_of(rsu::text_report(report(errors, n), false), "\n      why") == n, "every error is listed");
    }

    // A line of .gitattributes names ten files.
    error.mark_file = "m,", error.mark_line = 4;
    for (const size_t n : {1, 2, 10, 11}) {
        std::string want = "::error file=m%2C,line=4,title=", names;
        for (size_t i = 0; i < n && i < 10; ++i) names += (i ? ", " : "") + "x%25,:\\x0d\\x0a"s;
        want += n == 1 ? "Closes a changed file::This line marks " + names + " as generated, and the same pull request changes it\n"
                       : "Closes changed files::This line marks " + std::to_string(n) + " files as generated that the same pull request changes: " + names + (n > 10 ? " and 1 more" : "") + "\n";
        for (size_t i = 0; i < n; ++i) want += red;
        same(rsu::annotations(report(std::vector<rsu::Item>(n, error), n)), want, "a mark that closes " + std::to_string(n) + " files");
    }

    // Every character that means something in Markdown, in HTML or to GitHub.
    const std::string signs = "a&<>|`@$\\*_[]~#'\"()!";
    const std::string page = rsu::markdown_report(report({item(Kind::Generated, Shown::Closed, signs, 1, 1, signs)}, 1));
    const std::string row = "| <code>a&amp;&lt;&gt;&#124;&#96;&#64;$&#92;&#42;&#95;&#91;]&#126;#'\"()!</code> | +1 -1 | a&amp;&lt;&gt;&#124;&#96;&#64;<span>$</span>\\\\\\*\\_\\[\\]\\~\\#'\"()! |\n";
    check(page.find(row) != std::string::npos, "signs in the job summary, got\n" + page);
    // GitHub makes a picture of :bug: when no letter stands in front of it (#42), but not inside of <code>.
    const std::string bug = rsu::markdown_report(report({item(Kind::Generated, Shown::Closed, ":bug:", 1, 1, "x: :bug: :+1: a:b :")}, 1));
    check(bug.find("| <code>:bug:</code> | +1 -1 | x: <span>:</span>bug: <span>:</span>+1: a<span>:</span>b : |\n") != std::string::npos, "the name of an emoji in the job summary, got\n" + bug);
    const std::string quoted = rsu::json_report(report({item(Kind::Generated, Shown::Closed, "\"\\/\x1F \x7F\xC3\xBC\xE2\x80", 1, 1, "")}, 1));
    check(quoted.find("{\"path\": \"\\\"\\\\/\\u001f \\u007f\xC3\xBC\\ufffd\\ufffd\", \"kind\"") != std::string::npos, "signs in json, got\n" + quoted);

    // Every character on its own: those that take no room or change the direction are printed as codes.
    const auto utf8 = [](unsigned u) { return text_of({u}); };
    const std::vector<std::pair<unsigned, unsigned>> codes{{0, 0x1F}, {0x7F, 0x9F}, {0xAD, 0xAD}, {0x34F, 0x34F}, {0x61C, 0x61C}, {0x115F, 0x1160}, {0x17B4, 0x17B5}, {0x180B, 0x180F}, {0x200B, 0x200F}, {0x2028, 0x202E}, {0x2060, 0x206F},
                                                           {0x3164, 0x3164}, {0xFE00, 0xFE0F}, {0xFEFF, 0xFEFF}, {0xFFA0, 0xFFA0}, {0xFFF0, 0xFFFB}, {0x1D173, 0x1D17A}, {0xE0000, 0xE0FFF}};
    std::string wrong;
    for (unsigned u = 0; u <= 0xE1100; u += u == 0xD7FF ? 0x801 : 1) {
        char b[16];
        std::snprintf(b, sizeof b, u < 0x80 ? "\\x%02x" : u < 0x10000 ? "\\u%04x" : "\\u{%x}", u);
        const bool code = std::any_of(codes.begin(), codes.end(), [&](const auto& r) { return u >= r.first && u <= r.second; });
        if (rsu::visible(utf8(u)) != (code ? b : utf8(u))) wrong += " " + std::string(b);
    }
    check(wrong.empty(), "characters in a name, wrong:" + wrong.substr(0, 300));
    check(rsu::visible(utf8(0x2764) + utf8(0xFE0F) + ".js") == utf8(0x2764) + utf8(0xFE0F) + ".js", "an emoji in a name stays as it is");
    check(rsu::visible(utf8(0x2764) + utf8(0xFE0F) + utf8(0xFE0F) + "a" + utf8(0xE0118) + "b\n") == utf8(0x2764) + utf8(0xFE0F) + "\\ufe0fa\\u{e0118}b\\x0a", "characters that the emoji does not need");
    check(rsu::visible(utf8(0x5D0) + utf8(0x200F) + utf8(0x6CC) + utf8(0x200C) + utf8(0x62E)) == utf8(0x5D0) + "\\u200f" + utf8(0x6CC) + "\\u200c" + utf8(0x62E), "direction marks and joiners are printed in every name");
    check(rsu::visible(utf8(0xE01) + utf8(0x200B) + utf8(0xE02)) == utf8(0xE01) + "\\u200b" + utf8(0xE02), "a zero width space is printed in a Thai name too");
    // Bytes that are not UTF-8: too long, too short, half of a pair, and past the last character.
    for (const std::string s : {"\x80", "\xBF", "\x84\x80\x80\x80", "\xC1\xBF", "\xC2", "\xC2" "a", "\xE0\x9F\xBF", "\xE1\x80", "\xE1\x80" "a", "\xED\xA0\x80", "\xED\xBF\xBF", "\xF0\x8F\xBF\xBF", "\xF1\x80\x80", "\xF4\x90\x80\x80", "\xF5\x80\x80\x80", "\xFF", "\xFF\x80\x80\x80\x80", "\xFF\x80\x80\x80\x80\x80"}) {
        std::string want;
        for (const char c : s) {
            char b[8];
            std::snprintf(b, sizeof b, "\\x%02x", static_cast<unsigned char>(c));
            want += static_cast<unsigned char>(c) < 0x80 ? std::string(1, c) : b;
        }
        check(rsu::visible(s) == want, "bytes that are not UTF-8 are printed as " + want);
    }
    for (const unsigned u : {0x80u + 0x20, 0x7FFu, 0x800u, 0xFFFFu, 0xD7FFu, 0xE000u, 0x10000u, 0x10FFFFu}) check(rsu::visible(utf8(u)) == utf8(u), "the character " + std::to_string(u) + " stays");

    // The marker that turns commands on again is a new one every time.
    const std::string once = rsu::without_commands("a\n"), again = rsu::without_commands("a\n");
    const std::string token = once.substr(17, 41);
    same(once, "::stop-commands::" + token + "\na\n::" + token + "::\n", "commands are off");
    check(token.rfind("rsunseen-", 0) == 0 && token.find_first_not_of("0123456789abcdef", 9) == std::string::npos && once != again, "a new marker every time, got " + token);
}

// What the readers of lock files take and what they do not, without a repository.
static void lock_readers() {
    const auto gone = [](const std::string& s) { return s.substr(0, s.size() - 1); };
    const auto reads = [](const std::string& path, const std::string& data, bool want) {
        check(rsu::plain_lock_file(path, data) == want, path + (want ? " should be read: " : " should not be read: ") + rsu::visible(data.substr(0, 300)));
    };
    const auto all = [&](const std::string& path, const std::vector<std::string>& texts, bool want) {
        for (const std::string& t : texts) reads(path, t, want);
    };
    const auto nested = [](const std::string& a, const std::string& b, int n) {
        std::string s = "1";
        for (int i = 0; i < n; ++i) s = a + s + b;
        return "{\"lockfileVersion\":" + s + "}";
    };
    for (const std::string n : {"package-lock.json", "bun.lock", "Package.resolved", "Cargo.lock", "poetry.lock", "pdm.lock", "uv.lock", "pnpm-lock.yaml", "contents.xcworkspacedata"})
        check(rsu::lock_file_name(n) && rsu::lock_file_name("a/" + n) && !rsu::lock_file_name("a" + n) && !rsu::lock_file_name(gone(n)) && !rsu::lock_file_name(n + "/a"), "the name " + n);

    // JSON
    const std::string npm = "package-lock.json", v = "{\"lockfileVersion\":", rest = v + "1,\"packages\":";
    all(npm, {v + "1}", " \t\r\n{ \"lockfileVersion\" \t:\r\n 1 \n} \t\r\n", v + "-1.5e+3}", v + "true}", v + "false}", v + "null}", v + "\"\"}", v + "\" \"}", v + "\"a\\\"}\"}", v + "\"\\\\\"}", v + "[]}", v + "[1 , [2],\"\"]}", v + "{}}",
              v + "{\"x\":{\"y\":[]},\"z\":0}}", rest + "9}", v + "1, \"name\":1}", "{\"name\":0,\"lockfileVersion\":1}", nested("[", "]", 49), nested("{\"a\":", "}", 49)}, true);
    all(npm, {"", " ", "{}", "[]", "1", "{\"name\":1}", v + "1", v + "1}}", v + "1}x", v + "1,}", v + "1 \"name\":1}", "{,\"lockfileVersion\":1}", "{\"lockfileVersion\"=1}", "{\"lockfileVersion\" 1}", v + "}", v + "a}", v + "\"a}", v + "\"a", v + "\"a\\",
              v + "\"\\\"}", v + "\"\x1F\"}", v + "'a'}", "{lockfileVersion:1}", "{'lockfileVersion':1}", "{1", "{\"lockfileVersion", v, v + "[1,]}", v + "[1 2]}", v + "[,1]}", v + "[1", v + "[1}}", v + "[1}", v + "[a}", v + "[}", v + "tru}", v + "True}", v + "+1}", v + ".5}",
              v + "1/2}", v + "1}#", "#\n" + v + "1}", v + "{\"x\":1,}}", v + "{\"x\"}}", nested("[", "]", 50), nested("{\"a\":", "}", 50)}, false);
    const auto keys = [&](const std::string& path, const std::vector<std::string>& names) {
        const std::string first = "{\"" + names[0] + "\":1";
        for (const std::string& k : names) reads(path, first + ",\"" + k + "\":1}", true), reads(path, first + ",\"" + gone(k) + "\":1}", k == "catalogs"), reads(path, "{\"" + k + "\":1}", k == names[0]);
    };
    keys(npm, {"lockfileVersion", "name", "version", "requires", "packages", "dependencies"});
    keys("bun.lock", {"lockfileVersion", "configVersion", "workspaces", "trustedDependencies", "patchedDependencies", "overrides", "catalog", "catalogs", "packages"});
    keys("Package.resolved", {"version", "originHash", "pins", "object"});
    all("bun.lock", {v + "1,}", v + "1 , }", v + "[1,]}", v + "[1 , ],}", v + "{\"x\":1,}}"}, true);
    all("bun.lock", {v + "1,,}", "{,}", v + "[,]}", v + "[1,,]}", v + "1}#", v + "'a'}", "{lockfileVersion:1}"}, false);
    all("Package.resolved", {"{\"version\":1,}", "{\"version\":[1,]}", "{version:1}", "{\"version\":1}#"}, false);

    // TOML
    const std::string p = "[[package]]\n";
    const auto deep = [&](size_t n) { return p + "a = " + std::string(n, '[') + "1" + std::string(n, ']'); };
    all("Cargo.lock", {p, "[[package]]", "[package]", "# x\nversion = 3 # y\n\n[[package]] \t# z\r\n\"name\" \t= \"a\"\r\n", p + "a = 'b\\'\n", p + "a-b.c_d+e:f = 1", p + "x = 1\n[[package]]\nx = 1", p + "a = { b = 1, \"c\" = 'd', }", p + "a = [ # x\n 1, # y\n]\n",
                       p + "package = [1]\n", p + "[package.x]\n", p + "#", p + "a = 0\t\n", deep(50)}, true);
    all("Cargo.lock", {"", "version = 3\n", "#\n", "[package.x]\n", "[[package]\n", "[package]]\n", "[[package\n]]", "[[package", "[", "[[]]", "[[package]] x", "[[package]] [[package]]", "[[package]][[package]]", "x = 1\n" + p, "version 3\n" + p, "version = \n", "version =\nx\n" + p,
                       "version = 3 4\n" + p, p + "a = \"b\" c = 1", p + "a : 1", p + "a = { b : 1 }", p + "a", p + "a = \"\n\"", p + "a = 'b\n'", p + "= 1", p + "a = {b = 1", p + "a = b", p + "'a' = 1", p + "a(b);", "package = []\n" + p, p + "a = \"b", p + "a = 'b", p + "a = ", deep(51)}, false);
    const auto tables = [&](const std::string& path, const std::vector<std::string>& names, const std::string& proof) {
        for (const std::string& t : names)
            reads(path, proof + "\n[" + t + "]\n", true), reads(path, proof + "\n[[" + t + ".x.y]]\n", true), reads(path, proof + "\n[" + gone(t) + "]\n", false), reads(path, "[" + t + "]\n", t == "package" || (t == "metadata" && path[0] == 'p'));
    };
    tables("Cargo.lock", {"package", "metadata", "root", "patch"}, "[[package]]");
    tables("poetry.lock", {"package", "metadata", "extras"}, "[[package]]");
    tables("pdm.lock", {"package", "metadata", "extras", "root"}, "[metadata]");
    tables("uv.lock", {"package", "manifest", "options"}, "requires-python = \"\"");
    for (const std::string k : {"version", "revision", "requires-python", "resolution-markers", "supported-markers", "required-markers", "conflicts"})
        reads("uv.lock", k + " = [{ a = 1 }, ]\n" + p, true), reads("uv.lock", gone(k) + " = 1\n" + p, false), reads("uv.lock", k + " = 1\n", k == "requires-python");
    all("poetry.lock", {"package = [ ]\n[metadata]\n", "package = [] # x\n[metadata]\n", p, p + "a = ['b', ]\n"}, true);
    all("pdm.lock", {p + "a = ['b', ]\n"}, true);
    all("poetry.lock", {"package = []\n", "package = [1]\n[metadata]\n", "package = 1\n[metadata]\n", "package = [\n[metadata]\n", "package = ]\n[metadata]\n", "version = 1\n" + p, "[metadata.x]\n"}, false);
    all("pdm.lock", {"package = []\n[metadata]\n", "version = 1\n" + p, "[metadata.x]\n"}, false);

    // pnpm
    const std::string yaml = "pnpm-lock.yaml", l = "lockfileVersion: 1\n", d = l + "packages:\n  a:\n    deprecated: ";
    all(yaml, {l, gone(l), "\n  \n---\n" + l, "lockfileVersion: 1\r\n\r\npackages:\r\n  a:\r\n    b: c\r\n", l + "packages:\n  a:\n    b: c;{}\"'\n    - d;\n  - e: f\n  - 'g'\n  - \"h\": i\n", l + "packages: \n  'a b;': c\n  \"a'\":\n  -a: b\n  a: \n  a:b: c\n  a b: c\n  '': b", l + "packages:\n - a\n deprecated: |\n  a(b);\n", l + "---\n" + l},
        true);
    all(yaml, {"", "\n", "packages:\n", "'lockfileVersion': 1\n", "  a(b);\n" + l, l + "--- x\n", l + "----\n", l + "- a\n", l + "-\n", l + "  a\n", l + "  a:b\n", l + "  :\n", l + "  : b\n", l + "  'a: b\n", l + "  'a' b\n", l + "  'a':b\n", l + "  'a'\n", l + "  \"a: b'\n", l + "  - 'a\n",
               l + "  - \n", l + "  -", l + "  a\t: b\n", l + "  a;: b\n", l + "  a{: b\n", l + "  a}: b\n", l + "  a\": b\n", l + "  a': b\n", l + "\ta: b\n", l + "  ;: b\n", l + "- settings: 1\n"},
        false);
    for (const std::string k : {"lockfileVersion", "settings", "catalogs", "overrides", "packageExtensionsChecksum", "pnpmfileChecksum", "patchedDependencies", "ignoredOptionalDependencies", "importers", "packages", "snapshots", "time", "neverBuiltDependencies",
                                "onlyBuiltDependencies", "specifiers", "dependencies", "optionalDependencies", "devDependencies", "dependenciesMeta", "publishDirectory"})
        reads(yaml, l + k + ":\n", true), reads(yaml, l + gone(k) + ":\n", false);
    for (const std::string m : {"|", "|-", "|+", ">", ">-", ">+"}) {
        all(yaml, {d + m + "\n      a(b);\n\n        c\n      d\n    e: f\n", d + m, d + m + "\r\n      a(b);\r\n"}, true);
        all(yaml, {d + m + "\n    a(b);\n", d + m + "\n  a(b);\n", d + m + "\n      a\n    e: f\n      a(b);\n", d + m + "x\n      a(b);\n", l + "packages:\n  a: " + m + "\n    a(b);\n", l + "time: " + m + "\n  a(b);\n", l + "deprecated: " + m + "\n"}, false);
    }
    const std::string k = l + "packages:\n  ? ";
    all(yaml, {k + "a\n  : b: 1\n", k + "'a;'\n\n  : b: 1\n", k + "''\n  : b: 1\n", k + "a\n  : - b\n", k + "a\n  : b: 1\n    c: 2\n", k + "a\n  : deprecated: |\n      a(b);\n    c: 1\n", k + "\n  : b: 1\n", k + "a\n  : deprecated: |\n     a(b);\n"}, true);
    all(yaml, {k + "a\n", k + "a\n  : b: 1\n  : c: 1\n", k + "'a\n  : b: 1\n", k + "'a'b'\n  : b: 1\n", k + "a'\n  : b: 1\n", k + "'\n  : b: 1\n", k + "a;\n  : b: 1\n", k + "a\t\n  : b: 1\n", k + "a{\n  : b: 1\n", k + "a}\n  : b: 1\n", k + "a\"\n  : b: 1\n",
               l + "? a\n: b: 1\n", k + "a\n    : b: 1\n", k + "a\n  :b: 1\n", k + "a\n  b: 1\n", k + "a\n  : a(b);\n", k + "a\n  : deprecated: |\n    a(b);\n", k + "a\n  : \n"},
        false);

    // An Xcode workspace
    const std::string xcode = "contents.xcworkspacedata", w = "<Workspace>", e = "</Workspace>", xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>";
    all(xcode, {w + e, xml + w + e, "<Workspace >" + e, " \t\r\n" + w + " \t\r\n" + e + " \t\r\n", "<Workspace \t\r\nversion \t\r\n= \t\r\n\"1\" \t\r\nname = \"a\">" + e, "<Workspace version=\"1\"name=\"\">" + e, w + "<Group location = \"a b\"><FileRef></FileRef></Group>" + e}, true);
    all(xcode, {"", xml, "x", w + "x" + e, "x" + w + e, w + e + "x", w + e + "<", xml + xml + w + e, "\n" + xml + w + e, "<?xml version=\"1.0\"?>" + w + e, "<Group></Group>", "< Workspace>" + e, "<>" + w + e, "<Workspace", "<Workspace/>", w + "</Workspace x=\"\">", w + "</Workspace >",
                w + "</ Workspace>", "<Workspace version \"1\">" + e, "<Workspace x=\"1\">" + e, "<Workspace version=\"1>" + e, "<Workspace version=\"a>b\">" + e, "<Workspace version=1>" + e, "<Workspace x>" + e, "<Workspace version=\"1\" x>" + e, w + "<Grou></Grou>" + e,
                w + "<FileRe></FileRe>" + e, "<Workspac></Workspac>"},
        false);
    for (const std::string a : {"version", "location", "name"}) reads(xcode, "<Workspace " + a + "=\"\">" + e, true), reads(xcode, "<Workspace " + gone(a) + "=\"\">" + e, false);
    reads("a/Cargo.lock", p, true), reads("aCargo.lock", p, false), reads("yarn.lock", p, false);
}

// The whole history: one entry for each file that is there today, whatever it was called at the time.
static void history(const std::string& exe) {
    const Repo r("history");
    const std::string zero = "a\xE2\x80\x8B" "b\n", mark = "*.gen linguist-generated\n", sha(40, '1'), other(40, '2');
    std::string lines;
    for (int i = 0; i < 25000; ++i) lines += "x\n";
    Tree t{{"web/config.gen", {"1\n", "100644"}}, {"a.txt", {"1\n", "100644"}}, {"b.txt", {"1\n", "100644"}}, {"first.sh", {"1\n", "100755"}}};
    std::vector<Tree> all{t};
    const auto next = [&](const std::function<void()>& change) { change(), all.push_back(t); };
    const auto move = [&](const std::string& a, const std::string& b) { t[b] = t.at(a), t.erase(a); };
    next([&] { t[".gitattributes"].content = mark, t["web/config.gen"].content = "2\n"; });        // 1 an error
    next([&] { move("web/config.gen", "web/settings.gen"); });                                       // 2 nothing to see
    next([&] { t["a.txt"].content = zero, t["b.txt"].content = zero; });                             // 3 characters in two files
    next([&] { t["a.txt"].content = "clean\n"; });                                                   // 4 and one of them is clean again
    next([&] { t["run.sh"] = {"echo\n", "100755"}, t["was.sh"] = {"echo 1\n", "100755"}; });          // 5
    next([&] { t["was.sh"].mode = "100644"; });                                                      // 6
    next([&] { t["big.txt"].content = lines; });                                                     // 7
    next([&] { t.erase("big.txt"); });                                                               // 8
    next([&] { t["big.txt"].content = "small\n"; });                                                 // 9 another file with that name
    next([&] { t["link"] = {"a.txt", "120000"}, t["module"] = {sha, "160000"}, t["gone"] = {"b.txt", "120000"}; });  // 10
    next([&] { t["gone"] = {"now a file\n", "100644"}, t["module"].content = other; });               // 11
    next([&] { move("run.sh", "x.tmp"), move("was.sh", "run.sh"), move("x.tmp", "was.sh"); });       // 12 to git these are two changed files, not moved ones
    next([&] { t["web/settings.gen"].content = "3\n"; });                                            // 13 closed as before
    next([&] { t.erase(".gitattributes"); });                                                        // 14
    next([&] { t["web/settings.gen"].content = "4\n"; });                                            // 15 open
    const auto ids = r.import(all, {});
    const rsu::Git git(r.dir.string());
    const rsu::Audit a = rsu::audit(git, "", ids.back());
    check(a.steps.size() == 15 && a.steps[0].after == ids[15] && a.steps[14].before == ids[0], "fifteen changes, and the first commit is none of them");
    const auto step = [&](size_t n) { return 15 - n; };
    std::map<std::string, const rsu::Audit::File*> f;
    std::string names;
    for (const auto& x : a.files) f[x.path] = &x, names += x.path + " ";
    check(names == "web/settings.gen b.txt was.sh gone link module ", "the files of today, the ones that matter most first: " + names);
    if (f.size() != 6) return;
    const auto is = [&](const std::string& path, rsu::Kind k, size_t in, size_t changes, size_t oldest, bool same) {
        const rsu::Audit::File& x = *f.at(path);
        check(x.seen[0].item.kind == k && x.seen[0].step == step(in) && x.changes == changes && x.oldest == step(oldest) && x.same == same, "the history of " + path);
    };
    is("web/settings.gen", rsu::Kind::Generated, 1, 2, 1, false);
    check(f.at("web/settings.gen")->seen[0].item.hidden_here && !f.at("web/settings.gen")->seen[1].item.hidden_here && f.at("web/settings.gen")->seen[0].item.path == "web/config.gen", "an error comes before newer changes, under its old name");
    is("b.txt", rsu::Kind::Characters, 3, 1, 3, true);
    is("was.sh", rsu::Kind::Executable, 5, 1, 5, false);
    is("link", rsu::Kind::Symlink, 10, 1, 10, true);
    is("gone", rsu::Kind::FileType, 11, 1, 11, true);
    is("module", rsu::Kind::Submodule, 11, 2, 10, true);
    check(a.unseen == 7 && a.gone == 3, "seven changes with something, and a.txt, run.sh and the old big.txt are over: " + std::to_string(a.unseen) + " " + std::to_string(a.gone));

    // Asking git about many changes at a time must not change what the report says about one.
    size_t same = 0;
    rsu::scan_all(git, a.steps, [&](size_t i, const std::vector<rsu::Change>&, rsu::Report& one) { same += rsu::json_report(one) == rsu::json_report(rsu::scan(git, a.steps[i].before, a.steps[i].after)); });
    check(same == 15, "the same reports as one by one");

    const rsu::Audit later = rsu::audit(git, ids[5], ids.back());
    check(later.steps.size() == 10 && later.files.size() == 4 && later.files[0].path == "gone", "only the changes after a commit");
    check(rsu::audit(git, ids.back(), ids.back()).files.empty(), "nothing since the last one");

    const std::string text = rsu::audit_report(a, false);
    check(text.find("15 changes from 1970-01-01 to 1970-01-01. 7 of them had something") != std::string::npos && text.find("6 files with something like that are in the project today. 3 more are gone") != std::string::npos, "the sentences at the top");
    check(text.find("\nChanged and closed by the same change: 1\n  web/settings.gen\n") != std::string::npos && text.find("the file was called web/config.gen then") != std::string::npos &&
              text.find("in " + ids[1].substr(0, 10) + ", 1970-01-01, +1 -1: x\n") != std::string::npos && text.find("2 changes of this file had something like that, the first in " + ids[1].substr(0, 10)) != std::string::npos,
          "the entry of a file");
    check(text.find(ids[3].substr(0, 10) + ", 1970-01-01, +1 -1, and the file is still the same: x") != std::string::npos, "a file that nobody changed since");
    check(text.find("also in") == std::string::npos && text.find("      1 ") == std::string::npos, "nothing is said twice");
    const std::string json = rsu::audit_json(a);
    check(json.find("\"changes\": 15,\n  \"unseen_changes\": 7,\n  \"gone_files\": 3,") != std::string::npos && json.find("{\"path\": \"b.txt\", \"same\": true, \"items\": [\n      {\"commit\": \"" + ids[3] + "\", \"parent\": \"" + ids[2] +
              "\", \"date\": \"1970-01-01\", \"subject\": \"x\", \"path\": \"b.txt\", \"kind\": \"characters\"") != std::string::npos, "the JSON report of a history");
    const std::string page = rsu::audit_page(git, a, false);
    check(page.find("<h2>Changed and closed by the same change: 1</h2>\n<details class=bad open><summary><code>web/settings.gen</code>") != std::string::npos && page.find("a<mark>\\u200b</mark>b") != std::string::npos, "the page has the lines of the change that matters most");

    const auto run = [&](std::vector<std::string> args) {
        args.insert(args.begin(), {exe, "--repo", r.dir.string()});
        return rsu::run_process(args);
    };
    check(run({"--audit", ids.back()}).out == text && run({"--audit", ids.back()}).status == 0, "--audit is exit code 0, also with an error in it");
    check(run({"--audit", "--format", "json", ids.back()}).out == json && run({"--audit", "--format", "html", ids.back()}).out == page, "--audit with the other formats");
    const fs::path summary = r.dir / "summary.md";
    set_env("GITHUB_STEP_SUMMARY", summary.string());
    const std::string log = run({"--audit", "--format", "github", ids.back()}).out;
    set_env("GITHUB_STEP_SUMMARY", "");
    std::ifstream in(summary, std::ios::binary);
    const std::string written{std::istreambuf_iterator<char>(in), {}};
    check(log.starts_with("::stop-commands::") && log.find("\n" + text) != std::string::npos && written == "### rsUnseen\n\n```\n" + text + "```\n", "--audit in a workflow");
    check(run({"--audit", ids[5], ids.back()}).out == rsu::audit_report(later, false), "--audit with a start");
    for (const std::vector<std::string>& bad : {std::vector<std::string>{"--audit"}, {"--audit", "--direct", "HEAD"}, {"--audit", "--since", ids[1], ids[2]}, {"--audit", ids[0], ids[1], ids[2]}, {"--audit", "no-such-commit"}, {ids[2]}})
        check(run(bad).status == 2, "options that do not go together: " + bad.back());

    r.git({"update-ref", "refs/heads/main", ids.back()});
    const fs::path clone = r.dir / "shallow";
    r.git({"clone", "-q", "--no-checkout", "--depth", "5", "--branch", "main", "file://" + std::string(r.dir.generic_string()[0] == '/' ? "" : "/") + r.dir.generic_string(), clone.string()});
    const auto shallow = rsu::run_process({exe, "--repo", clone.string(), "--audit", "HEAD"});
    check(shallow.status == 2 && shallow.err.find("git fetch --unshallow") != std::string::npos, "a shallow clone has not the whole history");
    check(rsu::run_process({exe, "--repo", clone.string(), "--audit", "HEAD~3", "HEAD"}).status == 0, "and enough for a part of it");
}

// A thing that is over does not count, although a file with that name is there today.
static void over() {
    const Repo r("over");
    const std::string sha(40, '1'), zero = "\xE2\x80\x8B" "\n";
    const File file{"1\n", "100644"}, link{"a.txt", "120000"}, module{sha, "160000"};
    const Tree first{{"a.txt", file}, {"was-file", file}, {"was-link", link}}, now{{"a.txt", file}, {"was-file", file}, {"was-link", link}, {"module", file}, {"link", file}, {"binary", link}, {"\xE2\x80\x8B" "name", file}};
    const auto ids = r.import({first, first, {{"a.txt", file}, {"was-file", link}, {"was-link", file}, {"module", module}, {"link", link}, {"binary", {"\0\1"s, "100644"}}, {"\xE2\x80\x8B" "name", {zero, "100644"}}}, now}, {});
    const rsu::Audit a = rsu::audit(rsu::Git(r.dir.string()), "", ids[3]);
    std::string names;
    for (const auto& f : a.files) names += f.path + (f.path == "\xE2\x80\x8B" "name" ? "" : " " + rsu::audit_title(f) + " " + std::to_string(f.changes)) + "\n";
    const std::string type = " Changed into a symbolic link or back, old content not shown 1\n";
    check(names == "\xE2\x80\x8B" "name\nbinary" + type + "link" + type + "was-file" + type + "was-link" + type + "module Submodules, changed lines not shown 1\n", "what is over: " + names);

    // The same question for what is not over.
    const Repo q("not-over");
    std::string french;
    for (int i = 0; i < 40; ++i) french += "\xE9t\xE9 ";
    Tree t{{"a.txt", file}, {"moved.sh", {"#!/bin/sh\necho moved\n", "100755"}}, {"back.sh", {"#!/bin/sh\necho back\n", "100755"}}};
    std::vector<Tree> all{t};
    t["fr.js"].content = french + "\na = \"\xE9x\xADy\";\n", t["chars"].content = zero, t["to-link"].content = zero, t["bom.txt"].content = "1\n\xEF\xBB\xBF" "2\n";
    t["sh/moved.sh"] = {t["moved.sh"].content, "100644"}, t["sh/back.sh"] = {t["back.sh"].content, "100644"}, t.erase("moved.sh"), t.erase("back.sh");
    all.push_back(t);
    t["fr.js"].content = "// one more line\n" + t["fr.js"].content, t["chars"] = module, t["to-link"] = link, t["sh/back.sh"].mode = "100755";
    all.push_back(t);
    const auto later = q.import(all, {});
    names.clear();
    for (const auto& f : rsu::audit(rsu::Git(q.dir.string()), "", later[2]).files) names += f.path + " " + rsu::name(f.seen[0].item.kind) + "\n";
    check(names == "bom.txt characters\nfr.js characters\nsh/moved.sh executable\nto-link file-type\nchars submodule\n", "what is not over: " + names);
    // A copy of a closed file is no news. That file is not among the changes, so nothing was read ahead about it.
    const std::string words = "the words of an old file that was open once\n";
    const auto copies = q.import({{{"node_modules/a/i.js", {words, "100644"}}, {"old.js", {words + "and some more lines\nthat nobody copied\ninto the new one\nso it did not move\n", "100644"}}}, {{"node_modules/a/i.js", {words, "100644"}}, {"node_modules/b/i.js", {words, "100644"}}}}, {});
    const rsu::Git git(q.dir.string());
    rsu::scan_all(git, git.steps("", copies[1]), [&](size_t, const std::vector<rsu::Change>&, rsu::Report& one) {
        check(one.items.size() == 2 && one.notices().empty() && rsu::json_report(one) == rsu::json_report(rsu::scan(git, copies[0], copies[1])), "a copy of a closed file in a history");
    });
    // A date that no calendar has.
    const std::string tree = q.git({"rev-parse", later[2] + "^{tree}"});
    const std::string odd = q.git({"hash-object", "-t", "commit", "-w", "--stdin", "--literally"}, "tree " + tree + "\nparent " + later[2] + "\nauthor T <t@example.invalid> 0 +0000\ncommitter T <t@example.invalid> 9999999999999999 +0000\n\nx\n");
    const std::string text = rsu::audit_report(rsu::audit(rsu::Git(q.dir.string()), "", odd), false);
    check(text.find("3 changes from 1970-01-01 to 9999-12-31.") != std::string::npos, "a date that no calendar has: " + text.substr(0, 90));
}

// The sentences at the top of a history, and when a file is the same.
static void counted() {
    const Repo r("counted");
    const std::string zero = "a\xE2\x80\x8B" "b\n1\n2\n3\n4\n5\n6\n";
    Tree t{{"a.txt", {"1\n", "100644"}}};
    std::vector<Tree> all{t};
    const auto next = [&](const auto& edit) { edit(), all.push_back(t); };
    next([&] { t["one.js"] = {zero, "100644"}; });
    next([&] { t["two.js"] = {t["one.js"].content + "\xE2\x80\x8B" "c\n", "100644"}, t.erase("one.js"); });
    next([&] { t.erase("two.js"); });
    const auto ids = r.import(all, {});
    const rsu::Git git(r.dir.string());
    rsu::Audit a = rsu::audit(git, "", ids.back());
    check(a.unseen == 2 && a.gone == 1, "a file that had two names is one file when it is gone: " + std::to_string(a.gone));
    check(rsu::audit_report(a, false).find("\n1 file with something like that is gone, or not like that any more.\n") != std::string::npos, "nothing is left, and one is gone: " + rsu::audit_report(a, false));
    a.gone = 2;
    check(rsu::audit_lines(a).at(1) == "2 files with something like that are gone, or not like that any more.", "nothing is left, and two are gone");
    // The clock of one machine was wrong.
    a.steps[0].time = 86400, a.steps[1].time = 86400 * 3, a.steps[2].time = 86400 * 2;
    check(rsu::audit_lines(a).at(0).starts_with("3 changes from 1970-01-02 to 1970-01-04. "), "the first and the last day: " + rsu::audit_lines(a).at(0));

    // The same name again is another file.
    next([&] { t["one.js"] = {zero, "100644"}; });
    next([&] { t["one.js"].mode = "100755"; });
    next([&] { t["back.js"] = {"x" + zero, "100644"}; });
    next([&] { t.erase("back.js"); });
    next([&] { t["back.js"] = {"x" + zero, "100644"}; });
    next([&] { t.erase("back.js"); });
    const auto more = r.import(all, {});
    const rsu::Audit b = rsu::audit(git, "", more.back());
    check(b.gone == 2, "a file that came back and went again is one file: " + std::to_string(b.gone));
    check(b.files.size() == 1 && b.files[0].path == "one.js" && !b.files[0].same, "a file with another mode is not the same");
    check(rsu::audit(git, "", more[4]).files.at(0).same, "and before that it was");
}

// More files than the page lists, twice, and many small changes.
static void long_history() {
    const Repo r("long-history");
    Tree t{{"a.txt", {"1\n", "100644"}}, {"old.txt", {"some words that were here\n", "100644"}}};
    std::vector<Tree> all{t};
    t.erase("old.txt");
    for (int i = 0; i < 3010; ++i) t["n/" + std::to_string(10000 + i) + ".txt"].content = std::to_string(i) + "\n";
    all.push_back(t);
    for (int i = 0; i < 3; ++i) t["n/1" + std::to_string(3000 + i) + ".txt"].content = "again\n", all.push_back(t);
    Tree moved{{"a.txt", {"1\xE2\x80\x8B" "\n", "100644"}}};
    for (const auto& [path, file] : t)
        if (path != "a.txt") moved["m" + path.substr(1)] = file;
    moved["m/9"] = {"a.txt", "120000"}, moved["z"] = {"a.txt", "120000"};
    all.push_back(moved);
    const auto ids = r.import(all, {});
    std::vector<Tree> small;
    for (int i = 0; i < 1100; ++i) small.push_back({{"a.txt", {std::to_string(i) + "\n", "100644"}}});
    small[1050]["a.txt"].content = "\xE2\x80\x8B" "\n";
    small.back()["a.txt"].content = "\xE2\x80\x8B" " 2\n";
    const rsu::Git git(r.dir.string());
    const rsu::Audit a = rsu::audit(git, "", ids.back());
    check(a.files.size() == 13 && a.files[0].path == "a.txt" && a.files[1].seen[0].item.kind == rsu::Kind::PastLimit, "the files past the limit come last: " + std::to_string(a.files.size()));
    check(a.files.back().changes == 1 && a.files.back().path == "m/13009.txt" && a.files.back().seen[0].item.path == "n/13009.txt", "a file that only moved past the limit has nothing new in it");
    const std::string text = rsu::audit_report(a, false);
    check(a.files.back().seen[0].item.notice && text.find("Past the 3,000 files the page lists: 12\n") != std::string::npos, "they stay together, also with a notice");
    check(text.find("\n  10 files in " + ids[1].substr(0, 10) + ", 1970-01-01: x\n  use --all") != std::string::npos && rsu::audit_report(a, true).find("  m/13005.txt\n") != std::string::npos, "one line for the change that brought them");
    const auto many = r.import(small, {});
    const rsu::Audit b = rsu::audit(git, "", many.back());
    check(b.steps.size() == 1099 && b.files.size() == 1 && b.files[0].changes == 2 && b.files[0].seen[0].step == 0 && b.files[0].oldest == 49, "more changes than git gets at a time");
}

int main(int argc, char** argv) {
    const std::string exe = argc > 1 ? argv[1] : "";
    const std::string part = argc > 2 ? argv[2] : "";
    if (exe.empty()) return std::cout << "usage: rsunseen_tests <path to rsunseen> [part]\n", 2;
    set_env("GITHUB_STEP_SUMMARY", "");
    // Each part takes about as long as the others, so that ctest can run them side by side.
    const std::vector<std::vector<std::function<void()>>> parts{
        {
#ifndef _WIN32
         stopped,
#endif
         lock_files, [&] { versions(exe); }, [&] { history(exe); }, over, counted, long_history},
        {known_before, rewritten, hide_and_change, [&] { program(exe); }, [&] { options(exe); }, [&] { only_commits(exe); }},
        {rules, generated_names, generated_text, reports, lock_readers, measured_page, macros_and_case, attribute_files, first_part_decides, kinds, names_and_contents, removed_files, missing_marks, drawn_files, first_file, own_settings, size_limits, links, half_shown, characters, reasons, sizes, processes, stops, past_the_limit,
         names_and_reports, lines_of_errors, [&] { places(exe); }, [&] { surroundings(exe); }, [&] { pages(exe); }, [&] { no_programs(exe); }, [&] { no_download(exe); }, backslashes,
#ifdef _WIN32
         [&] { windows(exe); },
#endif
        }};
    for (size_t i = 0; i < parts.size(); ++i)
        if (part.empty() || part == std::to_string(i + 1))
            for (const auto& test : parts[i]) test();
    std::cout << passed << " checks passed, " << failed << " failed\n";
    return failed || !passed ? 1 : 0;
}
