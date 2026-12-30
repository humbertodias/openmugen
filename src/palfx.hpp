// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace om {

// Per channel of a 0xAARRGGBB colour; the alpha byte is kept.
template <typename F> uint32_t mapChannels(uint32_t c, F f) {
    uint32_t out = c & 0xFF000000u;
    for (int i = 0; i < 3; ++i) {
        int shift = 16 - i * 8;
        int value = static_cast<int>(std::lround(f(i, static_cast<double>((c >> shift) & 255))));
        out |= static_cast<uint32_t>(std::clamp(value, 0, 255)) << shift;
    }
    return out;
}

// Grays a colour by 256 - amount (256: unchanged, 0: gray) and inverts it when asked.
inline uint32_t desaturate(uint32_t c, int amount, bool invert) {
    if (amount >= 256 && !invert) return c;
    double gray = ((c >> 16) & 255) * 0.299 + ((c >> 8) & 255) * 0.587 + (c & 255) * 0.114;
    return mapChannels(c, [&](int, double v) {
        double mixed = gray + (v - gray) * std::clamp(amount, 0, 256) / 256.0;
        return invert ? 255 - mixed : mixed;
    });
}

// A colour change for a while (PalFX, AllPalFX, BGPalFX): color and invertall first, then
// (channel + add + sinadd * sin(2 pi elapsed / period)) * mul / 256.
struct PalFx {
    int time = 0;  // ticks left; negative: until replaced
    int elapsed = 0;
    int add[3] = {0, 0, 0};
    int mul[3] = {256, 256, 256};
    int sinAdd[3] = {0, 0, 0};
    int period = 0;
    int color = 256;
    bool invert = false;

    bool active() const { return time != 0; }

    void tick() {
        if (time > 0) --time;
        ++elapsed;
    }

    uint32_t apply(uint32_t c) const {
        double wave = period > 0 ? std::sin(2 * 3.14159265358979323846 * elapsed / period) : 0;
        return mapChannels(desaturate(c, color, invert),
                           [&](int i, double v) { return (v + add[i] + sinAdd[i] * wave) * mul[i] / 256.0; });
    }
};

}
