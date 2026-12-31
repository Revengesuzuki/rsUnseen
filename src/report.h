// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "audit.h"
#include "scan.h"
#include "since.h"

namespace rsu {

// One sentence about how many files have something to look at.
std::string summary(const Report& r);

std::string text_report(const Report& r, bool all);
std::string json_report(const Report& r, const Since* since = nullptr);
// diff gives the lines of an error or a notice, as many as fit.
std::string markdown_report(const Report& r, const std::function<std::string(const Item&)>& diff = {});

// The files that the author changed since an older version, and what the page does not show of them.
std::string since_report(const Report& r, const Since& s, bool all);
// used is the size of what stands in the job summary already.
std::string since_summary(const Report& r, const Since& s, const std::function<std::string(const Since::File&)>& diff, size_t used);

// The sentences at the top of these two and of the page.
std::vector<std::string> since_lines(const Report& r, const Since& s);
// What to know about one of the files.
std::vector<std::string> since_notes(const Since::File& f);

// The history of a project, one entry for each file that is there today.
std::string audit_report(const Audit& a, bool all);
std::string audit_json(const Audit& a);
std::string audit_summary(const Audit& a);  // for the job summary
std::vector<std::string> audit_lines(const Audit& a);
std::string audit_title(const Audit::File& f);  // files with the same one stand together
// What to know about one of these files.
std::vector<std::string> audit_notes(const Audit& a, const Audit::File& f);

// Workflow commands that GitHub Actions turns into annotations.
std::string annotations(const Report& r);

// Stops GitHub Actions from reading commands out of file names in the text.
std::string without_commands(const std::string& text);

// Makes control and direction-changing characters visible, so that a file name
// cannot rewrite the report.
std::string visible(const std::string& s);

}  // namespace rsu
