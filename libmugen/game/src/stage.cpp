// SPDX-License-Identifier: MIT

#include <mugen/game/stage.hpp>

#include <mugen/formats/text.hpp>

namespace om {

Layer parseLayer(const Section& s) {
    auto number = [&](const char* key, size_t index, double fallback) {
        return numberAt(splitList(s.get(key)), index, fallback);
    };
    Layer layer;
    if (size_t space = s.title.find(' '); space != std::string::npos) layer.name = lower(s.title.substr(space + 1));
    layer.group = toInt(number("spriteno", 0, 0));
    layer.number = toInt(number("spriteno", 1, 0));
    layer.startX = number("start", 0, 0);
    layer.startY = number("start", 1, 0);
    layer.deltaX = number("delta", 0, 1);
    layer.deltaY = number("delta", 1, 1);
    layer.tileX = toInt(number("tile", 0, 0));
    layer.tileY = toInt(number("tile", 1, 0));
    layer.widthTop = number("width", 0, 0);
    layer.widthBottom = number("width", 1, 0);
    layer.velocityX = number("velocity", 0, 0);
    layer.velocityY = number("velocity", 1, 0);
    std::string trans = lower(s.get("trans"));
    layer.blend = trans.rfind("add", 0) == 0 ? 1 : trans.rfind("sub", 0) == 0 ? 2 : 0;
    layer.parallax = lower(s.get("type")) == "parallax";
    layer.masked = number("mask", 0, !trans.empty() && trans != "none" ? 1 : 0) != 0 || lower(s.get("type")) == "anim";
    layer.scaleTop = number("xscale", 0, 1);
    layer.scaleBottom = number("xscale", 1, 1);
    layer.yScaleStart = number("yscalestart", 0, 100);
    layer.yScaleDelta = number("yscaledelta", 0, 0);
    layer.spacingX = number("tilespacing", 0, 0);
    layer.spacingY = number("tilespacing", 1, number("tilespacing", 0, 0));
    if (trans.rfind("addalpha", 0) == 0) {
        layer.blend = 0;
        layer.alpha = static_cast<int>(std::min(255.0, number("alpha", 0, 255)));
        layer.masked = true;
    }
    layer.anim = toInt(number("actionno", 0, -1));
    const int layerNo = static_cast<int>(number("layerno", 0, 0));
    layer.front = layerNo > 0;
    layer.under = layerNo < 0;
    layer.windowed = !s.get("window").empty();
    for (size_t i = 0; i < 4; ++i) layer.window[i] = number("window", i, layer.window[i]);
    return layer;
}

void Stage::load(const std::filesystem::path& def) { load(def, readFile(def)); }

void Stage::load(const std::filesystem::path& def, const std::string& text) {
    std::filesystem::path base = def.parent_path();
    auto number = [](const Section& s, const char* key, size_t index, double fallback) {
        return numberAt(splitList(s.get(key)), index, fallback);
    };
    layers.clear();
    script.clear();
    spritesFile.clear();
    unit = 1;
    screenWidth = 320;
    bounds.halfScreen = 160;
    const std::vector<Section> sections = parseIniText(text);
    animations = animationsOf(sections);
    for (const Section& s : sections) {
        if (s.title == "camera") {
            verticalFollow = number(s, "verticalfollow", 0, 0);
            boundHigh = number(s, "boundhigh", 0, 0);
            floorTension = number(s, "floortension", 0, 0);
            bounds.zoomIn = std::clamp(number(s, "zoomin", 0, 1), 1.0, 4.0);
            bounds.zoomOut = std::clamp(number(s, "zoomout", 0, 1), 0.25, 1.0);
            bounds.startZoom = std::clamp(number(s, "startzoom", 0, 1), bounds.zoomOut, bounds.zoomIn);
        }
        if (s.title == "shadow") {
            shadowScale = number(s, "yscale", 0, shadowScale);
            shadowAlpha = toInt(number(s, "intensity", 0, shadowAlpha));
        }
        if (s.title == "reflection") reflection = toInt(number(s, "intensity", 0, 0));
        if (s.title == "info") name = unquote(s.get("name", name));
        if (s.title == "camera") {
            bounds.left = number(s, "boundleft", 0, bounds.left);
            bounds.right = number(s, "boundright", 0, bounds.right);
        }
        if (s.title == "playerinfo") {
            bounds.startLeft = number(s, "p1startx", 0, bounds.startLeft);
            bounds.startRight = number(s, "p2startx", 0, bounds.startRight);
            bounds.partnerLeft = number(s, "p3startx", 0, bounds.partnerLeft);
            bounds.partnerRight = number(s, "p4startx", 0, bounds.partnerRight);
        }
        if (s.title == "files" && !s.get("lua").empty()) script = resolveFile(base, s.get("lua"));
        if (s.title == "music") {
            music.file = findMusic(s.get("bgmusic"), {base, base.parent_path()});
            // bgvolume is an offset from -255 to 255, 0 being the file's own level.
            music.volume = std::clamp(1 + number(s, "bgvolume", 0, 0) / 255, 0.0, 2.0);
            music.loopStart = static_cast<long>(number(s, "bgmloopstart", 0, 0));
            music.loopEnd = static_cast<long>(number(s, "bgmloopend", 0, -1));
        }
        if (s.title == "stageinfo") {
            ground = number(s, "zoffset", 0, ground);
            double height = number(s, "localcoord", 1, number(s, "localcoord", 0, 320) * 3 / 4);
            double full = number(s, "localcoord", 0, 320);
            if (!wide && full > 0) unit = 320 / full;
            if (wide && height > 0) {
                unit = 240 / height;
                double wide = number(s, "localcoord", 0, 320) * unit;
                screenWidth = std::clamp(2 * static_cast<int>(wide / 2), 320, 428);
                bounds.halfScreen = screenWidth / 2.0;
            }
        }
        if (s.title == "bgdef" && !s.get("spr").empty()) {
            std::filesystem::path file = resolveFile(base, s.get("spr"));
            if (!std::filesystem::exists(file)) file = resolveFile(base.parent_path(), s.get("spr"));
            sprites.load(file);
            spritesFile = file;
        }
        if (s.title.rfind("bg ", 0) == 0) {
            std::string type = lower(s.get("type", "normal"));
            if (type == "normal" || type == "parallax" || type == "anim") layers.push_back(parseLayer(s));
        }
    }
    // An HD stage's numbers are in its localcoord pixels: everything goes to the world's 320x240.
    if (unit == 1) return;
    for (double* d : {&bounds.left, &bounds.right, &bounds.startLeft, &bounds.startRight, &bounds.partnerLeft,
                      &bounds.partnerRight, &ground, &boundHigh, &floorTension})
        *d *= unit;
    for (Layer& layer : layers) {
        for (double* d : {&layer.startX, &layer.startY, &layer.velocityX, &layer.velocityY, &layer.spacingX,
                          &layer.spacingY, &layer.widthTop, &layer.widthBottom, &layer.window[0], &layer.window[1],
                          &layer.window[2], &layer.window[3]})
            *d *= unit;
        layer.scale = unit;
    }
}

}
