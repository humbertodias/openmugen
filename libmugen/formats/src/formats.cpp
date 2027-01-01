// SPDX-License-Identifier: MIT

#include <mugen/formats/formats.hpp>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <set>
#include <stdexcept>

#include <mugen/formats/png.hpp>
#include <mugen/formats/text.hpp>

namespace om {

namespace {

struct Reader {
    const std::string& data;

    void need(size_t at, size_t count) const {
        if (at + count > data.size() || at + count < at) throw std::runtime_error("truncated file");
    }
    uint8_t u8(size_t at) const {
        need(at, 1);
        return static_cast<uint8_t>(data[at]);
    }
    uint16_t u16(size_t at) const { return static_cast<uint16_t>(u8(at) | (u8(at + 1) << 8)); }
    int16_t s16(size_t at) const { return static_cast<int16_t>(u16(at)); }
    uint32_t u32(size_t at) const { return u16(at) | (static_cast<uint32_t>(u16(at + 2)) << 16); }
};

uint32_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
}

void decodePcx(const Reader& in, size_t at, size_t length, Sprite& sprite) {
    in.need(at, 128);
    int width = in.u16(at + 8) - in.u16(at + 4) + 1;
    int height = in.u16(at + 10) - in.u16(at + 6) + 1;
    int stride = in.u16(at + 66);
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096 || stride < width)
        throw std::runtime_error("unsupported PCX image");
    sprite.width = width;
    sprite.height = height;
    sprite.pixels.assign(static_cast<size_t>(width) * height, 0);
    size_t pos = at + 128;
    size_t end = at + length;
    for (int y = 0; y < height; ++y) {
        int x = 0;
        while (x < stride && pos < end) {
            uint8_t value = in.u8(pos++);
            int run = 1;
            if ((value & 0xC0) == 0xC0) {
                run = value & 0x3F;
                value = in.u8(pos++);
            }
            for (; run > 0 && x < stride; --run, ++x)
                if (x < width) sprite.pixels[static_cast<size_t>(y) * width + x] = value;
        }
    }
}

std::vector<uint8_t> expand(const Reader& in, size_t at, size_t length, int format, size_t size) {
    std::vector<uint8_t> out;
    out.reserve(size);
    size_t pos = at;
    size_t end = at + length;
    auto next = [&]() -> int { return pos < end ? in.u8(pos++) : 0; };
    auto put = [&](int color, int count) {
        for (; count > 0 && out.size() < size; --count) out.push_back(static_cast<uint8_t>(color));
    };
    if (format == 0) {
        while (pos < end && out.size() < size) put(next(), 1);
    } else if (format == 2) {
        while (pos < end && out.size() < size) {
            int value = next();
            if ((value & 0xC0) == 0x40) {
                int count = value & 0x3F;
                put(next(), count);
            } else {
                put(value, 1);
            }
        }
    } else if (format == 3) {
        while (pos < end && out.size() < size) {
            int run = next();
            int control = next();
            int left = control & 0x7F;
            int color = (control & 0x80) ? next() : 0;
            put(color, run + 1);
            for (; left > 0; --left) {
                int packed = next();
                put(packed & 0x1F, (packed >> 5) + 1);
            }
        }
    } else if (format == 4) {
        int recycled = 0;
        int recycledBits = 0;
        while (pos < end && out.size() < size) {
            int control = next();
            for (int bit = 0; bit < 8 && pos < end && out.size() < size; ++bit) {
                int value = next();
                if (control & (1 << bit)) {
                    int distance = 0;
                    int count = 0;
                    if ((value & 0x3F) == 0) {
                        distance = ((value << 2) | next()) + 1;
                        count = next() + 3;
                    } else {
                        recycled |= (value & 0xC0) >> recycledBits;
                        recycledBits += 2;
                        count = (value & 0x3F) + 1;
                        if (recycledBits < 8) {
                            distance = next() + 1;
                        } else {
                            distance = recycled + 1;
                            recycled = recycledBits = 0;
                        }
                    }
                    if (static_cast<size_t>(distance) > out.size()) throw std::runtime_error("corrupt LZ5 sprite");
                    for (; count > 0 && out.size() < size; --count) out.push_back(out[out.size() - distance]);
                } else if ((value & 0xE0) == 0) {
                    put(value, next() + 8);
                } else {
                    put(value & 0x1F, value >> 5);
                }
            }
        }
    }
    out.resize(size, 0);
    return out;
}

struct Writer {
    std::string data;
    void u8(int v) { data.push_back(static_cast<char>(v & 0xFF)); }
    void u16(int v) {
        u8(v);
        u8(v >> 8);
    }
    void u32(uint32_t v) {
        u16(static_cast<int>(v & 0xFFFF));
        u16(static_cast<int>(v >> 16));
    }
    void zeros(size_t count) { data.append(count, '\0'); }
    void setU32(size_t at, uint32_t v) {
        for (int i = 0; i < 4; ++i) data[at + i] = static_cast<char>((v >> (8 * i)) & 0xFF);
    }
};

void checkField(int value, int low, int high, const char* what) {
    if (value < low || value > high)
        throw std::invalid_argument(std::string(what) + " " + std::to_string(value) + " is beyond the file's field");
}

// A palette's colors as PCX and the game read them: red, green and blue; index 0's alpha is always 0, the rest 255.
bool sameColors(const Palette* a, const Palette* b) {
    if (!a || !b) return a == b;
    for (size_t i = 0; i < 256; ++i)
        if (((*a)[i] & 0xFFFFFF) != ((*b)[i] & 0xFFFFFF)) return false;
    return true;
}

// An 8-bit PCX with the sprite's pixels, run-length encoded, and, when palette is given, the 0x0C marker and its 256
// colors after them, as MUGEN's SFF v1 sprites are.
std::string encodePcx(const Sprite& sprite, const Palette* palette) {
    int stride = sprite.width + (sprite.width & 1);  // a PCX row has an even number of bytes
    Writer out;
    out.u8(10);  // ZSoft
    out.u8(5);   // version 3.0, with a 256 color palette
    out.u8(1);   // run-length encoded
    out.u8(8);   // bits per pixel
    out.u16(0);
    out.u16(0);
    out.u16(sprite.width - 1);
    out.u16(sprite.height - 1);
    out.u16(72);
    out.u16(72);
    out.zeros(48);  // the 16 color palette, unused
    out.u8(0);
    out.u8(1);  // planes
    out.u16(stride);
    out.u16(1);  // color palette
    out.zeros(128 - out.data.size());
    for (int y = 0; y < sprite.height; ++y) {
        const uint8_t* row = sprite.pixels.data() + static_cast<size_t>(y) * sprite.width;
        auto at = [&](int x) { return x < sprite.width ? row[x] : 0; };
        for (int x = 0; x < stride;) {
            int value = at(x);
            int run = 1;
            while (x + run < stride && run < 63 && at(x + run) == value) ++run;
            if (run > 1 || value >= 0xC0) out.u8(0xC0 | run);
            out.u8(value);
            x += run;
        }
    }
    if (palette) {
        out.u8(12);
        for (uint32_t color : *palette) {
            out.u8(static_cast<int>(color >> 16));
            out.u8(static_cast<int>(color >> 8));
            out.u8(static_cast<int>(color));
        }
    }
    return out.data;
}

// Throws std::invalid_argument for a sprite an SFF can't hold: a field past its size, or pixels or colors that don't
// match its size. Colors of its own only in SFF v2 (truecolor). An empty sprite (0 by 0, nothing in it) is fine.
void checkSprite(const Sprite& sprite, bool truecolor) {
    checkField(sprite.group, 0, 0xFFFF, "group");
    checkField(sprite.number, 0, 0xFFFF, "sprite number");
    checkField(sprite.axisX, -32768, 32767, "axis x");
    checkField(sprite.axisY, -32768, 32767, "axis y");
    const std::string name = std::to_string(sprite.group) + "," + std::to_string(sprite.number);
    if (sprite.truecolor() && !truecolor)
        throw std::invalid_argument("sprite " + name + " has colors of its own, which SFF v1 can't hold");
    if (sprite.width == 0 && sprite.height == 0 && sprite.pixels.empty() && sprite.rgba.empty()) return;
    checkField(sprite.width, 1, 4096, "width");
    checkField(sprite.height, 1, 4096, "height");
    size_t size = static_cast<size_t>(sprite.width) * sprite.height;
    if (sprite.truecolor() ? sprite.rgba.size() != size || !sprite.pixels.empty() : sprite.pixels.size() != size)
        throw std::invalid_argument("sprite " + name + " has pixels that don't match its size");
}

void writeFile(const std::filesystem::path& path, const std::string& data) {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("cannot write " + path.string());
    out << data;
    if (!out) throw std::runtime_error("cannot write " + path.string());
}

std::shared_ptr<Palette> trailingPalette(const Reader& in, size_t at, size_t length) {
    auto palette = std::make_shared<Palette>();
    size_t start = at + length - 768;
    for (int i = 0; i < 256; ++i)
        (*palette)[i] = rgba(in.u8(start + i * 3), in.u8(start + i * 3 + 1), in.u8(start + i * 3 + 2), i ? 255 : 0);
    return palette;
}

}

Sprite decodeImage(const std::string& pcx) {
    Reader in{pcx};
    Sprite sprite;
    decodePcx(in, 0, pcx.size(), sprite);
    if (pcx.size() > 896) sprite.palette = trailingPalette(in, 0, pcx.size());
    return sprite;
}

void SpriteFile::load(const std::filesystem::path& path) {
    std::string data = readFile(path);
    try {
        parse(data);
    } catch (const std::runtime_error& e) {
        throw std::runtime_error(std::string(e.what()) + ": " + path.string());
    }
}

void SpriteFile::parse(const std::string& data) {
    Reader in{data};
    if (data.size() < 512 || data.compare(0, 11, "ElecbyteSpr") != 0) throw std::runtime_error("not an SFF file");
    sprites_.clear();
    index_.clear();
    choices_.clear();
    palettes_.clear();
    if (in.u8(15) == 2) loadSecond(data);
    else if (in.u8(15) == 1) loadFirst(data);
    else throw std::runtime_error("unsupported SFF version");
    version_ = in.u8(15);
}

void SpriteFile::loadFirst(const std::string& data) {
    Reader in{data};
    uint32_t count = in.u32(20);
    size_t offset = in.u32(24);
    std::shared_ptr<Palette> previous;
    std::shared_ptr<Palette> main;
    for (uint32_t i = 0; i < count && offset != 0 && offset + 32 <= data.size(); ++i) {
        size_t next = in.u32(offset);
        size_t length = in.u32(offset + 4);
        Sprite sprite;
        sprite.axisX = in.s16(offset + 8);
        sprite.axisY = in.s16(offset + 10);
        sprite.group = in.u16(offset + 12);
        sprite.number = in.u16(offset + 14);
        size_t linked = in.u16(offset + 16);
        bool samePalette = in.u8(offset + 18) != 0;
        if (length == 0) {
            if (linked < sprites_.size()) {
                const Sprite& source = sprites_[linked];
                sprite.width = source.width;
                sprite.height = source.height;
                sprite.pixels = source.pixels;
                sprite.palette = source.palette;
            }
        } else {
            size_t at = offset + 32;
            length = std::min(length, data.size() - at);
            decodePcx(in, at, length, sprite);
            if (!samePalette && length > 896) sprite.palette = trailingPalette(in, at, length);
            else sprite.palette = previous;
            if (sprite.group != 9000 || sprite.number == 0) previous = sprite.palette;
        }
        if (!main) main = sprite.palette;
        sprite.shared = sprite.palette == main;
        index_.emplace(std::make_pair(sprite.group, sprite.number), sprites_.size());
        sprites_.push_back(std::move(sprite));
        if (next <= offset) break;  // subfiles only go forward: a link back would loop over the same ones
        offset = next;
    }
}

void SpriteFile::loadSecond(const std::string& data) {
    Reader in{data};
    size_t spriteTable = in.u32(36);
    size_t spriteCount = in.u32(40);
    size_t paletteTable = in.u32(44);
    size_t paletteCount = in.u32(48);
    size_t literal = in.u32(52);
    size_t translated = in.u32(60);
    std::vector<std::shared_ptr<Palette>>& palettes = palettes_;
    for (size_t i = 0; i < paletteCount; ++i) {
        size_t node = paletteTable + i * 16;
        int group = in.u16(node);
        int item = in.u16(node + 2);
        size_t colors = std::min<size_t>(in.u16(node + 4), 256);
        size_t linked = in.u16(node + 6);
        size_t at = literal + in.u32(node + 8);
        size_t length = in.u32(node + 12);
        auto palette = std::make_shared<Palette>();
        palette->fill(0);
        if (length == 0 && linked < palettes.size()) {
            palette = palettes[linked];
        } else {
            for (size_t c = 0; c < colors && c * 4 + 3 < length; ++c)
                (*palette)[c] = rgba(in.u8(at + c * 4), in.u8(at + c * 4 + 1), in.u8(at + c * 4 + 2), c ? 255 : 0);
        }
        palettes.push_back(palette);
        if (group == 1) choices_.emplace(item, palette);
    }
    for (size_t i = 0; i < spriteCount; ++i) {
        size_t node = spriteTable + i * 28;
        Sprite sprite;
        sprite.group = in.u16(node);
        sprite.number = in.u16(node + 2);
        sprite.width = in.u16(node + 4);
        sprite.height = in.u16(node + 6);
        sprite.axisX = in.s16(node + 8);
        sprite.axisY = in.s16(node + 10);
        size_t linked = in.u16(node + 12);
        int format = in.u8(node + 14);
        size_t at = in.u32(node + 16);
        size_t length = in.u32(node + 20);
        size_t palette = in.u16(node + 24);
        at += (in.u16(node + 26) & 1) ? translated : literal;
        if (palette < palettes.size()) sprite.palette = palettes[palette];
        sprite.shared = palette == 0;
        size_t size = static_cast<size_t>(sprite.width) * sprite.height;
        if (length == 0 && linked < sprites_.size()) {
            sprite.width = sprites_[linked].width;
            sprite.height = sprites_[linked].height;
            sprite.pixels = sprites_[linked].pixels;
            sprite.rgba = sprites_[linked].rgba;
        } else if ((format == 0 || (format >= 2 && format <= 4)) && size <= 4096u * 4096u) {
            size_t skip = format == 0 ? 0 : 4;
            if (length >= skip) {
                in.need(at, length);
                sprite.pixels = expand(in, at + skip, length - skip, format, size);
            }
        } else if (format >= 10 && format <= 12 && length > 8) {
            // PNG8 keeps its indices for the SFF palette; PNG24 and PNG32 bring their own colors. The PNG
            // usually follows the 4-byte raw size the other formats have, so it is found by its signature.
            in.need(at, length);
            const auto* bytes = reinterpret_cast<const uint8_t*>(data.data()) + at;
            size_t skip = bytes[0] == 137 && bytes[1] == 'P' ? 0 : 4;
            try {
                PngImage png = decodePng(bytes + skip, length - skip);
                if (png.width == sprite.width && png.height == sprite.height) {
                    if (png.indexed) sprite.pixels = std::move(png.indices);
                    else sprite.rgba = std::move(png.rgba);
                }
            } catch (const std::exception&) {
                // An unreadable PNG leaves the sprite empty, like any other broken sprite.
            }
        }
        size_t decoded = sprite.truecolor() ? sprite.rgba.size() : sprite.pixels.size();
        if (decoded != static_cast<size_t>(sprite.width) * sprite.height) sprite.width = sprite.height = 0;
        index_.emplace(std::make_pair(sprite.group, sprite.number), sprites_.size());
        sprites_.push_back(std::move(sprite));
    }
}

void SpriteFile::reindex() {
    index_.clear();
    for (size_t i = 0; i < sprites_.size(); ++i)
        index_.emplace(std::make_pair(sprites_[i].group, sprites_[i].number), i);
}

void SpriteFile::put(Sprite sprite) {
    auto it = index_.find({sprite.group, sprite.number});
    if (it != index_.end()) sprites_[it->second] = std::move(sprite);
    else sprites_.push_back(std::move(sprite));
    reindex();
}

void SpriteFile::insert(size_t position, Sprite sprite) {
    if (index_.contains({sprite.group, sprite.number}))
        throw std::invalid_argument("sprite " + std::to_string(sprite.group) + "," + std::to_string(sprite.number) +
                                    " is there already");
    sprites_.insert(sprites_.begin() + static_cast<std::ptrdiff_t>(std::min(position, sprites_.size())),
                    std::move(sprite));
    reindex();
}

bool SpriteFile::remove(int group, int number) {
    auto it = index_.find({group, number});
    if (it == index_.end()) return false;
    sprites_.erase(sprites_.begin() + static_cast<std::ptrdiff_t>(it->second));
    reindex();
    return true;
}

std::string SpriteFile::encode(int version) const {
    if (version == 1) return encodeFirst();
    if (version == 2) return encodeSecond();
    throw std::invalid_argument("SFF version " + std::to_string(version) + ": only 1 and 2 are written");
}

std::string SpriteFile::encodeFirst() const {
    Writer out;
    out.data = "ElecbyteSpr";
    out.u8(0);
    for (int v : {0, 1, 0, 1}) out.u8(v);  // version 1.01, as the game's own SFF v1 files
    std::set<int> groups;
    for (const Sprite& sprite : sprites_) groups.insert(sprite.group);
    out.u32(static_cast<uint32_t>(groups.size()));
    out.u32(static_cast<uint32_t>(sprites_.size()));
    out.u32(sprites_.empty() ? 0 : 512);
    out.u32(32);  // a subfile header's size
    out.u8(1);    // palettes shared
    out.zeros(512 - out.data.size());
    // The sprites in their order; when that would leave a shared sprite not shared, the shared ones first.
    std::vector<const Sprite*> list;
    for (const Sprite& sprite : sprites_) list.push_back(&sprite);
    bool kept = true;
    std::string subfiles = encodeSubfiles(list, out.data.size(), kept);
    if (!kept) {
        std::stable_partition(list.begin(), list.end(), [](const Sprite* s) { return s->shared; });
        subfiles = encodeSubfiles(list, out.data.size(), kept);
    }
    return out.data + subfiles;
}

std::string SpriteFile::encodeSubfiles(const std::vector<const Sprite*>& list, size_t start, bool& kept) {
    Writer out;
    out.data.assign(start, '\0');  // the offsets count from the file's start
    kept = true;
    // As loadFirst reads them back, each palette read is a number: -1 for none, or the subfile it comes from. A sprite
    // is shared when its palette is the first one read (main), and a sprite without its own takes the previous one.
    std::vector<const Palette*> read;  // each palette read's colors
    auto colorsOf = [&](int id) { return id < 0 ? nullptr : read[static_cast<size_t>(id)]; };
    auto sharedAs = [&](int id, int main) { return id == (main < 0 ? id : main); };
    int previous = -1, main = -1;
    std::vector<int> ids;  // each written sprite's palette, as read back
    for (size_t i = 0; i < list.size(); ++i) {
        const Sprite& sprite = *list[i];
        checkSprite(sprite, false);
        bool empty = sprite.width == 0 && sprite.height == 0 && sprite.pixels.empty();
        const Palette* own = sprite.palette.get();
        // Whether a sprite reading palette id back gets its colors and its being shared or not.
        auto keeps = [&](int id) { return sameColors(colorsOf(id), own) && sharedAs(id, main) == sprite.shared; };
        size_t header = out.data.size();
        out.u32(0);  // the next subfile, set below
        out.u32(0);  // its data's length, set below
        out.u16(sprite.axisX);
        out.u16(sprite.axisY);
        out.u16(sprite.group);
        out.u16(sprite.number);
        // A link: to an earlier sprite with the same pixels and palette, or, for an empty sprite, to itself, which
        // names no sprite read yet and so reads back empty.
        size_t linked = i;
        if (!empty)
            for (size_t j = 0; j < i && j <= 0xFFFF && linked == i; ++j)
                if (list[j]->width == sprite.width && list[j]->height == sprite.height && !list[j]->pixels.empty() &&
                    list[j]->pixels == sprite.pixels && keeps(ids[j]))
                    linked = j;
        int id = -1;
        if (linked != i || empty) {
            if (linked > 0xFFFF) throw std::invalid_argument("an empty sprite past the 65536th");
            out.u16(static_cast<int>(linked));
            out.u8(0);
            out.zeros(13);
            id = linked == i ? -1 : ids[linked];
        } else {
            // The previous palette when that keeps the sprite as it is, or one without colors can only take it.
            bool same = keeps(previous) || !own;
            out.u16(0);
            out.u8(same ? 1 : 0);
            out.zeros(13);
            std::string pcx = encodePcx(sprite, same ? nullptr : own);
            out.setU32(header + 4, static_cast<uint32_t>(pcx.size()));
            out.data += pcx;
            if (same) {
                id = previous;
            } else {
                id = static_cast<int>(read.size());
                read.push_back(own);
            }
            if (sprite.group != 9000 || sprite.number == 0) previous = id;
        }
        if (main < 0) main = id;
        if (sprite.shared && !sharedAs(id, main)) kept = false;
        ids.push_back(id);
        out.setU32(header, static_cast<uint32_t>(out.data.size()));  // the last one's: the end of the file
    }
    return out.data.substr(start);
}

std::string SpriteFile::encodeSecond() const {
    for (const Sprite& sprite : sprites_) checkSprite(sprite, true);
    // The palettes: the shared one first, then the choices (group 1), then the other sprites' own (group 0).
    struct Entry {
        int group;
        int number;
        const Palette* colors;
    };
    std::vector<Entry> entries;
    const Palette* shared = nullptr;
    for (const Sprite& sprite : sprites_)
        if (sprite.shared && sprite.palette) {
            shared = sprite.palette.get();
            break;
        }
    static const Palette black{};
    auto choiceOf = [&](const Palette* colors) {
        for (const auto& [number, palette] : choices_)
            if (palette.get() == colors) return number;
        return 0;
    };
    if (!shared && !choices_.empty()) shared = choices_.begin()->second.get();
    if (!shared) shared = &black;
    int first = choiceOf(shared);
    entries.push_back({first ? 1 : 0, first, shared});
    for (const auto& [number, palette] : choices_)
        if (number != first) entries.push_back({1, number, palette.get()});
    int own = 0;
    std::vector<int> paletteOf;  // each sprite's palette entry, or 0xFFFF for none
    for (const Sprite& sprite : sprites_) {
        const Palette* colors = sprite.palette.get();
        if (sprite.shared && colors && sameColors(colors, shared)) {
            paletteOf.push_back(0);
            continue;
        }
        if (!colors) {
            paletteOf.push_back(0xFFFF);
            continue;
        }
        size_t found = 0;
        for (size_t e = 1; e < entries.size() && !found; ++e)
            if (entries[e].colors == colors) found = e;
        if (!found) {
            if (entries.size() >= 0xFFFF) throw std::invalid_argument("more palettes than SFF v2 holds");
            found = entries.size();
            entries.push_back({0, ++own, colors});
        }
        paletteOf.push_back(static_cast<int>(found));
    }
    if (sprites_.size() > 0xFFFF) throw std::invalid_argument("more sprites than SFF v2 holds");

    // Everything in the literal data: the palettes' colors, then each sprite's.
    std::string data;
    std::vector<std::pair<size_t, size_t>> paletteData;  // each palette's offset and color count
    for (const Entry& entry : entries) {
        // Up to the last color that isn't 0: those past the count a palette gives are read as 0, transparent black.
        size_t count = 256;
        while (count > 1 && (*entry.colors)[count - 1] == 0) --count;
        paletteData.push_back({data.size(), count});
        // Red, green, blue and a fourth byte, 0: version 2.00 reads index 0 as transparent and the others as opaque.
        for (size_t c = 0; c < count; ++c) {
            uint32_t color = (*entry.colors)[c];
            for (int shift : {16, 8, 0}) data.push_back(static_cast<char>((color >> shift) & 0xFF));
            data.push_back('\0');
        }
    }
    struct Node {
        int format = 0;
        int depth = 8;
        size_t at = 0;
        size_t length = 0;
        size_t linked = 0;
    };
    std::vector<Node> nodes;
    for (size_t i = 0; i < sprites_.size(); ++i) {
        const Sprite& sprite = sprites_[i];
        Node node;
        node.format = sprite.truecolor() ? 12 : 2;
        node.depth = sprite.truecolor() ? 32 : 8;
        node.linked = 0xFFFF;  // for an empty sprite: names no sprite read yet, so it reads back empty
        bool empty = sprite.width == 0 && sprite.height == 0 && sprite.pixels.empty() && sprite.rgba.empty();
        if (empty) node.format = 0;
        for (size_t j = 0; j < i && !empty && node.linked == 0xFFFF; ++j)
            if (sprites_[j].width == sprite.width && sprites_[j].height == sprite.height &&
                sprites_[j].pixels == sprite.pixels && sprites_[j].rgba == sprite.rgba && nodes[j].length > 0)
                node.linked = j;
        if (!empty && node.linked == 0xFFFF) {
            node.linked = 0;
            Writer packed;
            size_t raw = static_cast<size_t>(sprite.width) * sprite.height * (sprite.truecolor() ? 4 : 1);
            packed.u32(static_cast<uint32_t>(raw));  // the uncompressed size, before the data
            if (sprite.truecolor()) {
                packed.data += encodePng(sprite.width, sprite.height, sprite.rgba);
            } else {
                // RLE8: 0x40 + n then a color is n pixels of it; any other byte, a pixel of its own color.
                const std::vector<uint8_t>& pixels = sprite.pixels;
                for (size_t p = 0; p < pixels.size();) {
                    size_t run = 1;
                    while (p + run < pixels.size() && run < 63 && pixels[p + run] == pixels[p]) ++run;
                    if (run > 1 || (pixels[p] & 0xC0) == 0x40) packed.u8(static_cast<int>(0x40 | run));
                    packed.u8(pixels[p]);
                    p += run;
                }
            }
            node.at = data.size();
            node.length = packed.data.size();
            data += packed.data;
        }
        nodes.push_back(node);
    }

    Writer out;
    out.data = "ElecbyteSpr";
    out.u8(0);
    for (int v : {0, 0, 0, 2}) out.u8(v);  // version 2.00
    out.zeros(36 - out.data.size());
    size_t spriteTable = 512, paletteTable = spriteTable + nodes.size() * 28;
    size_t literal = paletteTable + entries.size() * 16;
    out.u32(static_cast<uint32_t>(spriteTable));
    out.u32(static_cast<uint32_t>(nodes.size()));
    out.u32(static_cast<uint32_t>(paletteTable));
    out.u32(static_cast<uint32_t>(entries.size()));
    out.u32(static_cast<uint32_t>(literal));
    out.u32(static_cast<uint32_t>(data.size()));
    out.u32(static_cast<uint32_t>(literal + data.size()));  // the translated data: none
    out.u32(0);
    out.zeros(512 - out.data.size());
    for (size_t i = 0; i < nodes.size(); ++i) {
        const Sprite& sprite = sprites_[i];
        const Node& node = nodes[i];
        out.u16(sprite.group);
        out.u16(sprite.number);
        out.u16(sprite.width);
        out.u16(sprite.height);
        out.u16(sprite.axisX);
        out.u16(sprite.axisY);
        out.u16(static_cast<int>(node.linked));
        out.u8(node.format);
        out.u8(node.depth);
        out.u32(static_cast<uint32_t>(node.at));
        out.u32(static_cast<uint32_t>(node.length));
        out.u16(paletteOf[i]);
        out.u16(0);  // in the literal data
    }
    for (size_t e = 0; e < entries.size(); ++e) {
        out.u16(entries[e].group);
        out.u16(entries[e].number);
        out.u16(static_cast<int>(paletteData[e].second));
        out.u16(0);
        out.u32(static_cast<uint32_t>(paletteData[e].first));
        out.u32(static_cast<uint32_t>(paletteData[e].second * 4));
    }
    out.data += data;
    return out.data;
}

void SpriteFile::save(const std::filesystem::path& path, int version) const { writeFile(path, encode(version)); }

std::vector<uint32_t> spriteColors(const Sprite& sprite, const Palette* palette) {
    if (sprite.truecolor()) return sprite.rgba;
    if (!palette) palette = sprite.palette.get();
    if (!palette) return {};
    std::vector<uint32_t> out(sprite.pixels.size());
    for (size_t i = 0; i < out.size(); ++i) out[i] = (*palette)[sprite.pixels[i]];
    return out;
}

std::vector<int> SpriteFile::paletteChoices() const {
    std::vector<int> out;
    for (const auto& choice : choices_) out.push_back(choice.first);
    return out;
}

void SpriteFile::selectPalette(int number) {
    auto it = choices_.find(number);
    if (it == choices_.end()) return;
    for (Sprite& sprite : sprites_)
        if (sprite.shared) sprite.palette = it->second;
}

void SpriteFile::applyPalette(const std::filesystem::path& act) {
    std::string data = readFile(act);
    if (data.size() < 768) return;
    Reader in{data};
    auto palette = std::make_shared<Palette>();
    for (int i = 0; i < 256; ++i) {
        int target = 255 - i;
        (*palette)[target] = rgba(in.u8(i * 3), in.u8(i * 3 + 1), in.u8(i * 3 + 2), target ? 255 : 0);
    }
    for (Sprite& sprite : sprites_)
        if (sprite.shared) sprite.palette = palette;
}

std::shared_ptr<Palette> SpriteFile::palette(int index) const {
    if (index < 0 || index >= static_cast<int>(palettes_.size())) return nullptr;
    return palettes_[index];
}

const Sprite* SpriteFile::find(int group, int number) const {
    auto it = index_.find({group, number});
    return it == index_.end() ? nullptr : &sprites_[it->second];
}

int Animation::startOf(int element) const {
    int total = 0;
    for (int i = 0; i < element && i < static_cast<int>(frames.size()); ++i) total += std::max(frames[i].time, 0);
    return total;
}

int Animation::totalTime() const {
    int total = startOf(static_cast<int>(frames.size()));
    if (!frames.empty() && frames.back().time < 0) ++total;
    return total;
}

int Animation::wrap(int tick) const {
    if (frames.empty() || frames.back().time < 0) return tick;
    int total = totalTime();
    if (tick < total) return tick;
    int loop = startOf(loopStart);
    int length = total - loop;
    return length > 0 ? loop + (tick - loop) % length : 0;
}

int Animation::elementAt(int tick) const {
    int at = 0;
    for (size_t i = 0; i < frames.size(); ++i) {
        if (frames[i].time < 0) return static_cast<int>(i);
        at += frames[i].time;
        if (tick < at) return static_cast<int>(i);
    }
    return std::max(0, static_cast<int>(frames.size()) - 1);
}

Frame Animation::sample(int tick) const {
    int at = wrap(tick);
    int element = elementAt(at);
    Frame frame = frames[element];
    if (frame.time <= 0 || element + 1 >= static_cast<int>(frames.size())) return frame;
    const Frame& next = frames[element + 1];
    double t = std::clamp((at - startOf(element)) / static_cast<double>(frame.time), 0.0, 1.0);
    auto mix = [t](double a, double b) { return a + (b - a) * t; };
    if (frame.lerpScale) {
        frame.scaleX = mix(frame.scaleX, next.scaleX);
        frame.scaleY = mix(frame.scaleY, next.scaleY);
    }
    if (frame.lerpAngle) frame.angle = mix(frame.angle, next.angle);
    if (frame.lerpBlend) frame.alpha = static_cast<int>(mix(frame.alpha, next.alpha));
    if (frame.lerpOffset) {
        frame.x = static_cast<int>(mix(frame.x, next.x));
        frame.y = static_cast<int>(mix(frame.y, next.y));
    }
    return frame;
}

Animation parseAction(const std::vector<std::string>& lines, std::vector<size_t>* frameLines,
                      std::vector<size_t>* skipped) {
    Animation anim;
    std::vector<Box> defaultAttack, defaultBody, nextAttack, nextBody;
    std::vector<Box>* target = nullptr;
    bool hasNextAttack = false;
    bool hasNextBody = false;
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        std::string key = lower(line);
        if (key.rfind("loopstart", 0) == 0) {
            anim.loopStart = static_cast<int>(anim.frames.size());
        } else if (key.rfind("interpolate", 0) == 0) {
            if (anim.frames.empty()) continue;
            Frame& last = anim.frames.back();
            if (key.find("offset") != std::string::npos) last.lerpOffset = true;
            if (key.find("scale") != std::string::npos) last.lerpScale = true;
            if (key.find("angle") != std::string::npos) last.lerpAngle = true;
            if (key.find("blend") != std::string::npos) last.lerpBlend = true;
        } else if (key.rfind("clsn", 0) == 0) {
            size_t eq = line.find('=');
            if (eq != std::string::npos) {
                auto v = splitList(line.substr(eq + 1));
                double a = numberAt(v, 0, 0), b = numberAt(v, 1, 0), c = numberAt(v, 2, 0), d = numberAt(v, 3, 0);
                if (target) target->push_back({std::min(a, c), std::min(b, d), std::max(a, c), std::max(b, d)});
                else if (skipped) skipped->push_back(i);
                continue;
            }
            bool attack = key.size() > 4 && key[4] == '1';
            bool isDefault = key.find("default") != std::string::npos;
            if (attack) {
                target = isDefault ? &defaultAttack : &nextAttack;
                hasNextAttack = hasNextAttack || !isDefault;
            } else {
                target = isDefault ? &defaultBody : &nextBody;
                hasNextBody = hasNextBody || !isDefault;
            }
            target->clear();
        } else {
            auto v = splitList(line);
            if (v.size() < 5) {
                if (skipped) skipped->push_back(i);
                continue;
            }
            Frame frame;
            frame.group = toInt(numberAt(v, 0, -1));
            frame.number = toInt(numberAt(v, 1, -1));
            frame.x = toInt(numberAt(v, 2, 0));
            frame.y = toInt(numberAt(v, 3, 0));
            frame.time = toInt(numberAt(v, 4, 1));
            std::string flip = v.size() > 5 ? lower(v[5]) : "";
            frame.flipH = flip.find('h') != std::string::npos;
            frame.flipV = flip.find('v') != std::string::npos;
            std::string trans = v.size() > 6 ? lower(v[6]) : "";
            if (trans.rfind("as", 0) == 0) {
                int source = std::atoi(trans.c_str() + 2);
                size_t mark = trans.find('d');
                int destination = mark == std::string::npos ? 0 : std::atoi(trans.c_str() + mark + 1);
                frame.additive = source + destination > 300;
                frame.alpha = std::min(source, 255);
            } else if (!trans.empty()) {
                frame.additive = trans[0] == 'a';
                frame.subtractive = trans[0] == 's';
            }
            frame.scaleX = numberAt(v, 7, 1);
            frame.scaleY = numberAt(v, 8, 1);
            frame.angle = numberAt(v, 9, 0);
            frame.attack = hasNextAttack ? nextAttack : defaultAttack;
            frame.body = hasNextBody ? nextBody : defaultBody;
            hasNextAttack = hasNextBody = false;
            nextAttack.clear();
            nextBody.clear();
            if (frameLines) frameLines->push_back(i);
            anim.frames.push_back(std::move(frame));
        }
    }
    if (anim.loopStart >= static_cast<int>(anim.frames.size())) anim.loopStart = 0;
    return anim;
}

std::map<int, Animation> loadAnimations(const std::filesystem::path& path) { return animationsOf(parseIni(path)); }

std::map<int, Animation> animationsOf(const std::vector<Section>& sections) {
    std::map<int, Animation> out;
    for (const Section& section : sections) {
        if (section.title.rfind("begin action", 0) != 0) continue;
        int number = std::atoi(section.title.c_str() + 12);
        Animation anim = parseAction(section.lines);
        if (!anim.frames.empty()) out.emplace(number, std::move(anim));
    }
    return out;
}

std::vector<Diagnostic> checkAnimations(const std::vector<Section>& sections, const std::filesystem::path& file,
                                        const SpriteFile* sprites) {
    std::vector<Diagnostic> out;
    auto warn = [&](Place place, std::string message) {
        out.push_back({file, place, Diagnostic::Severity::Warning, std::move(message)});
    };
    std::set<int> seen;
    for (const Section& section : sections) {
        if (section.title.rfind("begin action", 0) != 0) continue;
        int number = std::atoi(section.title.c_str() + 12);
        std::vector<size_t> frameLines, skipped;
        Animation anim = parseAction(section.lines, &frameLines, &skipped);
        for (size_t line : skipped)
            warn(section.linePlaces[line],
                 lower(section.lines[line]).rfind("clsn", 0) == 0
                     ? "a box before any Clsn1 or Clsn2 line: the game skips it"
                     : "not an element the game reads (group, number, x, y, time): it skips the line");
        if (anim.frames.empty()) {
            warn(section.place, "action " + std::to_string(number) + " has no elements: the game leaves it out");
            continue;
        }
        if (!seen.insert(number).second)
            warn(section.place, "action " + std::to_string(number) + " again: the game keeps the first one");
        if (!sprites) continue;
        for (size_t i = 0; i < anim.frames.size(); ++i) {
            const Frame& frame = anim.frames[i];
            if (frame.group < 0 || frame.number < 0 || sprites->find(frame.group, frame.number)) continue;
            warn(section.linePlaces[frameLines[i]], "sprite " + std::to_string(frame.group) + "," +
                                                        std::to_string(frame.number) +
                                                        " isn't in the SFF: the element shows nothing");
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Diagnostic& a, const Diagnostic& b) {
        return a.place.line != b.place.line ? a.place.line < b.place.line : a.place.column < b.place.column;
    });
    return out;
}

std::string SoundFile::encode() const {
    Writer out;
    out.data = "ElecbyteSnd";
    out.u8(0);
    for (int v : {0, 1, 0, 1}) out.u8(v);  // version 1.01, as the game's own SND files
    out.u32(static_cast<uint32_t>(waves.size()));
    out.u32(waves.empty() ? 0 : 512);
    out.zeros(512 - out.data.size());
    for (const auto& [key, wave] : waves) {
        if (key.first < 0 || key.second < 0)
            throw std::invalid_argument("a sound's group and number can't be negative");
        size_t header = out.data.size();
        out.u32(0);  // the next subfile, set below
        out.u32(static_cast<uint32_t>(wave.size()));
        out.u32(static_cast<uint32_t>(key.first));
        out.u32(static_cast<uint32_t>(key.second));
        out.data.append(reinterpret_cast<const char*>(wave.data()), wave.size());
        out.setU32(header, static_cast<uint32_t>(out.data.size()));  // the last one's: the end of the file
    }
    return out.data;
}

void SoundFile::save(const std::filesystem::path& path) const { writeFile(path, encode()); }

void SoundFile::load(const std::filesystem::path& path) {
    std::string data = readFile(path);
    try {
        parse(data);
    } catch (const std::runtime_error& e) {
        throw std::runtime_error(std::string(e.what()) + ": " + path.string());
    }
}

void SoundFile::parse(const std::string& data) {
    Reader in{data};
    if (data.size() < 24 || data.compare(0, 11, "ElecbyteSnd") != 0) throw std::runtime_error("not an SND file");
    waves.clear();
    uint32_t count = in.u32(16);
    size_t offset = in.u32(20);
    for (uint32_t i = 0; i < count && offset != 0 && offset + 16 <= data.size(); ++i) {
        size_t next = in.u32(offset);
        size_t length = in.u32(offset + 4);
        int group = static_cast<int>(in.u32(offset + 8));
        int sample = static_cast<int>(in.u32(offset + 12));
        in.need(offset + 16, length);
        const auto* begin = reinterpret_cast<const uint8_t*>(data.data()) + offset + 16;
        waves[{group, sample}] = std::vector<uint8_t>(begin, begin + length);
        if (next <= offset) break;  // subfiles only go forward: a link back would loop over the same ones
        offset = next;
    }
}

}
