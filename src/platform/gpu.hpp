// SPDX-License-Identifier: MIT

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

namespace om {

struct Dot;

class Gpu {
public:
    Gpu();
    ~Gpu();
    Gpu(const Gpu&) = delete;
    Gpu& operator=(const Gpu&) = delete;

    bool ready() const { return pipeline_ != nullptr; }
    bool draw(const std::vector<Dot>& dots, int width, int height, std::vector<uint8_t>& pixels);

private:
    bool resize(int width, int height);

    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
    SDL_GPUTexture* target_ = nullptr;
    SDL_GPUTransferBuffer* download_ = nullptr;
    int width_ = 0;
    int height_ = 0;
};

}
