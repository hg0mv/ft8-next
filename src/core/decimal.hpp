// SPDX-License-Identifier: GPL-3.0-or-later
// FT-8 Next - numbers in data files (ADIF, cty.dat) always have a decimal
// point; atof would follow the user's locale and stop at it under a comma one.
#pragma once
#include <locale>
#include <sstream>
#include <string>

namespace ft8 {

// The number at the start of 'text'; 0 if there is none.
inline double parseDecimal(const std::string& text)
{
    std::istringstream in(text);
    in.imbue(std::locale::classic());
    double value = 0;
    in >> value;
    return value;
}

} // namespace ft8
