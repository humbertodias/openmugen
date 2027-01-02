// SPDX-License-Identifier: MIT

#include "video.hpp"
#ifdef OM_GPU
#include "gpu.hpp"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <mugen/game/scene_script.hpp>
#include <stdexcept>

namespace om {

namespace {

const std::map<char, const char*> glyphs = {
    {'0', "111101101101111"}, {'1', "010110010010111"}, {'2', "111001111100111"}, {'3', "111001111001111"},
    {'4', "101101111001001"}, {'5', "111100111001111"}, {'6', "111100111101111"}, {'7', "111001001001001"},
    {'8', "111101111101111"}, {'9', "111101111001111"}, {'A', "010101111101101"}, {'B', "110101110101110"},
    {'C', "011100100100011"}, {'D', "110101101101110"}, {'E', "111100110100111"}, {'F', "111100110100100"},
    {'G', "011100101101011"}, {'H', "101101111101101"}, {'I', "111010010010111"}, {'J', "001001001101010"},
    {'K', "101101110101101"}, {'L', "100100100100111"}, {'M', "101111111101101"}, {'N', "101111111111101"},
    {'O', "010101101101010"}, {'P', "110101110100100"}, {'Q', "010101101110011"}, {'R', "110101110101101"},
    {'S', "011100010001110"}, {'T', "111010010010010"}, {'U', "101101101101111"}, {'V', "101101101101010"},
    {'W', "101101111111101"}, {'X', "101101010101101"}, {'Y', "101101010010010"}, {'Z', "111001010100111"},
    {'!', "010010010000010"}, {'.', "000000000000010"}, {'-', "000000111000000"}, {':', "000010000010000"},
    {'/', "001001010100100"}, {'=', "000111000111000"}, {'_', "000000000000111"}, {',', "000000000010100"},
    {'(', "010100100100010"}, {')', "010001001001010"}, {'%', "101001010100101"}, {'+', "000010111010000"},
    {'?', "110001010000010"}, {'\'', "010010000000000"}};

}

Video::Video() : width(0), height(0) { resize(320, 240); }

Video::Video(bool headless, bool fullscreen) {
    // A fullscreen window without a display mode set covers the desktop, at its resolution.
    SDL_WindowFlags windowFlags = headless ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE;
    if (fullscreen) windowFlags |= SDL_WINDOW_FULLSCREEN;
    window_ = SDL_CreateWindow("OpenMugen", width * 3, height * 3, windowFlags);
    if (!window_) throw std::runtime_error(SDL_GetError());
    renderer_ = SDL_CreateRenderer(window_, headless ? SDL_SOFTWARE_RENDERER : nullptr);
    if (!renderer_) renderer_ = SDL_CreateRenderer(window_, SDL_SOFTWARE_RENDERER);
    if (!renderer_) throw std::runtime_error(SDL_GetError());
    width = height = 0;
    resize(320, 240);
}

Video::~Video() {
#ifdef OM_GPU
    gpu_.reset();
#endif
    SDL_DestroyTexture(screen_);
    SDL_DestroyRenderer(renderer_);
    SDL_DestroyWindow(window_);
}

void Video::resize(int w, int h, int detail) {
    if (w == width && h == height && detail == detail_) return;
    detail_ = detail;
    width = w;
    height = h;
    pixels_.assign(static_cast<size_t>(width * detail_) * height * detail_, 0xFF000000u);
    clip(nullptr);
    if (!renderer_) return;
    SDL_DestroyTexture(screen_);
    screen_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width * detail_,
                                height * detail_);
    if (!screen_) throw std::runtime_error(SDL_GetError());
    SDL_SetTextureScaleMode(screen_, SDL_SCALEMODE_NEAREST);  // SDL3 scales textures smoothly unless told
    if (!(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) && width > 640)
        SDL_SetWindowSize(window_, width, height);
}

void Video::toggleFullscreen() {
    SDL_SetWindowFullscreen(window_, !(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN));
}

void Video::shift(int x) {
    shift_ = x;
    clip(nullptr);
}

// clip_ is in pixels, the area in drawing units.
void Video::clip(const SDL_Rect* area) {
    SDL_Rect all{0, 0, width * detail_, height * detail_};
    clip_ = all;
    if (!area) return;
    SDL_Rect pixels{(area->x + shift_) * detail_, area->y * detail_, area->w * detail_, area->h * detail_};
    if (!SDL_GetRectIntersection(&pixels, &all, &clip_)) clip_ = {0, 0, 0, 0};
}

void Video::plot(int x, int y, uint32_t color, int alpha, Blend blend) {
    if (x < clip_.x || y < clip_.y || x >= clip_.x + clip_.w || y >= clip_.y + clip_.h) return;
    uint32_t& out = pixels_[static_cast<size_t>(y) * width * detail_ + x];
    if (blend == Blend::Normal && alpha >= 255) {
        out = color | 0xFF000000u;
        return;
    }
    uint32_t result = 0xFF000000u;
    for (int shift = 0; shift <= 16; shift += 8) {
        int source = static_cast<int>((color >> shift) & 255) * std::min(alpha, 255) / 255;
        int target = static_cast<int>((out >> shift) & 255);
        int value = blend == Blend::Add        ? target + source
                    : blend == Blend::Subtract ? target - source
                                               : source + target * (255 - std::min(alpha, 255)) / 255;
        result |= static_cast<uint32_t>(std::clamp(value, 0, 255)) << shift;
    }
    out = result;
}

void Video::draw(const Sprite& s, double x, double y, const Look& look) {
    if (s.width <= 0 || s.height <= 0 || look.alpha <= 0 || look.scaleX == 0 || look.scaleY == 0) return;
    const Palette* palette = look.palette ? look.palette : s.palette.get();
    if (!palette && !s.truecolor()) return;
    x = (x + shift_) * detail_;
    y *= detail_;
    double scaleX = look.scaleX * detail_;
    double scaleY = look.scaleY * detail_;
    auto finish = [&](uint32_t c) {
        if (look.recolor) c = look.recolor(c);
        uint32_t r = ((c >> 16) & 255) * look.tint.r / 255;
        uint32_t g = ((c >> 8) & 255) * look.tint.g / 255;
        uint32_t b = (c & 255) * look.tint.b / 255;
        c = (c & 0xFF000000u) | (r << 16) | (g << 8) | b;
        for (const PalFx* fx : effects) c = fx->apply(c);
        return c;
    };
    uint32_t colors[256];
    for (int i = 0; i < 256 && !s.truecolor(); ++i) {
        int index = i;
        if (look.bank > 0 && look.colors > 0 && i >= 256 - look.colors && look.colors * (look.bank + 1) <= 256)
            index -= look.colors * look.bank;
        colors[i] = finish((*palette)[index]);
    }
    bool plain = !look.recolor && !effects.size() && look.tint.r == 255 && look.tint.g == 255 && look.tint.b == 255;
    double axisX = look.flipH ? s.width - s.axisX : s.axisX;
    double axisY = look.flipV ? s.height - s.axisY : s.axisY;
    double radians = look.angle * 3.14159265358979323846 / 180.0;
    double cosine = std::cos(radians);
    double sine = std::sin(radians);
    double left = 1e9, top = 1e9, right = -1e9, bottom = -1e9;
    for (int corner = 0; corner < 4; ++corner) {
        double px = ((corner & 1 ? s.width : 0) - axisX) * scaleX;
        double py = ((corner & 2 ? s.height : 0) - axisY) * scaleY;
        double rx = x + px * cosine + py * sine;
        double ry = y - px * sine + py * cosine;
        left = std::min(left, rx);
        right = std::max(right, rx);
        top = std::min(top, ry);
        bottom = std::max(bottom, ry);
    }
    int fromX = std::max(clip_.x, static_cast<int>(std::floor(left)));
    int toX = std::min(clip_.x + clip_.w, static_cast<int>(std::ceil(right)));
    int fromY = std::max(clip_.y, static_cast<int>(std::floor(top)));
    int toY = std::min(clip_.y + clip_.h, static_cast<int>(std::ceil(bottom)));
    for (int py = fromY; py < toY; ++py) {
        for (int px = fromX; px < toX; ++px) {
            double dx = px + 0.5 - x;
            double dy = py + 0.5 - y;
            double u = (dx * cosine - dy * sine) / scaleX + axisX;
            double v = (dx * sine + dy * cosine) / scaleY + axisY;
            if (u < 0 || v < 0 || u >= s.width || v >= s.height) continue;
            int sx = static_cast<int>(u);
            int sy = static_cast<int>(v);
            if (look.flipH) sx = s.width - 1 - sx;
            if (look.flipV) sy = s.height - 1 - sy;
            size_t at = static_cast<size_t>(sy) * s.width + sx;
            uint32_t color;
            if (!s.truecolor()) color = colors[s.pixels[at]];
            else color = plain ? s.rgba[at] : finish(s.rgba[at]);
            if (!look.opaque && !(color >> 24)) continue;
            plot(px, py, color, look.alpha, look.blend);
        }
    }
}

void Video::sprite(const Sprite& s, double x, double y, bool flipH, bool flipV, Blend blend, bool opaque, int bank,
                   int colors) {
    Look look;
    look.flipH = flipH;
    look.flipV = flipV;
    look.blend = blend;
    look.opaque = opaque;
    look.bank = bank;
    look.colors = colors;
    draw(s, x, y, look);
}

void Video::parallax(const Sprite& s, const Layer& layer, double x, double y, double cameraY, double camera,
                     int ticks) {
    x = (x + shift_) * detail_;
    y *= detail_;
    camera *= detail_;
    double scale = layer.scale;
    double size = scale * detail_;  // pixels per sprite pixel
    double tall = std::max(0.01, (layer.yScaleStart + layer.yScaleDelta * cameraY) / 100.0) * size;
    int rows = std::max(1, static_cast<int>(std::lround(s.height * tall)));
    int top = static_cast<int>(std::floor(y - s.axisY * tall));
    bool byWidth = layer.widthTop > 0 && layer.widthBottom > 0;
    Blend blend = layer.blend == 1 ? Blend::Add : layer.blend == 2 ? Blend::Subtract : Blend::Normal;
    if (!s.drawable()) return;
    Palette colors{};
    if (!s.truecolor()) colors = *s.palette;
    for (uint32_t& c : colors)
        for (const PalFx* fx : effects) c = fx->apply(c);
    auto pixel = [&](int sx, int sy) {
        size_t at = static_cast<size_t>(sy) * s.width + sx;
        if (!s.truecolor()) return colors[s.pixels[at]];
        uint32_t c = s.rgba[at];
        for (const PalFx* fx : effects) c = fx->apply(c);
        return c;
    };
    for (int row = 0; row < rows; ++row) {
        int py = top + row;
        if (py < clip_.y || py >= clip_.y + clip_.h) continue;
        int sy = std::min(s.height - 1, static_cast<int>(row / tall));
        double part = rows > 1 ? row / static_cast<double>(rows - 1) : 0;
        double factor = byWidth ? (layer.widthTop + (layer.widthBottom - layer.widthTop) * part) * detail_ / s.width
                                : layer.scaleTop + (layer.scaleBottom - layer.scaleTop) * part;
        double stretch = byWidth ? factor : size;
        double motion = byWidth ? factor / size : factor;  // widths are already in world pixels
        double scroll = layer.velocityX * detail_ * ticks * (byWidth ? motion : 1.0) - camera * layer.deltaX * motion;
        double start = x + scroll - s.axisX * stretch;
        double period = (s.width + layer.spacingX / scale) * stretch;
        for (int px = clip_.x; px < clip_.x + clip_.w; ++px) {
            double offset = px + 0.5 - start;
            if (layer.tileX) {
                offset = std::fmod(offset, period);
                if (offset < 0) offset += period;
            }
            int sx = static_cast<int>(std::floor(offset / stretch));
            if (sx < 0 || sx >= s.width) continue;
            uint32_t color = pixel(sx, sy);
            if (layer.masked && !(color >> 24)) continue;
            plot(px, py, color, layer.alpha, blend);
        }
    }
}

void Video::layers(const SpriteFile& sprites, const std::vector<Layer>& list, double camera, int ticks, double cameraY,
                   const std::map<int, Animation>* animations, bool front, double lift, int widen) {
    // Behind the fighters, those of layerno -1 first, whatever their place in the file.
    std::vector<const Layer*> order;
    for (const Layer& layer : list)
        if (layer.front == front && layer.under) order.push_back(&layer);
    for (const Layer& layer : list)
        if (layer.front == front && !layer.under) order.push_back(&layer);
    for (const Layer* drawn : order) {
        const Layer& layer = *drawn;
        const Sprite* s = nullptr;
        double offsetX = 0;
        double offsetY = 0;
        Look look;
        if (layer.anim >= 0) {
            if (!animations) continue;
            auto it = animations->find(layer.anim);
            if (it == animations->end()) continue;
            Frame frame = it->second.sample(ticks);
            s = sprites.find(frame.group, frame.number);
            offsetX = frame.x * layer.scale;
            offsetY = frame.y * layer.scale;
        } else {
            s = sprites.find(layer.group, layer.number);
        }
        if (!s || s->width <= 0 || s->height <= 0 || !s->drawable()) continue;
        double x = width / 2.0 + layer.startX + offsetX;
        double y = layer.startY - cameraY * layer.deltaY + layer.velocityY * ticks + offsetY + lift;
        if (layer.windowed) {
            SDL_Rect area{static_cast<int>(layer.window[0]) + widen, static_cast<int>(layer.window[1] + lift),
                          static_cast<int>(layer.window[2] - layer.window[0] + 1),
                          static_cast<int>(layer.window[3] - layer.window[1] + 1)};
            clip(&area);
        }
        if (layer.parallax) {
            parallax(*s, layer, x, y, cameraY, camera, ticks);
            clip(nullptr);
            continue;
        }
        x += layer.velocityX * ticks - camera * layer.deltaX;
        double scale = layer.scale;
        double axisX = s->axisX * scale;
        double axisY = s->axisY * scale;
        double stepX = std::max(1.0, s->width * scale + layer.spacingX);
        double stepY = std::max(1.0, s->height * scale + layer.spacingY);
        double firstX = x;
        double firstY = y;
        if (layer.tileX == 1) {
            firstX = std::fmod(x - axisX, stepX);
            if (firstX > 0) firstX -= stepX;
            firstX += axisX;
        }
        if (layer.tileY == 1) {
            firstY = std::fmod(y - axisY, stepY);
            if (firstY > 0) firstY -= stepY;
            firstY += axisY;
        }
        look.scaleX = look.scaleY = scale;
        look.blend = layer.blend == 1 ? Blend::Add : layer.blend == 2 ? Blend::Subtract : Blend::Normal;
        look.opaque = !layer.masked && layer.blend == 0;
        look.alpha = layer.alpha;
        int copiesY = layer.tileY == 0 ? 1 : layer.tileY == 1 ? 1 << 20 : layer.tileY;
        int copiesX = layer.tileX == 0 ? 1 : layer.tileX == 1 ? 1 << 20 : layer.tileX;
        double py = firstY;
        for (int row = 0; row < copiesY && py < height + axisY; ++row, py += stepY) {
            double px = firstX;
            for (int column = 0; column < copiesX && px < width + axisX; ++column, px += stepX) draw(*s, px, py, look);
        }
        clip(nullptr);
    }
}

void Video::useGpu([[maybe_unused]] bool on) {
#ifdef OM_GPU
    gpuOn_ = on;
    if (on && !gpu_) gpu_ = std::make_unique<Gpu>();
#endif
}

#ifdef OM_GPU
bool Video::gpuDots(const std::vector<Dot>& dots) {
    std::vector<Dot> placed = dots;
    for (Dot& d : placed) {
        d.x = (d.x + shift_) * detail_;
        d.y *= detail_;
        d.size *= detail_;
    }
    if (!gpu_->draw(placed, width * detail_, height * detail_, drawn_)) return false;
    for (size_t i = 0; i < pixels_.size(); ++i) {
        const uint8_t* from = &drawn_[i * 4];
        if (!(from[0] | from[1] | from[2])) continue;
        uint32_t out = pixels_[i];
        uint32_t red = std::min(255u, ((out >> 16) & 255) + from[0]);
        uint32_t green = std::min(255u, ((out >> 8) & 255) + from[1]);
        uint32_t blue = std::min(255u, (out & 255) + from[2]);
        pixels_[i] = 0xFF000000u | (red << 16) | (green << 8) | blue;
    }
    return true;
}
#endif

#ifdef OM_GPU
bool Video::gpuModels(const std::vector<SceneModel>& models) {
    std::vector<SceneModel> placed = models;
    for (SceneModel& m : placed) {
        m.x = (m.x + shift_) * detail_;
        m.y *= detail_;
        m.scale *= detail_;
    }
    if (!gpu_->drawModels(placed, width * detail_, height * detail_, drawn_)) return false;
    // Over the frame: their alpha is premultiplied.
    for (size_t i = 0; i < pixels_.size(); ++i) {
        const uint8_t* from = &drawn_[i * 4];
        const uint32_t alpha = from[3];
        if (!alpha) continue;
        const uint32_t out = pixels_[i];
        auto mix = [&](uint32_t mine, int shift) {
            return std::min(255u, mine + (((out >> shift) & 255) * (255 - alpha) + 127) / 255) << shift;
        };
        pixels_[i] = 0xFF000000u | mix(from[0], 16) | mix(from[1], 8) | mix(from[2], 0);
    }
    return true;
}
#endif

void Video::models(const std::vector<SceneModel>& models) {
    if (models.empty()) return;
#ifdef OM_GPU
    if (gpuOn_ && gpuModels(models)) return;
#endif
    if (!modelsSaid_) std::fprintf(stderr, "draw_model: 3D models are drawn by the GPU renderer only\n");
    modelsSaid_ = true;
}

void Video::dots(const std::vector<Dot>& dots) {
#ifdef OM_GPU
    if (gpuOn_ && !dots.empty() && gpuDots(dots)) return;
#endif
    for (const Dot& d : dots) {
        int size = std::max(1, static_cast<int>(std::lround(d.size)));
        int alpha = std::clamp(static_cast<int>(d.alpha * 255), 0, 255);
        fill(static_cast<int>(d.x) - size / 2, static_cast<int>(d.y) - size / 2, size, size,
             {static_cast<Uint8>(d.red), static_cast<Uint8>(d.green), static_cast<Uint8>(d.blue),
              static_cast<Uint8>(alpha)},
             Blend::Add);
    }
}

void Video::fill(int x, int y, int w, int h, SDL_Color c, Blend blend) {
    uint32_t color = (static_cast<uint32_t>(c.r) << 16) | (static_cast<uint32_t>(c.g) << 8) | c.b;
    x = (x + shift_) * detail_;
    y *= detail_;
    int toX = std::min(x + w * detail_, clip_.x + clip_.w);
    int toY = std::min(y + h * detail_, clip_.y + clip_.h);
    for (int py = std::max(y, clip_.y); py < toY; ++py)
        for (int px = std::max(x, clip_.x); px < toX; ++px) plot(px, py, color, c.a, blend);
}

void Video::outline(int x, int y, int w, int h, SDL_Color c) {
    fill(x, y, w, 1, c);
    fill(x, y + h - 1, w, 1, c);
    fill(x, y, 1, h, c);
    fill(x + w - 1, y, 1, h, c);
}

void Video::line(int x1, int y1, int x2, int y2, SDL_Color c, bool additive) {
    uint32_t color = (static_cast<uint32_t>(c.r) << 16) | (static_cast<uint32_t>(c.g) << 8) | c.b;
    int steps = std::max({std::abs(x2 - x1), std::abs(y2 - y1), 1});
    for (int i = 0; i <= steps; ++i) {
        int x = (x1 + (x2 - x1) * i / steps + shift_) * detail_;
        int y = (y1 + (y2 - y1) * i / steps) * detail_;
        for (int dy = 0; dy < detail_; ++dy)
            for (int dx = 0; dx < detail_; ++dx)
                plot(x + dx, y + dy, color, c.a, additive ? Blend::Add : Blend::Normal);
    }
}

void Video::fade(double amount) {
    if (amount <= 0) return;
    clip(nullptr);
    fill(-shift_, 0, width, height, {0, 0, 0, static_cast<Uint8>(std::min(1.0, amount) * 255)});
}

void Video::text(const Font* font, const std::string& s, int x, int y, int align, int bank, SDL_Color color, int scale,
                 SDL_Color tint) {
    if (font && font->pages) {
        int total = font->measure(s);
        int at = align > 0 ? x : align < 0 ? x - total : x - total / 2;
        std::shared_ptr<Palette> swap = font->pages->palette(bank);
        for (char c : fontBytes(s)) {
            const Sprite* glyph = font->page(c);
            if (!glyph) {
                at += font->width + font->spacing;
                continue;
            }
            Look look;
            look.tint = tint;
            look.palette = swap.get();
            draw(*glyph, at + font->offsetX, y - font->height + 1 + font->offsetY, look);
            at += glyph->width + font->spacing;
        }
        return;
    }
    if (font && font->loaded()) {
        int total = font->measure(s);
        int at = align > 0 ? x : align < 0 ? x - total : x - total / 2;
        for (char c : fontBytes(s)) {
            const Glyph* found = font->glyph(c);
            if (!found) {
                at += font->width + font->spacing;
                continue;
            }
            SDL_Rect area{at + font->offsetX, y - font->height + 1 + font->offsetY, found->width, font->height};
            clip(&area);
            sprite(font->sheet, area.x - found->x, area.y, false, false, Blend::Normal, false, bank, font->colors);
            at += found->width + font->spacing;
        }
        clip(nullptr);
        return;
    }
    int total = static_cast<int>(s.size()) * 4 * scale - scale;
    int at = align > 0 ? x : align < 0 ? x - total : x - total / 2;
    for (int pass = 0; pass < 2; ++pass) {
        int px = at + (pass ? 0 : 1);
        int py = y - 5 * scale + (pass ? 0 : 1);
        SDL_Color shade = pass ? color : SDL_Color{0, 0, 0, 220};
        for (char c : s) {
            auto it = glyphs.find(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
            if (it != glyphs.end())
                for (int i = 0; i < 15; ++i)
                    if (it->second[i] == '1') fill(px + (i % 3) * scale, py + (i / 3) * scale, scale, scale, shade);
            px += 4 * scale;
        }
    }
}

void Video::begin() {
    clip(nullptr);
    std::fill(pixels_.begin(), pixels_.end(), 0xFF000000u);
}

void Video::beginScene(double zoom, int screenWidth) {
    sceneZoom_ = zoom;
    sceneScreen_ = screenWidth;
    savedWidth_ = width;
    savedHeight_ = height;
    saved_.swap(pixels_);
    width = 2 * static_cast<int>(std::ceil(screenWidth / 2.0 / zoom));
    height = static_cast<int>(std::ceil(240 / zoom));
    pixels_.assign(static_cast<size_t>(width * detail_) * height * detail_, 0xFF000000u);
    clip(nullptr);
}

void Video::endScene() {
    std::vector<uint32_t> scene;
    scene.swap(pixels_);
    int sceneWidth = width * detail_;
    int sceneHeight = height * detail_;
    double viewWidth = sceneScreen_ / sceneZoom_ * detail_;
    double viewHeight = 240 / sceneZoom_ * detail_;
    double viewLeft = (sceneWidth - viewWidth) / 2;
    pixels_.swap(saved_);
    width = savedWidth_;
    height = savedHeight_;
    double scale = std::min(width / static_cast<double>(sceneScreen_), height / 240.0);
    int w = static_cast<int>(sceneScreen_ * scale) * detail_;
    int h = static_cast<int>(240 * scale) * detail_;
    int left = (width * detail_ - w) / 2;
    int top = (height * detail_ - h) / 2;
    for (int y = 0; y < h; ++y) {
        int fromY = std::min(sceneHeight - 1, static_cast<int>(y * viewHeight / h));
        for (int x = 0; x < w; ++x) {
            int fromX = std::min(sceneWidth - 1, static_cast<int>(viewLeft + x * viewWidth / w));
            pixels_[static_cast<size_t>(top + y) * width * detail_ + left + x] =
                scene[static_cast<size_t>(fromY) * sceneWidth + fromX];
        }
    }
    clip(nullptr);
}

void Video::present() {
    SDL_UpdateTexture(screen_, nullptr, pixels_.data(), width * detail_ * 4);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    int w = 0;
    int h = 0;
    SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
    double scale = std::min(w / static_cast<double>(width), h / static_cast<double>(height));
    // Whole pixels, as SDL2 drew it.
    auto whole = [](double v) { return static_cast<float>(static_cast<int>(v)); };
    SDL_FRect dst{whole((w - width * scale) / 2), whole((h - height * scale) / 2), whole(width * scale),
                  whole(height * scale)};
    SDL_RenderTexture(renderer_, screen_, nullptr, &dst);
    SDL_RenderPresent(renderer_);
}

void Video::screenshot(const std::string& path) {
    SDL_Surface* surface = SDL_CreateSurfaceFrom(width * detail_, height * detail_, SDL_PIXELFORMAT_ARGB8888,
                                                 pixels_.data(), width * detail_ * 4);
    if (!surface) return;
    SDL_SaveBMP(surface, path.c_str());
    SDL_DestroySurface(surface);
}

}
