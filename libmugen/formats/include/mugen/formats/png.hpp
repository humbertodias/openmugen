// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace om {

// A decoded PNG: palette images keep their indices, every other kind becomes 0xAARRGGBB.
struct PngImage {
    int width = 0;
    int height = 0;
    bool indexed = false;
    std::vector<uint8_t> indices;    // indexed: one palette index per pixel
    std::vector<uint32_t> palette;   // indexed: PLTE with tRNS alpha, as 0xAARRGGBB
    std::vector<uint32_t> rgba;      // otherwise
};

// Decodes a whole PNG file held in memory; throws std::runtime_error on anything it cannot read.
PngImage decodePng(const uint8_t* data, size_t size);
inline PngImage decodePng(const std::string& data) {
    return decodePng(reinterpret_cast<const uint8_t*>(data.data()), data.size());
}

// Inflates a zlib stream (RFC 1950 around RFC 1951 deflate).
std::vector<uint8_t> inflateZlib(const uint8_t* data, size_t size);
// A zlib stream of data: deflate with the fixed Huffman codes and matches found by hashing (RFC 1951, 3.2.6).
std::vector<uint8_t> deflateZlib(const uint8_t* data, size_t size);

// An 8-bit RGBA PNG of colors given row by row as 0xAARRGGBB, which decodePng reads back as the same colors.
// Throws std::invalid_argument when width or height isn't positive or colors doesn't hold width * height.
std::string encodePng(int width, int height, const std::vector<uint32_t>& colors);

}
