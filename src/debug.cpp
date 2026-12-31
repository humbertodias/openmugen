// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "debug.hpp"

#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

namespace om {

namespace {

std::string format(const char* pattern, ...) {
    char buffer[128];
    va_list args;
    va_start(args, pattern);
    std::vsnprintf(buffer, sizeof buffer, pattern, args);
    va_end(args);
    return buffer;
}

std::string keyNames(uint16_t keys) {
    const std::pair<uint16_t, const char*> names[] = {{KeyUp, "U"}, {KeyDown, "D"}, {KeyLeft, "L"},  {KeyRight, "R"},
                                                      {KeyA, "A"},  {KeyB, "B"},    {KeyC, "C"},     {KeyX, "X"},
                                                      {KeyY, "Y"},  {KeyZ, "Z"},    {KeyStart, "ST"}};
    std::string out;
    for (const auto& [key, name] : names)
        if (keys & key) out += std::string(name) + " ";
    return out.empty() ? "-" : out;
}

std::vector<std::string> describe(Fighter& f, int player) {
    auto it = f.character.animations.find(f.anim);
    int element = 0, elements = 0, attack = 0, body = 0;
    if (it != f.character.animations.end()) {
        element = it->second.elementAt(f.animTick) + 1;
        elements = static_cast<int>(it->second.frames.size());
    }
    if (const Frame* frame = f.frame()) {
        attack = static_cast<int>(frame->attack.size());
        body = static_cast<int>(frame->body.size());
    }
    std::string active;
    for (const std::string& name : f.active) active += name + " ";
    return {
        format("P%d %s", player, f.character.name.c_str()),
        format("STATE %d  PREV %d  TIME %d", f.stateNo, f.prevStateNo, f.time),
        format("TYPE %c  MOVE %c  PHYSICS %c  CTRL %d", f.stateType, f.moveType, f.physics, f.ctrl),
        format("ANIM %d  ELEM %d/%d  TICK %d", f.anim, element, elements, f.animTick),
        format("POS %.1f, %.1f  FACING %d", f.x, f.y, f.facing),
        format("VEL %.2f, %.2f", f.vx, f.vy),
        format("LIFE %d  POWER %d  DEF %.2f", f.life, f.power, f.defence),
        format("CLSN1 %d  CLSN2 %d  SPRPRI %d", attack, body, f.sprPriority),
        format("HITPAUSE %d  SHAKE %d  NOHIT %d", f.hitPause, f.hitShake, f.notHitTime),
        format("CONTACT %d  HIT %d  GUARD %d", f.moveContact, f.moveHit, f.moveGuarded),
        format("HITDEF %d  USED %d  DAMAGE %d", f.hitDefActive, f.hitDefUsed, f.hitDef.damage),
        format("GOTHIT %d  TIME %d/%d  FALL %d", f.getHit.damage, f.getHit.elapsed, f.getHit.hitTime, f.getHit.fall),
        "INPUT " + keyNames(f.input.current()),
        "CMD " + (active.empty() ? std::string("-") : active),
        format("MISSING %d", static_cast<int>(f.unsupported.size()))};
}

void block(Video& video, const std::vector<std::string>& lines, int x, int y, int width) {
    int scale = video.height / 240;
    video.fill(x * scale, y * scale, width * scale, (static_cast<int>(lines.size()) * 7 + 3) * scale, {0, 0, 0, 120});
    for (size_t i = 0; i < lines.size(); ++i)
        video.text(nullptr, lines[i].substr(0, static_cast<size_t>(width / 4 - 1)), (x + 2) * scale,
                   (y + 8 + static_cast<int>(i) * 7) * scale, 1, 0,
                   i == 0 ? SDL_Color{255, 230, 80, 255} : SDL_Color{190, 255, 190, 255}, scale);
}

}

void drawDebug(Video& video, Match* match, const DebugInfo& info) {
    int width = video.width * 240 / video.height;
    std::vector<std::string> top = {format("FPS %.1f  WORK %.2f MS  FRAME %d", info.fps, info.workTime, info.frame),
                                    format("SCREEN %s  %dX%d  PAUSED %d  BOXES %d", info.screen, video.width,
                                           video.height, info.paused, info.boxes)};
    if (match) {
        top.push_back(format("TIMER %d  CAMERA %.1f  ZOOM %.2f  WINNER %d", match->timer / 60, match->camera,
                             match->zoom, match->winner));
        top.push_back(format("DIST %.1f  SPARKS %d  SUPERPAUSE %d", match->fighter(1).x - match->fighter(0).x,
                             static_cast<int>(match->sparks.size()), match->superPause));
        block(video, describe(match->fighter(0), 1), 1, 50, width / 2 - 2);
        block(video, describe(match->fighter(1), 2), width / 2 + 1, 50, width / 2 - 2);
    }
    block(video, top, 1, 237 - static_cast<int>(top.size()) * 7 - 3, width - 2);
}

}
