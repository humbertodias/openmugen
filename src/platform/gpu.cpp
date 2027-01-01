// SPDX-License-Identifier: MIT

#include "gpu.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <mugen/game/scene_script.hpp>
#include <numbers>

#include "model.hpp"
#include "shaders/model_dxil.hpp"
#include "shaders/model_msl.hpp"
#include "shaders/model_spv.hpp"
#include "shaders/particle_dxil.hpp"
#include "shaders/particle_msl.hpp"
#include "shaders/particle_spv.hpp"
#include "video.hpp"

namespace om {

namespace {

// A shader in each format: SPIR-V (Vulkan), MSL (Metal) and DXIL (Direct3D 12), all made by tools/make_shaders.py.
struct Code {
    const uint32_t* spirv;
    size_t spirvSize;
    const char* msl;
    const unsigned char* dxil;
    size_t dxilSize;
};

// Each format of the shader name (particleVertex, say), as the headers name them.
#define OM_SHADER(name) \
    Code { name, sizeof name, name##Msl, name##Dxil, sizeof name##Dxil }

// The shader in the format the device takes.
SDL_GPUShader* shader(SDL_GPUDevice* device, const Code& code, SDL_GPUShaderStage stage, Uint32 samplers,
                      Uint32 uniforms) {
    SDL_GPUShaderCreateInfo info{};
    const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);
    if (formats & SDL_GPU_SHADERFORMAT_DXIL) {
        info.code = code.dxil;
        info.code_size = code.dxilSize;
        info.entrypoint = "main";
        info.format = SDL_GPU_SHADERFORMAT_DXIL;
    } else if (formats & SDL_GPU_SHADERFORMAT_SPIRV) {
        info.code = reinterpret_cast<const Uint8*>(code.spirv);
        info.code_size = code.spirvSize;
        info.entrypoint = "main";
        info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    } else {
        info.code = reinterpret_cast<const Uint8*>(code.msl);
        info.code_size = std::strlen(code.msl);
        info.entrypoint = "main0";  // as spirv-cross names it
        info.format = SDL_GPU_SHADERFORMAT_MSL;
    }
    info.stage = stage;
    info.num_samplers = samplers;
    info.num_uniform_buffers = uniforms;
    return SDL_CreateGPUShader(device, &info);
}

// Copies bytes to GPU buffers and textures, all in one command buffer.
class Upload {
public:
    explicit Upload(SDL_GPUDevice* device) : device_(device) {}

    void add(SDL_GPUBuffer* buffer, const void* data, size_t size) {
        items_.push_back({buffer, nullptr, 0, 0, data, static_cast<Uint32>(size)});
    }
    void add(SDL_GPUTexture* texture, int width, int height, const uint8_t* rgba) {
        items_.push_back({nullptr, texture, width, height, rgba, static_cast<Uint32>(width) * height * 4});
    }

    bool send() {
        Uint32 total = 0;
        for (const Item& item : items_) total += item.size;
        if (!total) return true;
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        info.size = total;
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device_, &info);
        if (!transfer) return false;
        auto* mapped = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(device_, transfer, false));
        SDL_GPUCommandBuffer* commands = mapped ? SDL_AcquireGPUCommandBuffer(device_) : nullptr;
        bool sent = false;
        if (commands) {
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
            Uint32 offset = 0;
            for (const Item& item : items_) {
                std::memcpy(mapped + offset, item.data, item.size);
                if (item.buffer) {
                    SDL_GPUTransferBufferLocation from{transfer, offset};
                    SDL_GPUBufferRegion to{item.buffer, 0, item.size};
                    SDL_UploadToGPUBuffer(copy, &from, &to, false);
                } else {
                    SDL_GPUTextureTransferInfo from{};
                    from.transfer_buffer = transfer;
                    from.offset = offset;
                    SDL_GPUTextureRegion to{};
                    to.texture = item.texture;
                    to.w = static_cast<Uint32>(item.width);
                    to.h = static_cast<Uint32>(item.height);
                    to.d = 1;
                    SDL_UploadToGPUTexture(copy, &from, &to, false);
                }
                offset += item.size;
            }
            SDL_UnmapGPUTransferBuffer(device_, transfer);
            SDL_EndGPUCopyPass(copy);
            sent = SDL_SubmitGPUCommandBuffer(commands);
        } else if (mapped) {
            SDL_UnmapGPUTransferBuffer(device_, transfer);
        }
        SDL_ReleaseGPUTransferBuffer(device_, transfer);  // freed once the copy is done
        return sent;
    }

private:
    struct Item {
        SDL_GPUBuffer* buffer;
        SDL_GPUTexture* texture;
        int width;
        int height;
        const void* data;
        Uint32 size;
    };
    SDL_GPUDevice* device_;
    std::vector<Item> items_;
};

SDL_GPUTexture* texture(SDL_GPUDevice* device, SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, int width,
                        int height) {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = usage;
    info.width = static_cast<Uint32>(width);
    info.height = static_cast<Uint32>(height);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    return SDL_CreateGPUTexture(device, &info);
}

SDL_GPUBuffer* buffer(SDL_GPUDevice* device, SDL_GPUBufferUsageFlags usage, size_t size) {
    SDL_GPUBufferCreateInfo info{};
    info.usage = usage;
    info.size = static_cast<Uint32>(size);
    return SDL_CreateGPUBuffer(device, &info);
}

// How far a model reaches toward the viewer and away, in pixels, before it is cut: depth is 0.5 at its origin.
constexpr double reach = 32768;

// Where a model goes, as the vertex shader takes it: clip, which turns it (yaw around its up axis, then pitch, then
// roll), scales it and places its origin at x, y of a width by height image, with glTF's up going up the screen and
// its front toward the viewer; then turn, which turns its normals the same. Matrices column by column.
void placement(const SceneModel& m, int width, int height, float out[32]) {
    const double toRadians = std::numbers::pi / 180;
    const double cy = std::cos(m.yaw * toRadians), sy = std::sin(m.yaw * toRadians);
    const double cp = std::cos(m.pitch * toRadians), sp = std::sin(m.pitch * toRadians);
    const double cr = std::cos(m.roll * toRadians), sr = std::sin(m.roll * toRadians);
    const double yaw[3][3] = {{cy, 0, sy}, {0, 1, 0}, {-sy, 0, cy}};
    const double pitch[3][3] = {{1, 0, 0}, {0, cp, -sp}, {0, sp, cp}};
    const double roll[3][3] = {{cr, -sr, 0}, {sr, cr, 0}, {0, 0, 1}};
    double tilted[3][3] = {}, turn[3][3] = {};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k) tilted[i][j] += pitch[i][k] * yaw[k][j];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k) turn[i][j] += roll[i][k] * tilted[k][j];
    const double scale[3] = {2 * m.scale / width, -2 * m.scale / height, -m.scale / reach};
    std::memset(out, 0, 32 * sizeof(float));
    for (int column = 0; column < 3; ++column)
        for (int row = 0; row < 3; ++row) {
            out[column * 4 + row] = static_cast<float>(scale[row] * turn[row][column]);
            out[16 + column * 4 + row] = static_cast<float>(turn[row][column]);
        }
    out[12] = static_cast<float>(2 * m.x / width - 1);
    out[13] = static_cast<float>(1 - 2 * m.y / height);
    out[14] = 0.5f;
    out[15] = out[31] = 1;
}

}

// A model on the GPU: its vertices and indices, its textures (null where an image couldn't be read), its parts.
struct Gpu::Loaded {
    SDL_GPUBuffer* vertices = nullptr;
    SDL_GPUBuffer* indices = nullptr;
    std::vector<SDL_GPUTexture*> textures;
    std::vector<Model::Part> parts;
    std::vector<Model::Material> materials;
};

Gpu::Gpu() {
    // SDL takes the first backend that reads one of these: Metal, then Direct3D 12 (on Windows), then Vulkan. The
    // SDL_GPU_DRIVER environment variable (vulkan, direct3d12, metal) asks for another.
    device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_MSL | SDL_GPU_SHADERFORMAT_DXIL,
                                  false, nullptr);
    if (!device_) {
        std::fprintf(stderr, "gpu: %s\n", SDL_GetError());
        return;
    }
    SDL_GPUShader* vertex = shader(device_, OM_SHADER(particleVertex), SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    SDL_GPUShader* fragment = shader(device_, OM_SHADER(particleFragment), SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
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

    // The models': vertices of a position, a normal and texture coordinates, one texture and the material's color,
    // drawn with depth, their alpha premultiplied.
    for (SDL_GPUTextureFormat format :
         {SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREFORMAT_D24_UNORM, SDL_GPU_TEXTUREFORMAT_D16_UNORM})
        if (SDL_GPUTextureSupportsFormat(device_, format, SDL_GPU_TEXTURETYPE_2D,
                                         SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {
            depthFormat_ = format;
            break;
        }
    vertex = shader(device_, OM_SHADER(modelVertex), SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    fragment = shader(device_, OM_SHADER(modelFragment), SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    SDL_GPUVertexBufferDescription vertices{};
    vertices.pitch = static_cast<Uint32>(Model::stride * sizeof(float));
    vertices.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    const SDL_GPUVertexAttribute attributes[3] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0},
                                                  {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 12},
                                                  {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 24}};
    color.blend_state.dst_color_blendfactor = color.blend_state.dst_alpha_blendfactor =
        SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    info.vertex_shader = vertex;
    info.fragment_shader = fragment;
    info.vertex_input_state = {&vertices, 1, attributes, 3};
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = true;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    info.target_info.has_depth_stencil_target = true;
    info.target_info.depth_stencil_format = depthFormat_;
    if (vertex && fragment && depthFormat_ != SDL_GPU_TEXTUREFORMAT_INVALID)
        modelPipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
    if (vertex) SDL_ReleaseGPUShader(device_, vertex);
    if (fragment) SDL_ReleaseGPUShader(device_, fragment);
    SDL_GPUSamplerCreateInfo sampling{};
    sampling.min_filter = sampling.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampling.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampling.address_mode_u = sampling.address_mode_v = sampling.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sampler_ = SDL_CreateGPUSampler(device_, &sampling);
    white_ = texture(device_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1, 1);
    const uint8_t white[4] = {255, 255, 255, 255};
    Upload upload(device_);
    if (white_) upload.add(white_, 1, 1, white);
    if (!modelPipeline_ || !sampler_ || !white_ || !upload.send()) {
        std::fprintf(stderr, "gpu: no 3D models: %s\n", SDL_GetError());
        if (modelPipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, modelPipeline_);
        modelPipeline_ = nullptr;
    }
}

Gpu::~Gpu() {
    if (!device_) return;
    SDL_WaitForGPUIdle(device_);
    for (auto& [file, loaded] : models_)
        if (loaded) release(*loaded);
    if (download_) SDL_ReleaseGPUTransferBuffer(device_, download_);
    if (target_) SDL_ReleaseGPUTexture(device_, target_);
    if (depth_) SDL_ReleaseGPUTexture(device_, depth_);
    if (white_) SDL_ReleaseGPUTexture(device_, white_);
    if (sampler_) SDL_ReleaseGPUSampler(device_, sampler_);
    if (modelPipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, modelPipeline_);
    if (pipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, pipeline_);
    SDL_DestroyGPUDevice(device_);
}

void Gpu::release(Loaded& loaded) {
    if (loaded.vertices) SDL_ReleaseGPUBuffer(device_, loaded.vertices);
    if (loaded.indices) SDL_ReleaseGPUBuffer(device_, loaded.indices);
    for (SDL_GPUTexture* t : loaded.textures)
        if (t) SDL_ReleaseGPUTexture(device_, t);
    loaded = {};
}

bool Gpu::resize(int width, int height) {
    if (width == width_ && height == height_) return target_ && download_;
    if (download_) SDL_ReleaseGPUTransferBuffer(device_, download_);
    if (target_) SDL_ReleaseGPUTexture(device_, target_);
    if (depth_) SDL_ReleaseGPUTexture(device_, depth_);
    width_ = width;
    height_ = height;
    target_ = texture(device_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, width, height);
    depth_ = modelPipeline_ ? texture(device_, depthFormat_, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, width, height)
                            : nullptr;
    SDL_GPUTransferBufferCreateInfo buffer{};
    buffer.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    buffer.size = static_cast<Uint32>(width) * height * 4;
    download_ = SDL_CreateGPUTransferBuffer(device_, &buffer);
    return target_ && download_;
}

// Copies the target to pixels, once the commands are done.
bool Gpu::finish(SDL_GPUCommandBuffer* commands, std::vector<uint8_t>& pixels) {
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
    SDL_GPUTextureRegion region{};
    region.texture = target_;
    region.w = static_cast<Uint32>(width_);
    region.h = static_cast<Uint32>(height_);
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
    pixels.resize(static_cast<size_t>(width_) * height_ * 4);
    std::memcpy(pixels.data(), mapped, pixels.size());
    SDL_UnmapGPUTransferBuffer(device_, download_);
    return true;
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
    return finish(commands, pixels);
}

const Gpu::Loaded* Gpu::model(const std::string& file) {
    if (auto known = models_.find(file); known != models_.end()) return known->second.get();
    std::unique_ptr<Loaded>& loaded = models_[file];  // stays null when it can't be read: tried once
    Model read;
    try {
        read = loadModel(file);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "draw_model: %s: %s\n", file.c_str(), e.what());
        return nullptr;
    }
    for (const std::string& warning : read.warnings)
        std::fprintf(stderr, "draw_model: %s: %s\n", file.c_str(), warning.c_str());
    auto out = std::make_unique<Loaded>();
    Upload upload(device_);
    out->vertices = buffer(device_, SDL_GPU_BUFFERUSAGE_VERTEX, read.vertices.size() * sizeof(float));
    out->indices = buffer(device_, SDL_GPU_BUFFERUSAGE_INDEX, read.indices.size() * sizeof(uint32_t));
    bool made = out->vertices && out->indices;
    if (made) {
        upload.add(out->vertices, read.vertices.data(), read.vertices.size() * sizeof(float));
        upload.add(out->indices, read.indices.data(), read.indices.size() * sizeof(uint32_t));
    }
    for (const Model::Image& image : read.images) {
        SDL_GPUTexture* t = image.width > 0 ? texture(device_, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                                      SDL_GPU_TEXTUREUSAGE_SAMPLER, image.width, image.height)
                                            : nullptr;
        if (t) upload.add(t, image.width, image.height, image.rgba.data());
        out->textures.push_back(t);
    }
    if (!made || !upload.send()) {
        std::fprintf(stderr, "draw_model: %s: %s\n", file.c_str(), SDL_GetError());
        release(*out);
        return nullptr;
    }
    out->parts = std::move(read.parts);
    out->materials = std::move(read.materials);
    loaded = std::move(out);
    return loaded.get();
}

bool Gpu::drawModels(const std::vector<SceneModel>& models, int width, int height, std::vector<uint8_t>& pixels) {
    if (!modelPipeline_ || !resize(width, height) || !depth_) return false;
    std::vector<std::pair<const Loaded*, const SceneModel*>> drawn;
    for (const SceneModel& m : models)
        if (const Loaded* loaded = model(m.file)) drawn.emplace_back(loaded, &m);
    if (drawn.empty()) {
        pixels.assign(static_cast<size_t>(width) * height * 4, 0);
        return true;
    }
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_);
    if (!commands) return false;
    SDL_GPUColorTargetInfo target{};
    target.texture = target_;
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = depth_;
    depth.clear_depth = 1;
    depth.load_op = SDL_GPU_LOADOP_CLEAR;
    depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &target, 1, &depth);
    SDL_BindGPUGraphicsPipeline(pass, modelPipeline_);
    for (const auto& [loaded, m] : drawn) {
        float place[32];
        placement(*m, width, height, place);
        SDL_PushGPUVertexUniformData(commands, 0, place, sizeof place);
        const SDL_GPUBufferBinding vertices{loaded->vertices, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vertices, 1);
        const SDL_GPUBufferBinding indices{loaded->indices, 0};
        SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        for (const Model::Part& part : loaded->parts) {
            const Model::Material& material = loaded->materials[part.material];
            SDL_GPUTexture* image = material.image >= 0 && static_cast<size_t>(material.image) < loaded->textures.size()
                                        ? loaded->textures[static_cast<size_t>(material.image)]
                                        : nullptr;
            const SDL_GPUTextureSamplerBinding sampled{image ? image : white_, sampler_};
            SDL_BindGPUFragmentSamplers(pass, 0, &sampled, 1);
            const float options[8] = {material.color[0],
                                      material.color[1],
                                      material.color[2],
                                      material.color[3],
                                      material.unlit ? 1.0f : 0.0f,
                                      material.cutoff,
                                      material.opaque ? 1.0f : 0.0f,
                                      0};
            SDL_PushGPUFragmentUniformData(commands, 0, options, sizeof options);
            SDL_DrawGPUIndexedPrimitives(pass, part.count, 1, part.first, 0, 0);
        }
    }
    SDL_EndGPURenderPass(pass);
    return finish(commands, pixels);
}

}
