#pragma once
// The request file's first line. The contest's files start with From,To. A file that starts straight with a request, or spells
// the names in another case or with spaces around them, is read too, so that a format detail never stops the whole run.
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <vector>
namespace pango::c100header {
inline constexpr std::size_t kMissing = static_cast<std::size_t>(-1);
inline std::string folded(const std::string& text) {
    std::size_t begin = 0, end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t')) ++begin;
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t')) --end;
    std::string out = text.substr(begin, end - begin);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}
// True when the line is a request rather than column names: it starts with a cell name and has a comma.
inline bool is_request(const std::string& line) {
    return line.rfind("SRB_", 0) == 0 && line.find(',') != std::string::npos;
}
// Where name is among the fields, ignoring case and spaces around it.
inline std::size_t column(const std::vector<std::string>& fields, const std::string& name) {
    const auto want = folded(name);
    for (std::size_t i = 0; i < fields.size(); ++i)
        if (folded(fields[i]) == want) return i;
    return kMissing;
}
}
