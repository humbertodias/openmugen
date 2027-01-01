// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace om {

// A glTF model (.gltf or .glb), as the GPU renderer draws it: the triangles of its default scene's meshes, placed as
// its nodes place them (animations and skins are left out).
struct Model {
    struct Material {
        float color[4] = {1, 1, 1, 1};  // the base color
        int image = -1;                 // its base color texture, in images; -1: none
        bool unlit = false;             // KHR_materials_unlit: no shading
        bool opaque = true;             // alpha mode OPAQUE or MASK: the alpha is not blended
        float cutoff = 0;               // alpha mode MASK: below it, not drawn; 0: none
    };
    struct Image {
        int width = 0;
        int height = 0;
        std::vector<uint8_t> rgba;  // 4 bytes a pixel, row by row
    };
    // Triangles of one material: count indices from first.
    struct Part {
        uint32_t first = 0;
        uint32_t count = 0;
        size_t material = 0;
    };

    static constexpr size_t stride = 8;  // floats a vertex: position, normal, texture coordinates
    std::vector<float> vertices;
    std::vector<uint32_t> indices;
    std::vector<Part> parts;
    std::vector<Material> materials;  // the file's, then one for the meshes without a material
    std::vector<Image> images;        // the file's, empty where one can't be read (see warnings)
    std::vector<std::string> warnings;
};

// Throws std::runtime_error when the file can't be read as glTF, or needs an extension this doesn't read.
Model loadModel(const std::filesystem::path& path);

}
