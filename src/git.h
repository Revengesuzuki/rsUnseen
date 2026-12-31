// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "characters.h"

namespace rsu {

// Something could not be checked. The program ends with exit code 2.
struct CheckError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Change {
    char status = 'M';  // A D M R C T
    std::string old_mode, new_mode;
    std::string old_id, new_id;
    std::string old_path, new_path;

    // Size of the diff as GitHub counts it: hunk headers, context, changes
    // and "\ No newline" lines.
    long lines = 0;
    long bytes = 0;
    long added = 0;
    long removed = 0;
    bool binary = false;
    size_t from = 0, to = 0;  // its part of the diff

    // Characters in the added lines that the page does not show, see characters.h. Lines that
    // are not in UTF-8 and may have some count too.
    size_t hidden = 0, hidden_lines = 0;
    size_t hidden_line = 0;  // the first line that has one
    unsigned hidden_first = 0;

    // Other lines that may have some if the file is what the guess says.
    struct Lines {
        size_t count = 0, first = 0;
    };
    std::array<Lines, kGuesses> unsure{};
};

// Git looks for a zero byte in this part of a file only.
bool is_binary(std::string_view data);

enum class Mark { None, Generated, NotGenerated };

class Git {
public:
    explicit Git(std::string dir);

    std::string commit(const std::string& name) const;
    // Two branches that were merged into each other have more than one. This is the newest.
    std::string merge_base(const std::string& a, const std::string& b, size_t* count = nullptr) const;
    std::vector<Change> changes(const std::string& base, const std::string& head, std::string* diff = nullptr) const;

    // The diff of two files with these ids, as text whatever is in them. An empty id is no file.
    std::string text_diff(const std::string& old_id, const std::string& new_id) const;

    // Every file of that commit.
    void each_file(const std::string& commit, const std::function<void(const std::string& id, const std::string& path)>& found) const;

    // The files of that commit that have one of these ids, with their paths.
    std::multimap<std::string, std::string> files_with(const std::string& commit, const std::set<std::string>& ids) const;

    // linguist-generated for each path, read from the .gitattributes files of that commit.
    std::map<std::string, Mark> marks(const std::string& commit, const std::vector<std::string>& paths) const;

    // The line of one .gitattributes file that marks each path. attributes is its
    // path and id its content. Stops after a number of lines, and leaves out paths
    // that no line in this file marks.
    std::map<std::string, size_t> mark_lines(const std::string& commit, const std::string& attributes, const std::string& id,
                                             std::set<std::string> paths, size_t limit) const;

    std::map<std::string, std::string> blobs(const std::vector<std::string>& ids) const;

    // Reads files about 64 MB at a time, for pictures and programs. Leaves out those
    // with more than largest bytes. More than 512 MB are always binary to git.
    void each(const std::set<std::string>& ids, const std::function<void(const std::string& id, const std::string& data)>& read,
              unsigned long long largest = 512ull << 20) const;

private:
    bool filtered() const;  // made with git clone --filter, so files can be missing
    CheckError unreadable(const std::string& id) const;
    std::string call(std::vector<std::string> args, const std::string& input, const char* what) const;
    std::vector<std::string> macros(const std::string& commit) const;
    std::map<std::string, Mark> ask(std::vector<std::string> options, const std::vector<std::string>& paths) const;
    std::string dir_;
    std::string empty_tree_;
    std::set<std::string> local_words_;  // attributes and macros named in info/attributes
};

}  // namespace rsu
