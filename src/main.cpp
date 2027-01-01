// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <new>
#include <string>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#include "audit.h"
#include "command.h"
#include "generated.h"
#include "page.h"
#include "report.h"
#include "since.h"

namespace {

constexpr const char* kUsage =
    "usage: rsunseen [options] <base> <head>\n"
    "       rsunseen --audit [options] [<from>] <branch>\n"
    "\n"
    "Lists the changes between two commits that GitHub's pull request page\n"
    "keeps closed or does not show. Like the page, it starts from the merge base.\n"
    "\n"
    "  --repo <dir>      repository to read, default is the current directory\n"
    "  --format <name>   text, json, html or github, default is text. html is a page\n"
    "                    with the changes themselves, for example: --format html > page.html\n"
    "  --since <commit>  show what the author changed since this older version of the pull\n"
    "                    request, without the changes of the base branch, also after a\n"
    "                    force push\n"
    "  --audit           go through all merged changes of a branch, or those after <from>, and\n"
    "                    list what their pages left out, for the files that are there today\n"
    "  --all             list every file in the text report, and print every line with html\n"
    "  --direct          compare the two commits as given, without the merge base\n"
    "  --version         print the version\n"
    "  --help            print this text\n"
    "\n"
    "exit code: 0 nothing was closed by the change itself\n"
    "           1 a file that existed before is changed and closed by the same change\n"
    "           2 the check could not be done\n"
    "           with --audit it is 0 or 2\n";

int fail(const std::string& why) {
    rsu::print(stderr, "rsunseen: " + rsu::visible(why) + "\n");
    return 2;
}

// Git takes a file from the working folder when the index says that it is the one of the commit. With
// other line ends or Git LFS it holds something else there. Without an index git reads only commits.
constexpr const char* kNowhere = "/rsunseen/does/not/exist";

void print(const std::string& s) { rsu::print(stdout, s); }

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#else
    // A pipe to git would take the number of a closed stream. Nobody can write to this output, and that is an error below.
    for (int fd = 0; fd < 3; ++fd)
        if (fcntl(fd, F_GETFD) < 0 && open("/dev/null", fd == 1 ? O_RDONLY : O_RDWR) < 0) return 2;
#endif
    rsu::set_env("GIT_ATTR_NOSYSTEM", "1");
    rsu::set_env("GIT_DIFF_OPTS", "");
    // Git translates what it says about an error, and the program looks for some of these words.
    rsu::set_env("LANGUAGE", "C");
    // Replaced objects and grafts are on this machine only.
    rsu::set_env("GIT_NO_REPLACE_OBJECTS", "1");
    rsu::set_env("GIT_GRAFT_FILE", kNowhere);
    rsu::set_env("GIT_INDEX_FILE", kNowhere);
    // In a clone made with --filter git downloads what is missing, with programs that the settings of the repository can
    // name. Git 2.41 to 2.44 may not know the first variable. With the second one no way to download is allowed.
    rsu::set_env("GIT_NO_LAZY_FETCH", "1");
    rsu::set_env("GIT_ALLOW_PROTOCOL", "none");
    std::string repo = ".", format = "text", older;
    bool all = false, direct = false, history = false;
    std::vector<std::string> names;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--help" || a == "-h") return print(kUsage), 0;
        if (a == "--version")
            return print(std::string("rsunseen " RSUNSEEN_VERSION " (Linguist rules ") + rsu::kLinguistVersion + ")\n"), 0;
        if (a == "--all") all = true;
        else if (a == "--direct") direct = true;
        else if (a == "--audit") history = true;
        else if ((a == "--repo" || a == "--format" || a == "--since") && i + 1 < argc) {
            (a == "--repo" ? repo : a == "--format" ? format : older) = argv[++i];
            if (a == "--since" && older.empty()) return fail("--since needs a commit");
        }
        else if (!a.empty() && a[0] == '-') return fail("unknown or incomplete option " + a);
        else names.push_back(a);
    }
    if (names.size() != 2 && !(history && names.size() == 1)) return std::fputs(kUsage, stderr), 2;
    if (format != "text" && format != "json" && format != "html" && format != "github") return fail("unknown format " + format);

    if (history && (direct || !older.empty())) return fail("--audit does not go with --since and --direct");
    const auto add_to_summary = [](const auto& text) {
        const char* p = std::getenv("GITHUB_STEP_SUMMARY");
        if (!p || !*p) return true;
        std::ofstream f(p, std::ios::binary | std::ios::app);
        f << text();
        return bool(f.flush());
    };
    const auto written = [] {
        // A write that failed earlier leaves nothing to flush, only the error.
        return std::fflush(stdout) == 0 && !std::ferror(stdout);
    };

    rsu::stop_cleanly();
    try {
        const rsu::Git git(repo);
        if (history) {
            const std::string from = names.size() == 2 ? git.commit(names[0]) : "";
            const rsu::Audit a = rsu::audit(git, from, git.commit(names.back()));
            print(format == "json" ? rsu::audit_json(a) : format == "html" ? rsu::audit_page(git, a, all) : format == "github" ? rsu::without_commands(rsu::audit_report(a, true)) : rsu::audit_report(a, all));
            if (format == "github" && !add_to_summary([&] { return rsu::audit_summary(a); })) return fail("could not write the job summary");
            return written() ? 0 : fail("could not write the report");
        }
        std::string base = git.commit(names[0]);
        const std::string head = git.commit(names[1]);
        std::string from;
        if (!older.empty()) {
            older = git.commit(older);
            size_t count = 0;
            from = git.merge_base(base, older, &count);
            if (count > 1)
                std::fprintf(stderr, "rsunseen: %s and %s have %zu merge bases, so some changes of the base branch can stand among those of the author.\n", base.substr(0, 10).c_str(), older.substr(0, 10).c_str(), count);
        }
        if (!direct) {
            size_t count = 0;
            base = git.merge_base(base, head, &count);
            // The action gets the commit that the page starts from out of the event.
            if (count > 1 && format != "github")
                std::fprintf(stderr, "rsunseen: these commits have %zu merge bases, and this starts from %s. The page of a pull request that is older than "
                                     "one of them can start from another one and list other files.\n", count, base.substr(0, 10).c_str());
        }
        const rsu::Report r = rsu::scan(git, base, head, format == "html" || format == "github");
        rsu::Since s;
        if (!older.empty()) s = rsu::since(git, older, from, r);
        const rsu::Since* const since = older.empty() ? nullptr : &s;

        if (format == "json") {
            print(rsu::json_report(r, since));
        } else if (format == "html") {
            print(since ? rsu::since_page(git, r, s, all) : rsu::html_report(git, r, all));
        } else {
            std::string text = since ? rsu::since_report(r, s, all || format == "github") : "";
            // The action shows both.
            if (since && format == "github") text += "\n";
            if (!since || format == "github") text += rsu::text_report(r, all || format == "github");
            print(format == "github" ? rsu::without_commands(text) : text);
            if (format == "github") {
                print(rsu::annotations(r));
                const bool done = add_to_summary([&] {
                    std::string page = rsu::markdown_report(r, [&](const rsu::Item& i) { return rsu::plain_diff(git, r, i, 20000); });
                    if (since) page += rsu::since_summary(r, s, [&](const rsu::Since::File& c) { return rsu::since_diff(git, s, c, 20000); }, page.size());
                    return page;
                });
                if (!done) return fail("could not write the job summary");
            }
        }
        if (!written()) return fail("could not write the report");
        return r.hidden_here() ? 1 : 0;
    } catch (const std::bad_alloc&) {
        return std::fputs("rsunseen: not enough memory\n", stderr), 2;
    } catch (const std::exception& e) {
        return fail(e.what());
    }
}
