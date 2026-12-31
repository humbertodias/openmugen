// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <limits>

namespace om {

// Where the fighters may go and start, and how far the camera zooms: read from a stage's DEF.
struct Bounds {
    double left = -200;
    double right = 200;
    double halfScreen = 160;
    double startLeft = -70;
    double startRight = 70;
    // Where the partners (P3 on the left team, P4 on the right) start; NaN: 30 pixels behind their leader.
    double partnerLeft = std::numeric_limits<double>::quiet_NaN();
    double partnerRight = std::numeric_limits<double>::quiet_NaN();
    double zoomIn = 1;   // the closest the camera gets, 1 or more
    double zoomOut = 1;  // the furthest, 1 or less
    double startZoom = 1;
};

}
