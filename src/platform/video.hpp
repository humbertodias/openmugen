// SPDX-License-Identifier: MIT

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <mugen/game/palfx.hpp>
#include <mugen/screens/screenpack.hpp>

namespace om {

enum class Blend { Normal, Add, Subtract };

struct Look {
    bool flipH = false;
    bool flipV = false;
    Blend blend = Blend::Normal;
    bool opaque = false;
    int bank = 0;
    int colors = 0;
    double scaleX = 1;
    double scaleY = 1;
    double angle = 0;
    int alpha = 255;
    SDL_Color tint{255, 255, 255, 255};
    const Palette* palette = nullptr;
    // Changes every color before tint and effects: the palette's entries, or each pixel of a truecolor sprite.
    std::function<uint32_t(uint32_t)> recolor;
};

inline SDL_Color tintOf(const Screenpack& pack, const std::string& key) {
    return {static_cast<Uint8>(pack.number(key, 3, 255)), static_cast<Uint8>(pack.number(key, 4, 255)),
            static_cast<Uint8>(pack.number(key, 5, 255)), 255};
}

class Gpu;
struct SceneModel;

struct Dot {
    double x, y, size;
    int red, green, blue;
    double alpha;
};

class Video {
public:
    int width = 320;
    int height = 240;
    std::vector<const PalFx*> effects;  // applied, in order, to every sprite drawn while set

    Video(bool headless, bool fullscreen);
    Video();  // memory only, for a frontend that presents the pixels itself
    const uint32_t* pixels() const { return pixels_.data(); }
    int pixelWidth() const { return width * detail_; }
    int pixelHeight() const { return height * detail_; }
    ~Video();
    Video(const Video&) = delete;
    Video& operator=(const Video&) = delete;

    // w x h are the units everything is drawn in; detail is the pixels per unit, above 1 for HD art.
    void resize(int w, int h, int detail = 1);
    // Moves what is drawn next to the right, to centre a 320 wide HUD on a wider screen.
    void shift(int x);
    void begin();
    void present();
    // A stage canvas of 320x240 seen at this zoom; endScene scales it back, keeping the floor line in place.
    void beginScene(double zoom = 1, int screenWidth = 320);
    void endScene();
    void screenshot(const std::string& path);
    void toggleFullscreen();

    void draw(const Sprite& sprite, double x, double y, const Look& look);
    void sprite(const Sprite& sprite, double x, double y, bool flipH = false, bool flipV = false,
                Blend blend = Blend::Normal, bool opaque = false, int bank = 0, int colors = 0);
    void layers(const SpriteFile& sprites, const std::vector<Layer>& layers, double camera, int ticks,
                double cameraY = 0, const std::map<int, Animation>* animations = nullptr, bool front = false,
                double lift = 0, int widen = 0);
    void text(const Font* font, const std::string& text, int x, int y, int align = 0, int bank = 0,
              SDL_Color color = {255, 255, 255, 255}, int scale = 1, SDL_Color tint = {255, 255, 255, 255});
    void fill(int x, int y, int w, int h, SDL_Color color, Blend blend = Blend::Normal);
    void outline(int x, int y, int w, int h, SDL_Color color);
    void line(int x1, int y1, int x2, int y2, SDL_Color color, bool additive = false);
    void clip(const SDL_Rect* area);
    void dots(const std::vector<Dot>& dots);
    // Mods' 3D models (draw_model{}), over what is drawn so far. Only the GPU renderer draws them; without it, this
    // says so once.
    void models(const std::vector<SceneModel>& models);
    void useGpu(bool on);
    void fade(double amount);

private:
    void plot(int x, int y, uint32_t color, int alpha, Blend blend);
    void parallax(const Sprite& sprite, const Layer& layer, double x, double y, double cameraY, double camera,
                  int ticks);

#ifdef OM_GPU
    bool gpuDots(const std::vector<Dot>& dots);
    bool gpuModels(const std::vector<SceneModel>& models);
    std::unique_ptr<Gpu> gpu_;
    std::vector<uint8_t> drawn_;
    bool gpuOn_ = false;
#endif

    bool modelsSaid_ = false;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* screen_ = nullptr;
    std::vector<uint32_t> pixels_;
    std::vector<uint32_t> saved_;
    int savedWidth_ = 320;
    int savedHeight_ = 240;
    double sceneZoom_ = 1;
    int sceneScreen_ = 320;
    int detail_ = 1;
    int shift_ = 0;
    SDL_Rect clip_{0, 0, 320, 240};
};

}
