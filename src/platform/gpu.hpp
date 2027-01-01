// SPDX-License-Identifier: MIT

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace om {

struct Dot;
struct SceneModel;

class Gpu {
public:
    Gpu();
    ~Gpu();
    Gpu(const Gpu&) = delete;
    Gpu& operator=(const Gpu&) = delete;

    bool ready() const { return pipeline_ != nullptr; }
    // Each draws into an image of width by height, 4 bytes a pixel (red, green, blue, alpha), cleared first; false
    // when the GPU couldn't. The dots glow, to be added to the frame.
    bool draw(const std::vector<Dot>& dots, int width, int height, std::vector<uint8_t>& pixels);
    // The glTF models, placed in that image's pixels, with their alpha premultiplied, to be drawn over the frame. A
    // model is read once, the first time it is asked for; one that can't be read is said once, then left out.
    bool drawModels(const std::vector<SceneModel>& models, int width, int height, std::vector<uint8_t>& pixels);

private:
    struct Loaded;

    bool resize(int width, int height);
    bool finish(SDL_GPUCommandBuffer* commands, std::vector<uint8_t>& pixels);
    const Loaded* model(const std::string& file);
    void release(Loaded& loaded);

    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* modelPipeline_ = nullptr;
    SDL_GPUTextureFormat depthFormat_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUSampler* sampler_ = nullptr;
    SDL_GPUTexture* white_ = nullptr;  // for a model's parts without a texture
    SDL_GPUTexture* target_ = nullptr;
    SDL_GPUTexture* depth_ = nullptr;
    SDL_GPUTransferBuffer* download_ = nullptr;
    std::map<std::string, std::unique_ptr<Loaded>> models_;  // by file; null: it couldn't be read
    int width_ = 0;
    int height_ = 0;
};

}
