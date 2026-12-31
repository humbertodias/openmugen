// SPDX-License-Identifier: MIT

#include <mugen/game/scene_script.hpp>

namespace om {

std::vector<Layer> changedLayers(std::vector<Layer> layers, const SceneOutput& output) {
    if (output.layers.empty()) return layers;
    std::vector<Layer> out;
    for (Layer& layer : layers) {
        auto found = output.layers.find(layer.name);
        if (found == output.layers.end()) {
            out.push_back(layer);
            continue;
        }
        const LayerChange& change = found->second;
        if (!change.visible) continue;
        if (change.x) layer.startX += *change.x * layer.scale;
        if (change.y) layer.startY += *change.y * layer.scale;
        if (change.anim) layer.anim = *change.anim;
        if (change.alpha) {
            layer.alpha = *change.alpha;
            layer.masked = true;
        }
        out.push_back(layer);
    }
    return out;
}

}
