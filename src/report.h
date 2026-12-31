// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include <string>

#include "scan.h"

namespace rsu {

// One sentence about how many files have something to look at.
std::string summary(const Report& r);

std::string text_report(const Report& r, bool all);
std::string json_report(const Report& r);
// diff gives the lines of an error or a notice, as many as fit.
std::string markdown_report(const Report& r, const std::function<std::string(const Item&)>& diff = {});

// Workflow commands that GitHub Actions turns into annotations.
std::string annotations(const Report& r);

// Stops GitHub Actions from reading commands out of file names in the text.
std::string without_commands(const std::string& text);

// Makes control and direction-changing characters visible, so that a file name
// cannot rewrite the report.
std::string visible(const std::string& s);

}  // namespace rsu
