// SPDX-License-Identifier: GPL-3.0-or-later
#include "drawn.h"

#include <algorithm>
#include <iterator>

namespace rsu {
namespace {

using sv = std::string_view;
using namespace std::string_view_literals;

// Text whose first element is <svg>, and that ends with a tag or a comment.
bool svg(sv d) {
    const auto starts = [&](sv s) { return d.substr(0, s.size()) == s; };
    if (starts("\xEF\xBB\xBF")) d.remove_prefix(3);
    const size_t last = d.find_last_not_of(" \t\r\n");
    if (last == sv::npos || d[last] != '>') return false;
    for (;;) {
        d.remove_prefix(std::min(d.find_first_not_of(" \t\r\n"), d.size()));
        size_t end = 0;
        if (starts("<!--")) end = d.find("-->", 4);
        else if (starts("<?")) end = d.find("?>");
        else if (starts("<!DOCTYPE")) {
            end = d.find('>');
            if (d.substr(0, end).find('[') != sv::npos) end = d.find('>', d.find("]"));  // it can define entities, each with a > of its own
        } else break;
        if (end == sv::npos) return false;
        d.remove_prefix(d.find('>', end) + 1);
    }
    if (!starts("<")) return false;
    sv name = d.substr(1, d.find_first_of(" \t\r\n/>", 1) - 1);
    name.remove_prefix(name.find(':') + 1);
    return name == "svg";
}

}  // namespace

Form form(sv path) {
    std::string e(path.substr(std::min(path.rfind('.'), path.size())));
    for (char& c : e)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    if (e == ".svg") return Form::Svg;
    for (const char* p : {".png", ".jpg", ".jpeg", ".gif", ".bmp", ".ico", ".webp"})
        if (e == p) return Form::Picture;
    if (e == ".tif" || e == ".tiff") return Form::Tiff;  // a picture to the page, but Chrome cannot draw it
    return e == ".pdf" ? Form::Never : Form::Lines;
}

bool is_picture(sv d) {
    const auto at = [&](size_t i, sv s) { return d.size() >= i + s.size() && d.substr(i, s.size()) == s; };
    if (at(0, "GIF87a") || at(0, "GIF89a")) return d.size() > 9 && !at(6, "\0\0"sv) && !at(8, "\0\0"sv);  // width and height
    return at(0, "\x89PNG\r\n\x1a\n") || at(0, "\xFF\xD8\xFF") || (at(0, "BM") && at(6, "\0\0"sv)) || at(0, "\0\0\1\0"sv) || at(0, "\0\0\2\0"sv) ||
           (at(0, "RIFF") && at(8, "WEBP")) || at(4, "ftypavif") || at(4, "ftypavis");
}

bool is_pointer(sv data) {
    const auto only = [](sv s, sv letters) { return !s.empty() && s.find_first_not_of(letters) == sv::npos; };
    for (bool first = true; !data.empty(); first = false) {
        const size_t end = std::min(data.find('\n'), data.size()), space = data.find(' ');
        if (space > end) return false;
        const sv key = data.substr(0, space);
        sv value = data.substr(space + 1, end - space - 1);
        if (value.ends_with('\r')) value.remove_suffix(1);
        if (first) {
            // The last two are from before the first release.
            const sv starts[] = {"https://git-lfs.github.com/spec/v", "https://hawser.github.com/spec/v", "http://git-media.io/v/"};
            const auto start = std::find_if(std::begin(starts), std::end(starts), [&](sv s) { return value.starts_with(s); });
            if (key != "version" || start == std::end(starts) || !only(value.substr(start->size()), "0123456789")) return false;
        } else if (key == "oid" || key.starts_with("ext-")) {
            if (!value.starts_with("sha256:") || !only(value.substr(7), "0123456789abcdef")) return false;
        } else if (key != "size" || !only(value, "0123456789")) {
            return false;
        }
        data.remove_prefix(std::min(end + 1, data.size()));
        if (data.empty()) return !first;
    }
    return false;
}

bool fits_name(sv path, sv data) {
    if (is_pointer(data)) return true;
    switch (form(path)) {
        case Form::Svg: return svg(data);
        case Form::Picture: return is_picture(data);
        case Form::Tiff: return data.substr(0, 4) == "II*\0"sv || data.substr(0, 4) == "MM\0*"sv || is_picture(data);
        case Form::Never: return data.substr(0, 5) == "%PDF-";
        case Form::Lines: break;
    }
    return true;
}

std::string outside_tags(sv d) {
    std::string out;
    while (!d.empty()) {
        const auto starts = [&](sv s) { return d.substr(0, s.size()) == s; };
        const bool tag = starts("<") && !starts("<!--") && (!starts("<?") || starts("<?xml ")) && !starts("<![CDATA[");
        const sv stop = starts("<!--") ? "-->" : starts("<?") ? "?>" : starts("<![CDATA[") ? "]]>" : tag ? ">" : "<";
        const size_t end = std::min(d.find(stop, 1), d.size());
        if (!tag) out += d.substr(0, end);
        out += ' ';
        d.remove_prefix(stop == "<" ? end : std::min(end + stop.size(), d.size()));
    }
    return out;
}

bool is_mostly_text(sv data) {
    const auto odd = std::count_if(data.begin(), data.end(), [](char c) { return c >= 0 && c < ' ' && c != '\t' && c != '\n' && c != '\r'; });
    return size_t(odd) * 20 < data.size();
}

}  // namespace rsu
