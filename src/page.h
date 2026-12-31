// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>

#include "audit.h"
#include "git.h"
#include "scan.h"
#include "since.h"

namespace rsu {

// The changes that the pull request page leaves out, as one HTML file that needs nothing else.
// Long ones are cut unless all is set, and the page says so. r has to come from scan() with keep.
std::string html_report(const Git& git, const Report& r, bool all);

// The same change as text, for a Markdown code block. Ends after about so many bytes.
std::string plain_diff(const Git& git, const Report& r, const Item& i, size_t bytes);

// The same two for what the author changed since an older version.
std::string since_page(const Git& git, const Report& r, const Since& s, bool all);
std::string since_diff(const Git& git, const Since& s, const Since::File& f, size_t bytes);

// The lines of the changes that an audit found, for each file the one that matters most.
std::string audit_page(const Git& git, const Audit& a, bool all);

}  // namespace rsu
