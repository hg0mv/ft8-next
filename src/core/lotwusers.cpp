// SPDX-License-Identifier: GPL-3.0-or-later
#include "lotwusers.hpp"

namespace ft8 {

namespace {
bool isDate(std::string_view d)
{
    if (d.size() != 10)
        return false;
    for (size_t i = 0; i < d.size(); ++i)
        if (i == 4 || i == 7 ? d[i] != '-' : d[i] < '0' || d[i] > '9')
            return false;
    return true;
}
} // namespace

int LotwUsers::load(std::string_view csv, std::string_view cutoff)
{
    users_.clear();
    while (!csv.empty()) {
        const size_t end = csv.find('\n');
        const std::string_view line = csv.substr(0, end);
        csv.remove_prefix(end == std::string_view::npos ? csv.size() : end + 1);
        const size_t comma = line.find(',');
        if (comma == std::string_view::npos || comma == 0)
            continue;
        const std::string_view date = line.substr(comma + 1, 10);
        // ISO dates compare correctly as text.
        if (isDate(date) && date >= cutoff)
            users_.insert_or_assign(std::string(line.substr(0, comma)), std::string(date));
    }
    return static_cast<int>(users_.size());
}

std::string LotwUsers::lastUpload(const std::string& call) const
{
    const auto it = users_.find(call);
    return it == users_.end() ? std::string() : it->second;
}

} // namespace ft8
