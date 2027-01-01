// SPDX-License-Identifier: MIT

#include "model.hpp"

#include <cgltf.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <mugen/formats/png.hpp>
#include <stdexcept>

namespace om {

namespace {

using Matrix = float[16];  // column by column, as glTF keeps them

void place(const Matrix m, const float* in, float w, float* out) {
    for (int row = 0; row < 3; ++row)
        out[row] = m[row] * in[0] + m[4 + row] * in[1] + m[8 + row] * in[2] + m[12 + row] * w;
}

// The matrix that turns normals as m turns positions: the inverse of its 3x3 part, transposed.
void normalMatrix(const Matrix m, float out[9]) {
    const float a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6], i = m[10];
    const float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    const float k = det == 0 ? 0 : 1 / det;
    // Row by row: the cofactors, which are the transposed inverse times det.
    const float cofactors[9] = {(e * i - f * h),  -(d * i - f * g), (d * h - e * g),  -(b * i - c * h), (a * i - c * g),
                                -(a * h - b * g), (b * f - c * e),  -(a * f - c * d), (a * e - b * d)};
    for (int n = 0; n < 9; ++n) out[n] = cofactors[n] * k;
}

void normalize(float* v) {
    const float length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (length > 0)
        for (int n = 0; n < 3; ++n) v[n] /= length;
}

const cgltf_accessor* attribute(const cgltf_primitive& primitive, cgltf_attribute_type type, int index) {
    for (cgltf_size n = 0; n < primitive.attributes_count; ++n)
        if (primitive.attributes[n].type == type && primitive.attributes[n].index == index)
            return primitive.attributes[n].data;
    return nullptr;
}

// The bytes of an image: in a buffer view (GLB), a data URI, or a file next to the model.
std::string imageBytes(const cgltf_image& image, const std::filesystem::path& folder) {
    if (image.buffer_view && image.buffer_view->buffer->data) {
        const auto* start = static_cast<const char*>(image.buffer_view->buffer->data) + image.buffer_view->offset;
        return std::string(start, image.buffer_view->size);
    }
    if (!image.uri) return {};
    std::string uri = image.uri;
    if (uri.rfind("data:", 0) == 0) {
        const size_t comma = uri.find(";base64,");
        if (comma == std::string::npos) return {};
        const char* base64 = uri.c_str() + comma + 8;
        size_t length = std::strlen(base64);
        size_t size = length / 4 * 3;
        for (size_t n = length; n > 0 && base64[n - 1] == '='; --n) --size;
        cgltf_options options{};
        void* decoded = nullptr;
        if (cgltf_load_buffer_base64(&options, size, base64, &decoded) != cgltf_result_success) return {};
        std::string bytes(static_cast<const char*>(decoded), size);
        std::free(decoded);  // cgltf's default allocation
        return bytes;
    }
    uri.resize(cgltf_decode_uri(uri.data()));
    std::ifstream in(folder / uri, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

Model::Image decodeImage(const std::string& bytes) {
    const PngImage png = decodePng(bytes);
    Model::Image out;
    out.width = png.width;
    out.height = png.height;
    out.rgba.resize(static_cast<size_t>(png.width) * png.height * 4);
    for (size_t n = 0; n < static_cast<size_t>(png.width) * png.height; ++n) {
        const uint32_t color =
            png.indexed ? (png.indices[n] < png.palette.size() ? png.palette[png.indices[n]] : 0) : png.rgba[n];
        out.rgba[n * 4] = static_cast<uint8_t>(color >> 16);
        out.rgba[n * 4 + 1] = static_cast<uint8_t>(color >> 8);
        out.rgba[n * 4 + 2] = static_cast<uint8_t>(color);
        out.rgba[n * 4 + 3] = static_cast<uint8_t>(color >> 24);
    }
    return out;
}

class Reader {
public:
    Reader(const cgltf_data& data, Model& model) : data_(data), model_(model) {}

    void node(const cgltf_node& node) {
        if (node.mesh) {
            Matrix world;
            cgltf_node_transform_world(&node, world);
            for (cgltf_size n = 0; n < node.mesh->primitives_count; ++n) primitive(node.mesh->primitives[n], world);
        }
        for (cgltf_size n = 0; n < node.children_count; ++n) this->node(*node.children[n]);
    }

private:
    void primitive(const cgltf_primitive& primitive, const Matrix world) {
        const cgltf_accessor* positions = attribute(primitive, cgltf_attribute_type_position, 0);
        if (!positions) return;
        if (primitive.type != cgltf_primitive_type_triangles) {
            model_.warnings.push_back("a mesh not of triangles is left out");
            return;
        }
        const cgltf_material* material = primitive.material;
        const int texcoord = material && material->has_pbr_metallic_roughness
                                 ? material->pbr_metallic_roughness.base_color_texture.texcoord
                                 : 0;
        const cgltf_accessor* normals = attribute(primitive, cgltf_attribute_type_normal, 0);
        const cgltf_accessor* uvs = attribute(primitive, cgltf_attribute_type_texcoord, texcoord);
        float turn[9];
        normalMatrix(world, turn);

        const size_t base = model_.vertices.size() / Model::stride;
        for (cgltf_size n = 0; n < positions->count; ++n) {
            float position[3] = {0, 0, 0}, normal[3] = {0, 0, 0}, uv[2] = {0, 0}, out[Model::stride];
            cgltf_accessor_read_float(positions, n, position, 3);
            place(world, position, 1, out);
            if (normals && cgltf_accessor_read_float(normals, n, normal, 3)) {
                for (int row = 0; row < 3; ++row)
                    out[3 + row] =
                        turn[row * 3] * normal[0] + turn[row * 3 + 1] * normal[1] + turn[row * 3 + 2] * normal[2];
                normalize(out + 3);
            } else {
                out[3] = out[4] = out[5] = 0;
            }
            if (uvs) cgltf_accessor_read_float(uvs, n, uv, 2);
            out[6] = uv[0];
            out[7] = uv[1];
            model_.vertices.insert(model_.vertices.end(), out, out + Model::stride);
        }

        Model::Part part;
        part.first = static_cast<uint32_t>(model_.indices.size());
        const cgltf_size count = primitive.indices ? primitive.indices->count : positions->count;
        for (cgltf_size n = 0; n + 2 < count; n += 3) {
            uint32_t corners[3];
            for (int k = 0; k < 3; ++k) {
                const cgltf_size index =
                    primitive.indices ? cgltf_accessor_read_index(primitive.indices, n + k) : n + k;
                corners[k] = static_cast<uint32_t>(base + (index < positions->count ? index : 0));
            }
            model_.indices.insert(model_.indices.end(), corners, corners + 3);
            if (!normals) flatNormal(corners);
        }
        part.count = static_cast<uint32_t>(model_.indices.size()) - part.first;
        part.material = material ? cgltf_material_index(&data_, material) : data_.materials_count;
        if (part.count) model_.parts.push_back(part);
        if (!normals)
            for (size_t n = base; n < model_.vertices.size() / Model::stride; ++n)
                normalize(&model_.vertices[n * Model::stride + 3]);
    }

    // Without normals: each corner's is the sum of its triangles', normalized once all are added.
    void flatNormal(const uint32_t corners[3]) {
        const float* a = &model_.vertices[corners[0] * Model::stride];
        const float* b = &model_.vertices[corners[1] * Model::stride];
        const float* c = &model_.vertices[corners[2] * Model::stride];
        const float u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        const float v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const float normal[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        for (int k = 0; k < 3; ++k)
            for (int row = 0; row < 3; ++row) model_.vertices[corners[k] * Model::stride + 3 + row] += normal[row];
    }

    const cgltf_data& data_;
    Model& model_;
};

}

Model loadModel(const std::filesystem::path& path) {
    const std::string file = path.string();
    cgltf_options options{};
    cgltf_data* parsed = nullptr;
    if (cgltf_parse_file(&options, file.c_str(), &parsed) != cgltf_result_success)
        throw std::runtime_error("not a glTF file");
    const std::unique_ptr<cgltf_data, void (*)(cgltf_data*)> data(parsed, cgltf_free);
    for (cgltf_size n = 0; n < data->extensions_required_count; ++n)
        if (std::strcmp(data->extensions_required[n], "KHR_materials_unlit") != 0)
            throw std::runtime_error(std::string("needs ") + data->extensions_required[n] + ", which isn't read");
    if (cgltf_load_buffers(&options, data.get(), file.c_str()) != cgltf_result_success)
        throw std::runtime_error("its buffers can't be read");
    if (cgltf_validate(data.get()) != cgltf_result_success) throw std::runtime_error("not a valid glTF file");

    Model model;
    for (cgltf_size n = 0; n < data->images_count; ++n) {
        try {
            model.images.push_back(decodeImage(imageBytes(data->images[n], path.parent_path())));
        } catch (const std::exception&) {
            model.images.emplace_back();
            model.warnings.push_back("image " + std::to_string(n) + " isn't a PNG that can be read: left out");
        }
    }
    for (cgltf_size n = 0; n < data->materials_count; ++n) {
        const cgltf_material& from = data->materials[n];
        Model::Material material;
        if (from.has_pbr_metallic_roughness) {
            std::memcpy(material.color, from.pbr_metallic_roughness.base_color_factor, sizeof material.color);
            const cgltf_texture* texture = from.pbr_metallic_roughness.base_color_texture.texture;
            if (texture && texture->image)
                material.image = static_cast<int>(cgltf_image_index(data.get(), texture->image));
        }
        material.unlit = from.unlit;
        material.opaque = from.alpha_mode != cgltf_alpha_mode_blend;
        if (from.alpha_mode == cgltf_alpha_mode_mask) material.cutoff = from.alpha_cutoff;
        model.materials.push_back(material);
    }
    model.materials.emplace_back();

    Reader reader(*data, model);
    if (const cgltf_scene* scene = data->scene ? data->scene : data->scenes_count ? &data->scenes[0] : nullptr) {
        for (cgltf_size n = 0; n < scene->nodes_count; ++n) reader.node(*scene->nodes[n]);
    } else {
        for (cgltf_size n = 0; n < data->nodes_count; ++n)
            if (!data->nodes[n].parent) reader.node(data->nodes[n]);
    }
    if (model.parts.empty()) throw std::runtime_error("no triangles to draw");
    return model;
}

}
