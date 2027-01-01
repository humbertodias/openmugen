// SPDX-License-Identifier: MIT

#include "gpu.hpp"

#include <cstdio>
#include <cstring>

#include "shaders/particle_msl.hpp"
#include "shaders/particle_spv.hpp"
#include "video.hpp"

namespace om {

namespace {

// The shaders in the format the device takes: SPIR-V (Vulkan) or MSL (Metal), both made by tools/make_shaders.py.
SDL_GPUShader* shader(SDL_GPUDevice* device, const uint32_t* spirv, size_t spirvSize, const char* msl,
                      SDL_GPUShaderStage stage) {
    SDL_GPUShaderCreateInfo info{};
    if (SDL_GetGPUShaderFormats(device) & SDL_GPU_SHADERFORMAT_SPIRV) {
        info.code = reinterpret_cast<const Uint8*>(spirv);
        info.code_size = spirvSize;
        info.entrypoint = "main";
        info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    } else {
        info.code = reinterpret_cast<const Uint8*>(msl);
        info.code_size = std::strlen(msl);
        info.entrypoint = "main0";  // as spirv-cross names it
        info.format = SDL_GPU_SHADERFORMAT_MSL;
    }
    info.stage = stage;
    info.num_uniform_buffers = stage == SDL_GPU_SHADERSTAGE_VERTEX ? 1 : 0;
    return SDL_CreateGPUShader(device, &info);
}

}

Gpu::Gpu() {
    device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_MSL, false, nullptr);
    if (!device_) {
        std::fprintf(stderr, "gpu: %s\n", SDL_GetError());
        return;
    }
    SDL_GPUShader* vertex =
        shader(device_, particleVertex, sizeof particleVertex, particleVertexMsl, SDL_GPU_SHADERSTAGE_VERTEX);
    SDL_GPUShader* fragment =
        shader(device_, particleFragment, sizeof particleFragment, particleFragmentMsl, SDL_GPU_SHADERSTAGE_FRAGMENT);
    SDL_GPUColorTargetDescription color{};
    color.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    color.blend_state.enable_blend = true;
    color.blend_state.src_color_blendfactor = color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color.blend_state.dst_color_blendfactor = color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color.blend_state.color_blend_op = color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex;
    info.fragment_shader = fragment;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.target_info.color_target_descriptions = &color;
    info.target_info.num_color_targets = 1;
    if (vertex && fragment) pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
    if (!pipeline_) std::fprintf(stderr, "gpu: %s\n", SDL_GetError());
    else std::fprintf(stderr, "gpu: drawing with %s\n", SDL_GetGPUDeviceDriver(device_));
    if (vertex) SDL_ReleaseGPUShader(device_, vertex);
    if (fragment) SDL_ReleaseGPUShader(device_, fragment);
}

Gpu::~Gpu() {
    if (!device_) return;
    if (download_) SDL_ReleaseGPUTransferBuffer(device_, download_);
    if (target_) SDL_ReleaseGPUTexture(device_, target_);
    if (pipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, pipeline_);
    SDL_DestroyGPUDevice(device_);
}

bool Gpu::resize(int width, int height) {
    if (width == width_ && height == height_) return target_ && download_;
    if (download_) SDL_ReleaseGPUTransferBuffer(device_, download_);
    if (target_) SDL_ReleaseGPUTexture(device_, target_);
    width_ = width;
    height_ = height;
    SDL_GPUTextureCreateInfo texture{};
    texture.type = SDL_GPU_TEXTURETYPE_2D;
    texture.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    texture.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    texture.width = static_cast<Uint32>(width);
    texture.height = static_cast<Uint32>(height);
    texture.layer_count_or_depth = 1;
    texture.num_levels = 1;
    target_ = SDL_CreateGPUTexture(device_, &texture);
    SDL_GPUTransferBufferCreateInfo buffer{};
    buffer.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    buffer.size = static_cast<Uint32>(width) * height * 4;
    download_ = SDL_CreateGPUTransferBuffer(device_, &buffer);
    return target_ && download_;
}

bool Gpu::draw(const std::vector<Dot>& dots, int width, int height, std::vector<uint8_t>& pixels) {
    if (!ready() || !resize(width, height)) return false;
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_);
    if (!commands) return false;
    SDL_GPUColorTargetInfo target{};
    target.texture = target_;
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &target, 1, nullptr);
    SDL_BindGPUGraphicsPipeline(pass, pipeline_);
    for (const Dot& d : dots) {
        const float uniform[12] = {static_cast<float>(d.x),
                                   static_cast<float>(d.y),
                                   static_cast<float>(d.size * 2.5),
                                   0,
                                   d.red / 255.0f,
                                   d.green / 255.0f,
                                   d.blue / 255.0f,
                                   static_cast<float>(d.alpha),
                                   static_cast<float>(width),
                                   static_cast<float>(height),
                                   0,
                                   0};
        SDL_PushGPUVertexUniformData(commands, 0, uniform, sizeof uniform);
        SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
    }
    SDL_EndGPURenderPass(pass);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureRegion region{};
    region.texture = target_;
    region.w = static_cast<Uint32>(width);
    region.h = static_cast<Uint32>(height);
    region.d = 1;
    SDL_GPUTextureTransferInfo to{};
    to.transfer_buffer = download_;
    SDL_DownloadFromGPUTexture(copy, &region, &to);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    if (!fence) return false;
    SDL_WaitForGPUFences(device_, true, &fence, 1);
    SDL_ReleaseGPUFence(device_, fence);
    void* mapped = SDL_MapGPUTransferBuffer(device_, download_, false);
    if (!mapped) return false;
    pixels.resize(static_cast<size_t>(width) * height * 4);
    std::memcpy(pixels.data(), mapped, pixels.size());
    SDL_UnmapGPUTransferBuffer(device_, download_);
    return true;
}

}
