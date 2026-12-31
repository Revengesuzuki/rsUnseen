// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace rsu {

struct ProcessResult {
    int status = -1;       // exit code, -1 when the program could not be started
    std::string out;
    std::string err;
};

// Runs a program without a shell, feeds it input and collects both streams.
ProcessResult run_process(const std::vector<std::string>& args, const std::string& input = {});

// An empty value removes the variable.
void set_env(const char* name, const std::string& value);

// One folder of its own among the temporary files, only for this user. It goes away with the object, and also when
// somebody stops the program, once stop_cleanly() was called.
class TempFolder {
public:
    TempFolder();
    ~TempFolder();
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;
    const std::filesystem::path& path() const { return path_; }  // empty when there is no place for it

private:
    std::filesystem::path path_;
};

// From now on Ctrl+C, or the signal that a cancelled job gets, ends git and removes the folder first.
void stop_cleanly();

// Writes text in UTF-8. A console of Windows has another encoding, and gets the text in UTF-16.
void print(std::FILE* to, const std::string& text);

}  // namespace rsu
