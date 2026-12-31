// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <climits>
#include <cmath>

namespace om {

// A number from a file or a CNS expression as an int. static_cast<int> is undefined behavior for NaN and for
// values beyond int's range, which a broken or hostile file can give: here NaN is 0 and those values stop at
// int's ends. Other values are truncated toward zero, as static_cast<int> does.
inline int toInt(double v) {
    if (std::isnan(v)) return 0;
    if (v >= static_cast<double>(INT_MAX)) return INT_MAX;
    if (v <= static_cast<double>(INT_MIN)) return INT_MIN;
    return static_cast<int>(v);
}

}
