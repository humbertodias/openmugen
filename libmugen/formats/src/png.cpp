// SPDX-License-Identifier: MIT

#include <mugen/formats/png.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <stdexcept>

namespace om {

namespace {

[[noreturn]] void fail(const char* what) { throw std::runtime_error(std::string("PNG: ") + what); }

// Bits come least significant first, as deflate packs them.
struct Bits {
    const uint8_t* data;
    size_t size;
    size_t at = 0;
    uint32_t buffer = 0;
    int count = 0;

    uint32_t take(int n) {
        while (count < n) {
            if (at >= size) fail("deflate data ends early");
            buffer |= static_cast<uint32_t>(data[at++]) << count;
            count += 8;
        }
        uint32_t value = buffer & ((1u << n) - 1);
        buffer >>= n;
        count -= n;
        return value;
    }
    void align() {
        buffer >>= count % 8;
        count -= count % 8;
    }
};

// A canonical Huffman code, decoded a bit at a time by code length.
struct Huffman {
    std::array<uint16_t, 16> counts{};
    std::vector<uint16_t> symbols;

    explicit Huffman(const std::vector<uint8_t>& lengths) {
        for (uint8_t length : lengths) ++counts[length];
        counts[0] = 0;
        std::array<uint16_t, 16> offsets{};
        for (int i = 1; i < 16; ++i) offsets[i] = offsets[i - 1] + counts[i - 1];
        symbols.resize(lengths.size());
        for (size_t s = 0; s < lengths.size(); ++s)
            if (lengths[s]) symbols[offsets[lengths[s]]++] = static_cast<uint16_t>(s);
    }

    int decode(Bits& in) const {
        int code = 0, first = 0, index = 0;
        for (int length = 1; length < 16; ++length) {
            code |= static_cast<int>(in.take(1));
            int count = counts[length];
            if (code - first < count) return symbols[index + code - first];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        fail("bad Huffman code");
    }
};

const uint16_t lengthBase[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                               31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const uint8_t lengthExtra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const uint16_t distanceBase[] = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                 33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const uint8_t distanceExtra[] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

void inflateBlock(Bits& in, std::vector<uint8_t>& out, const Huffman& literals, const Huffman& distances) {
    for (;;) {
        int symbol = literals.decode(in);
        if (symbol < 256) {
            out.push_back(static_cast<uint8_t>(symbol));
            continue;
        }
        if (symbol == 256) return;
        symbol -= 257;
        if (symbol >= 29) fail("bad length code");
        size_t length = lengthBase[symbol] + in.take(lengthExtra[symbol]);
        int code = distances.decode(in);
        if (code >= 30) fail("bad distance code");
        size_t distance = distanceBase[code] + in.take(distanceExtra[code]);
        if (distance > out.size()) fail("distance before the start");
        size_t from = out.size() - distance;
        for (size_t i = 0; i < length; ++i) out.push_back(out[from + i]);
    }
}

uint32_t be32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 |
           p[3];
}

int paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

// Bits put least significant first, as deflate packs them.
struct BitWriter {
    std::vector<uint8_t> out;
    uint32_t buffer = 0;
    int count = 0;

    void put(uint32_t value, int bits) {
        buffer |= value << count;
        count += bits;
        while (count >= 8) {
            out.push_back(static_cast<uint8_t>(buffer));
            buffer >>= 8;
            count -= 8;
        }
    }
    // A Huffman code, whose bits go most significant first.
    void code(uint32_t value, int bits) {
        uint32_t reversed = 0;
        for (int i = 0; i < bits; ++i) reversed |= ((value >> i) & 1u) << (bits - 1 - i);
        put(reversed, bits);
    }
    void flush() {
        if (count > 0) put(0, 8 - count);
    }
};

// A literal or length symbol in the fixed code (RFC 1951, 3.2.6).
void fixedSymbol(BitWriter& bits, int symbol) {
    if (symbol < 144) bits.code(0x30 + symbol, 8);
    else if (symbol < 256) bits.code(0x190 + symbol - 144, 9);
    else if (symbol < 280) bits.code(symbol - 256, 7);
    else bits.code(0xC0 + symbol - 280, 8);
}

void fixedMatch(BitWriter& bits, int length, int distance) {
    int l = 28;
    while (lengthBase[l] > length) --l;
    fixedSymbol(bits, 257 + l);
    bits.put(static_cast<uint32_t>(length - lengthBase[l]), lengthExtra[l]);
    int d = 29;
    while (distanceBase[d] > distance) --d;
    bits.code(static_cast<uint32_t>(d), 5);
    bits.put(static_cast<uint32_t>(distance - distanceBase[d]), distanceExtra[d]);
}

uint32_t adler32(const uint8_t* data, size_t size) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < size; ++i) {
        a = (a + data[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

uint32_t crc32(const uint8_t* data, size_t size, uint32_t crc = 0) {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[n] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

}

std::vector<uint8_t> deflateZlib(const uint8_t* data, size_t size) {
    BitWriter bits;
    bits.out = {0x78, 0x01};  // deflate, 32 KB window, no dictionary
    bits.put(1, 1);           // the last block
    bits.put(1, 2);           // fixed codes
    constexpr size_t window = 32768, maxLength = 258, tries = 64;
    constexpr size_t none = static_cast<size_t>(-1);
    std::vector<size_t> head(1 << 15, none), previous(size, none);
    auto hash = [&](size_t i) { return ((data[i] << 10) ^ (data[i + 1] << 5) ^ data[i + 2]) & 0x7FFF; };
    auto insert = [&](size_t i) {
        if (i + 2 >= size) return;
        size_t h = hash(i);
        previous[i] = head[h];
        head[h] = i;
    };
    for (size_t i = 0; i < size;) {
        size_t best = 0, from = 0;
        if (i + 2 < size) {
            size_t candidate = head[hash(i)];
            for (size_t n = 0; candidate != none && i - candidate <= window && n < tries; ++n) {
                size_t length = 0;
                while (length < maxLength && i + length < size && data[candidate + length] == data[i + length])
                    ++length;
                if (length > best) {
                    best = length;
                    from = candidate;
                }
                candidate = previous[candidate];
            }
        }
        if (best >= 3) {
            fixedMatch(bits, static_cast<int>(best), static_cast<int>(i - from));
            for (size_t k = 0; k < best; ++k) insert(i + k);
            i += best;
        } else {
            fixedSymbol(bits, data[i]);
            insert(i);
            ++i;
        }
    }
    fixedSymbol(bits, 256);
    bits.flush();
    uint32_t check = adler32(data, size);
    for (int shift = 24; shift >= 0; shift -= 8) bits.out.push_back(static_cast<uint8_t>(check >> shift));
    return bits.out;
}

std::string encodePng(int width, int height, const std::vector<uint32_t>& colors) {
    if (width <= 0 || height <= 0 || colors.size() != static_cast<size_t>(width) * height)
        throw std::invalid_argument("a PNG needs a positive size and a color for each pixel");
    // Each row: filter 0 (none), then red, green, blue and alpha of each pixel.
    std::vector<uint8_t> rows;
    rows.reserve(static_cast<size_t>(height) * (static_cast<size_t>(width) * 4 + 1));
    for (int y = 0; y < height; ++y) {
        rows.push_back(0);
        for (int x = 0; x < width; ++x) {
            uint32_t c = colors[static_cast<size_t>(y) * width + x];
            for (int shift : {16, 8, 0, 24}) rows.push_back(static_cast<uint8_t>(c >> shift));
        }
    }
    std::string out("\x89PNG\r\n\x1a\n", 8);
    auto u32 = [](std::string& to, uint32_t v) {
        for (int shift = 24; shift >= 0; shift -= 8) to.push_back(static_cast<char>((v >> shift) & 0xFF));
    };
    auto chunk = [&](const char* type, const std::string& body) {
        u32(out, static_cast<uint32_t>(body.size()));
        std::string typed = std::string(type, 4) + body;
        out += typed;
        u32(out, crc32(reinterpret_cast<const uint8_t*>(typed.data()), typed.size()));
    };
    std::string header;
    u32(header, static_cast<uint32_t>(width));
    u32(header, static_cast<uint32_t>(height));
    header += std::string("\x08\x06\x00\x00\x00", 5);  // 8 bits, RGBA, deflate, adaptive filters, no interlace
    chunk("IHDR", header);
    std::vector<uint8_t> packed = deflateZlib(rows.data(), rows.size());
    chunk("IDAT", std::string(packed.begin(), packed.end()));
    chunk("IEND", "");
    return out;
}

std::vector<uint8_t> inflateZlib(const uint8_t* data, size_t size) {
    if (size < 2 || (data[0] & 15) != 8 || ((data[0] << 8) | data[1]) % 31 != 0) fail("not a zlib stream");
    if (data[1] & 32) fail("zlib preset dictionary");
    Bits in{data + 2, size - 2};
    std::vector<uint8_t> out;
    bool last = false;
    while (!last) {
        last = in.take(1);
        int type = static_cast<int>(in.take(2));
        if (type == 0) {
            in.align();
            uint32_t length = in.take(16);
            uint32_t check = in.take(16);
            if ((length ^ 0xFFFF) != check) fail("bad stored block");
            for (uint32_t i = 0; i < length; ++i) out.push_back(static_cast<uint8_t>(in.take(8)));
        } else if (type == 1) {
            std::vector<uint8_t> lengths(288);
            for (int i = 0; i < 288; ++i) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            static const Huffman literals(lengths);
            static const Huffman distances(std::vector<uint8_t>(30, 5));
            inflateBlock(in, out, literals, distances);
        } else if (type == 2) {
            size_t literalCount = in.take(5) + 257;
            size_t distanceCount = in.take(5) + 1;
            size_t codeCount = in.take(4) + 4;
            static const int order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            std::vector<uint8_t> codeLengths(19);
            for (size_t i = 0; i < codeCount; ++i) codeLengths[order[i]] = static_cast<uint8_t>(in.take(3));
            Huffman codes(codeLengths);
            std::vector<uint8_t> lengths;
            while (lengths.size() < literalCount + distanceCount) {
                int symbol = codes.decode(in);
                if (symbol < 16) {
                    lengths.push_back(static_cast<uint8_t>(symbol));
                    continue;
                }
                uint8_t repeated = 0;
                size_t times = 0;
                if (symbol == 16) {
                    if (lengths.empty()) fail("repeat with nothing before");
                    repeated = lengths.back();
                    times = 3 + in.take(2);
                } else {
                    times = symbol == 17 ? 3 + in.take(3) : 11 + in.take(7);
                }
                lengths.insert(lengths.end(), times, repeated);
            }
            if (lengths.size() != literalCount + distanceCount) fail("code lengths overrun");
            Huffman literals({lengths.begin(), lengths.begin() + static_cast<long>(literalCount)});
            Huffman distances({lengths.begin() + static_cast<long>(literalCount), lengths.end()});
            inflateBlock(in, out, literals, distances);
        } else {
            fail("bad block type");
        }
    }
    return out;
}

PngImage decodePng(const uint8_t* data, size_t size) {
    static const uint8_t signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (size < 8 || !std::equal(signature, signature + 8, data)) fail("missing signature");
    PngImage image;
    int depth = 0, colorType = -1, interlace = 0;
    std::vector<uint8_t> compressed;
    std::vector<uint8_t> alphas;
    for (size_t at = 8; at + 12 <= size;) {
        uint32_t length = be32(data + at);
        std::string type(reinterpret_cast<const char*>(data + at + 4), 4);
        const uint8_t* body = data + at + 8;
        if (length > size - at - 12) fail("chunk past the end");
        if (type == "IHDR" && length >= 13) {
            image.width = static_cast<int>(be32(body));
            image.height = static_cast<int>(be32(body + 4));
            depth = body[8];
            colorType = body[9];
            interlace = body[12];
        } else if (type == "PLTE") {
            for (uint32_t i = 0; i + 2 < length; i += 3)
                image.palette.push_back(0xFF000000u | body[i] << 16 | body[i + 1] << 8 | body[i + 2]);
        } else if (type == "tRNS") {
            alphas.assign(body, body + length);
        } else if (type == "IDAT") {
            compressed.insert(compressed.end(), body, body + length);
        } else if (type == "IEND") {
            break;
        }
        at += 12 + length;
    }
    if (image.width <= 0 || image.height <= 0 || image.width > 8192 || image.height > 8192) fail("bad size");
    static const int channelsOf[] = {1, 0, 3, 1, 2, 0, 4};  // by color type: gray, -, RGB, palette, gray+alpha, -, RGBA
    int channels = colorType >= 0 && colorType <= 6 ? channelsOf[colorType] : 0;
    bool power = depth >= 1 && (depth & (depth - 1)) == 0;  // 1, 2, 4, 8 or 16
    bool depthOk = colorType == 3   ? power && depth <= 8
                   : colorType == 0 ? power && depth <= 16
                                    : depth == 8 || depth == 16;
    if (!channels || !depthOk) fail("unsupported color type or depth");
    std::vector<uint8_t> raw = inflateZlib(compressed.data(), compressed.size());

    image.indexed = colorType == 3;
    for (size_t i = 0; i < alphas.size() && image.indexed && i < image.palette.size(); ++i)
        image.palette[i] = (image.palette[i] & 0xFFFFFFu) | static_cast<uint32_t>(alphas[i]) << 24;
    size_t pixels = static_cast<size_t>(image.width) * image.height;
    if (image.indexed) image.indices.assign(pixels, 0);
    else image.rgba.assign(pixels, 0);

    int bitsPerPixel = channels * depth;
    size_t bytesPerPixel = std::max(1, bitsPerPixel / 8);
    // A sample at bit depth 1 to 16, scaled to 8 bits for colors (indices stay as they are).
    auto sample = [&](const uint8_t* row, size_t index, bool scale) -> int {
        if (depth == 8) return row[index];
        if (depth == 16) return row[index * 2];
        size_t bit = index * depth;
        int value = (row[bit / 8] >> (8 - depth - bit % 8)) & ((1 << depth) - 1);
        return scale ? value * 255 / ((1 << depth) - 1) : value;
    };
    auto store = [&](const uint8_t* row, int column, int x, int y) {
        size_t at = static_cast<size_t>(y) * image.width + x;
        size_t first = static_cast<size_t>(column) * channels;
        if (image.indexed) {
            image.indices[at] = static_cast<uint8_t>(sample(row, first, false));
            return;
        }
        int r, g, b, a = 255;
        if (channels <= 2) {
            r = g = b = sample(row, first, true);
            if (channels == 2) a = sample(row, first + 1, true);
            if (colorType == 0 && alphas.size() >= 2) {
                int key = (alphas[0] << 8 | alphas[1]) >> (depth == 16 ? 8 : 0);
                if (sample(row, first, false) == (depth == 16 ? key : key & ((1 << depth) - 1))) a = 0;
            }
        } else {
            r = sample(row, first, true);
            g = sample(row, first + 1, true);
            b = sample(row, first + 2, true);
            if (channels == 4) a = sample(row, first + 3, true);
            else if (alphas.size() >= 6 && depth == 8 && r == alphas[1] && g == alphas[3] && b == alphas[5]) a = 0;
        }
        image.rgba[at] = static_cast<uint32_t>(a) << 24 | r << 16 | g << 8 | b;
    };

    // Adam7 passes for interlaced images; one pass covering everything otherwise.
    static const int passes[7][4] = {{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4},
                                     {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}};
    static const int whole[1][4] = {{0, 0, 1, 1}};
    const int (*plan)[4] = interlace ? passes : whole;
    int planCount = interlace ? 7 : 1;
    size_t at = 0;
    for (int p = 0; p < planCount; ++p) {
        int startX = plan[p][0], startY = plan[p][1], stepX = plan[p][2], stepY = plan[p][3];
        int columns = image.width > startX ? (image.width - startX + stepX - 1) / stepX : 0;
        int rows = image.height > startY ? (image.height - startY + stepY - 1) / stepY : 0;
        if (!columns || !rows) continue;
        size_t stride = (static_cast<size_t>(columns) * bitsPerPixel + 7) / 8;
        std::vector<uint8_t> previous(stride, 0), row(stride);
        for (int r = 0; r < rows; ++r) {
            if (at + 1 + stride > raw.size()) fail("image data ends early");
            int filter = raw[at++];
            for (size_t i = 0; i < stride; ++i) {
                int x = raw[at + i];
                int left = i >= bytesPerPixel ? row[i - bytesPerPixel] : 0;
                int up = previous[i];
                int corner = i >= bytesPerPixel ? previous[i - bytesPerPixel] : 0;
                switch (filter) {
                    case 0: break;
                    case 1: x += left; break;
                    case 2: x += up; break;
                    case 3: x += (left + up) / 2; break;
                    case 4: x += paeth(left, up, corner); break;
                    default: fail("bad filter");
                }
                row[i] = static_cast<uint8_t>(x);
            }
            at += stride;
            for (int c = 0; c < columns; ++c) store(row.data(), c, startX + c * stepX, startY + r * stepY);
            previous.swap(row);
        }
    }
    return image;
}

}
