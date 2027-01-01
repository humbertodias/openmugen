// SPDX-License-Identifier: MIT

#include <cmath>
#include <cstring>
#include <fstream>
#include <mugen/formats/png.hpp>
#include <stdexcept>
#include <string>
#include <vector>

#include "harness.hpp"
#include "model.hpp"

#ifdef OM_GPU

namespace {

void append(std::string& out, uint32_t value) { out.append(reinterpret_cast<const char*>(&value), 4); }

void append(std::string& out, const std::vector<float>& values) {
    out.append(reinterpret_cast<const char*>(values.data()), values.size() * sizeof(float));
}

// A GLB file: its JSON and its binary chunk, each padded to 4 bytes.
std::filesystem::path glb(const char* name, std::string json, std::string bin) {
    while (json.size() % 4) json += ' ';
    while (bin.size() % 4) bin += '\0';
    std::string out = "glTF";
    append(out, 2);
    append(out, static_cast<uint32_t>(12 + 8 + json.size() + 8 + bin.size()));
    append(out, static_cast<uint32_t>(json.size()));
    out += "JSON" + json;
    append(out, static_cast<uint32_t>(bin.size()));
    out += std::string("BIN\0", 4) + bin;
    std::filesystem::path path = std::filesystem::temp_directory_path() / name;
    std::ofstream(path, std::ios::binary) << out;
    return path;
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

}

OM_TEST(models) {
    // One triangle without normals, in a child node scaled by 2 under one moved by 1, 2, 3; red, with a PNG texture
    // of 2 pixels in the file, its alpha masked.
    std::string bin;
    append(bin, {0, 0, 0, 1, 0, 0, 0, 1, 0});
    append(bin, {0, 0, 1, 0, 0, 1});
    const std::string png = om::encodePng(2, 1, {0xFF112233, 0x80FFFFFF});
    bin += png;
    const std::string json = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
        "nodes":[{"children":[1],"translation":[1,2,3]},{"mesh":0,"scale":[2,2,2]}],
        "meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"material":0}]}],
        "materials":[{"pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1],"baseColorTexture":{"index":0}},
                      "alphaMode":"MASK","alphaCutoff":0.25}],
        "textures":[{"source":0}],"images":[{"bufferView":2,"mimeType":"image/png"}],
        "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
                     {"bufferView":1,"componentType":5126,"count":3,"type":"VEC2"}],
        "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":24},
                       {"buffer":0,"byteOffset":60,"byteLength":)" +
                             std::to_string(png.size()) + R"(}],
        "buffers":[{"byteLength":)" +
                             std::to_string(60 + png.size()) + "}]}";
    const om::Model model = om::loadModel(glb("model.glb", json, bin));
    check(model.vertices.size() == 3 * om::Model::stride && model.indices == std::vector<uint32_t>{0, 1, 2} &&
              model.parts.size() == 1 && model.parts[0].count == 3,
          "a GLB's triangle");
    const float* second = &model.vertices[om::Model::stride];
    check(near(second[0], 3) && near(second[1], 2) && near(second[2], 3), "placed as its nodes place it");
    check(near(second[3], 0) && near(second[4], 0) && near(second[5], 1), "its normal from its corners, without one");
    check(near(second[6], 1) && near(second[7], 0), "its texture coordinates");
    const om::Model::Material& red = model.materials[model.parts[0].material];
    check(model.materials.size() == 2 && red.color[0] == 1 && red.color[1] == 0 && red.image == 0 && red.opaque &&
              near(red.cutoff, 0.25f) && !red.unlit,
          "its material: base color, texture, alpha mask");
    check(model.images.size() == 1 && model.images[0].width == 2 &&
              model.images[0].rgba == std::vector<uint8_t>{0x11, 0x22, 0x33, 0xFF, 0xFF, 0xFF, 0xFF, 0x80},
          "its PNG texture, from the file");

    bool refused = false;
    try {
        om::loadModel(
            glb("draco.glb", R"({"asset":{"version":"2.0"},"extensionsRequired":["KHR_draco_mesh_compression"]})", ""));
    } catch (const std::runtime_error& e) {
        refused = std::strstr(e.what(), "KHR_draco_mesh_compression") != nullptr;
    }
    check(refused, "an extension it doesn't read, required: refused, naming it");
    refused = false;
    try {
        om::loadModel(sample("model.gltf", "not glTF"));
    } catch (const std::runtime_error&) {
        refused = true;
    }
    check(refused, "a file that isn't glTF: refused");
}

#endif
