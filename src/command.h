// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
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

}  // namespace rsu
