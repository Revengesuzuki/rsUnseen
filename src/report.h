// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>

#include "scan.h"

namespace rsu {

std::string text_report(const Report& r, bool all);
std::string json_report(const Report& r);
std::string markdown_report(const Report& r);

// Workflow commands that GitHub Actions turns into annotations.
std::string annotations(const Report& r);

// Stops GitHub Actions from reading commands out of file names in the text.
std::string without_commands(const std::string& text);

// Makes control and direction-changing characters visible, so that a file name
// cannot rewrite the report.
std::string visible(const std::string& s);

}  // namespace rsu
