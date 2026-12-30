// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>

namespace om {

// The select screen's character grid, in screen pixels.
struct SelectGrid {
    int columns = 5;
    int rows = 2;
    double x = 90;
    double y = 170;
    double cellW = 27;
    double cellH = 27;
    double gap = 2;
    double scale = 1; 
};

// The motif's grid resized to columns x rows (0 keeps the motif's). It stays centred where the motif put it and
// shrinks its cells so it never gets taller than the motif's grid, or wider than the screen.
inline SelectGrid resizeGrid(const SelectGrid& motif, int columns, int rows, double screenWidth) {
    SelectGrid g = motif;
    if (columns > 0) g.columns = columns;
    if (rows > 0) g.rows = rows;
    if (g.columns == motif.columns && g.rows == motif.rows) return g;
    auto span = [&](int count, double cell) { return count * cell + (count - 1) * motif.gap; };
    double wide = span(g.columns, motif.cellW);
    double tall = span(g.rows, motif.cellH);
    g.scale = std::min({1.0, (screenWidth - 2 * motif.gap) / wide, span(motif.rows, motif.cellH) / tall});
    g.cellW *= g.scale;
    g.cellH *= g.scale;
    g.gap *= g.scale;
    g.x = std::clamp(motif.x + (span(motif.columns, motif.cellW) - wide * g.scale) / 2, 0.0,
                     std::max(0.0, screenWidth - wide * g.scale));
    return g;
}

}
