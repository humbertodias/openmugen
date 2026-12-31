// SPDX-License-Identifier: MIT

#include "render.hpp"
#include <mugen/screens/screenpack.hpp>

#include <algorithm>
#include <cmath>

namespace om {

namespace {

void backdrop(Video& video, const Stage& stage, double camera, double lift) {
    for (int i = 0; i < 24; ++i)
        video.fill(0, i * 10, video.width, 10,
                   {static_cast<Uint8>(24 + i), static_cast<Uint8>(28 + i * 2), static_cast<Uint8>(52 + i * 3), 255});
    int ground = static_cast<int>(stage.ground + lift);
    video.fill(0, ground - 8, video.width, video.height - ground + 8, {46, 50, 62, 255});
    for (int i = -20; i <= 20; ++i) {
        int x = static_cast<int>(video.width / 2 + i * 40 - camera);
        video.line(x, ground - 8, video.width / 2 + (x - video.width / 2) * 2, video.height, {86, 94, 116, 255});
    }
}

void drawFighter(Video& video, const Fighter& f, double originX, double originY) {
    const Frame* frame = f.frame();
    if (!frame || frame->group < 0) return;
    const Sprite* s = f.character.sprites.find(frame->group, frame->number);
    if (!s || !s->drawable()) return;
    double shake = f.hitShake > 0 && f.moveType == 'H' ? ((f.hitShake & 1) ? 1 : -1) : 0;
    Look look;
    look.flipH = (f.facing < 0) != frame->flipH;
    look.flipV = frame->flipV;
    look.blend = frame->additive || f.trans == 'A' ? Blend::Add : f.trans == 'S' ? Blend::Subtract : Blend::Normal;
    look.alpha = std::clamp(f.transAlpha, 0, 255);
    // Sprites and frame offsets are in the character's own pixels (Character::unit).
    look.scaleX = f.scaleX();
    look.scaleY = f.scaleY();
    if (f.angleDraw) {
        look.angle = f.angle * f.facing;
        look.scaleX *= f.drawScaleX;
        look.scaleY *= f.drawScaleY;
    }
    if (f.palFx.active()) look.recolor = [&](uint32_t c) { return f.palFx.apply(c); };
    video.draw(*s, originX + f.x + frame->x * f.facing * f.scaleX() + shake + f.offsetX,
               originY + f.y + frame->y * f.scaleY() + f.offsetY, look);
}

void drawExplod(Video& video, const Fighter& owner, const Explod& e, double originX, double originY,
                const Screenpack* effects, double zoom, int screenWidth) {
    const Animation* animation = owner.explodAnimation(e);
    if (!animation || animation->frames.empty()) return;
    Frame frame = animation->sample(e.age);
    if (frame.group < 0) return;
    const SpriteFile* sprites = e.common ? (effects ? &effects->fxSprites : nullptr) : &owner.character.sprites;
    const Sprite* s = sprites ? sprites->find(frame.group, frame.number) : nullptr;
    if (!s) return;
    Look look;
    look.flipH = (e.facing < 0) != frame.flipH;
    look.flipV = (e.vfacing < 0) != frame.flipV;
    double unit = e.common ? 1 : owner.unit();  // fightfx animations stay in 320x240 pixels
    look.scaleX = e.scaleX * unit;
    look.scaleY = e.scaleY * unit;
    look.blend = frame.additive || e.trans == 'A' ? Blend::Add : e.trans == 'S' ? Blend::Subtract : Blend::Normal;
    look.alpha = std::clamp(std::min(e.alpha, frame.alpha), 0, 255);
    double x = e.x + frame.x * e.facing * look.scaleX;
    double y = e.y + frame.y * look.scaleY;
    if (e.screen) {
        // Placed on the screen, so the zoom is undone.
        look.scaleX /= zoom;
        look.scaleY /= zoom;
        video.draw(*s, video.width / 2.0 + (x - screenWidth / 2.0) / zoom, y / zoom, look);
    } else video.draw(*s, originX + x, originY + y, look);
}

void drawProjectile(Video& video, const Fighter& owner, const Projectile& p, double originX, double originY) {
    const Animation* animation = owner.animation(p.animNow);
    if (!animation || animation->frames.empty()) return;
    Frame frame = animation->sample(p.animTick);
    if (frame.group < 0) return;
    const Sprite* s = owner.character.sprites.find(frame.group, frame.number);
    if (!s) return;
    Look look;
    look.flipH = (p.facing < 0) != frame.flipH;
    look.flipV = frame.flipV;
    look.scaleX = p.scaleX * owner.unit();
    look.scaleY = p.scaleY * owner.unit();
    look.blend = frame.additive ? Blend::Add : Blend::Normal;
    look.alpha = std::clamp(frame.alpha, 0, 255);
    video.draw(*s, originX + p.x + frame.x * p.facing * look.scaleX, originY + p.y + frame.y * look.scaleY, look);
}

void drawEnvColor(Video& video, const EnvColor& env) {
    video.fill(0, 0, video.width, video.height,
               {static_cast<Uint8>(std::clamp(env.red, 0, 255)), static_cast<Uint8>(std::clamp(env.green, 0, 255)),
                static_cast<Uint8>(std::clamp(env.blue, 0, 255)), 255});
}

// Every frameGap-th earlier image, oldest first: palbright, palcontrast and palpostbright once, then
// palmul and paladd once more for each step back in time.
void drawAfterImage(Video& video, const Fighter& f, double originX, double originY) {
    const AfterImage& a = f.afterImage;
    for (int i = static_cast<int>(a.ghosts.size()) - 1; i > 0; --i) {
        if (i % a.frameGap != 0) continue;
        const AfterImage::Ghost& g = a.ghosts[i];
        const Sprite* s = f.character.sprites.find(g.group, g.number);
        if (!s || !s->drawable()) continue;
        int steps = i / a.frameGap;
        Look look;
        look.recolor = [&](uint32_t c) {
            return mapChannels(desaturate(c, a.color, a.invert), [&](int n, double v) {
                v = (v + a.bright[n]) * a.contrast[n] / 100 + a.postBright[n];
                for (int step = 0; step < steps; ++step) v = std::clamp(v * a.mul[n] + a.add[n], 0.0, 255.0);
                return v;
            });
        };
        look.flipH = g.flipH;
        look.flipV = g.flipV;
        look.blend = a.trans == 'A' ? Blend::Add : a.trans == 'S' ? Blend::Subtract : Blend::Normal;
        look.scaleX = f.scaleX();
        look.scaleY = f.scaleY();
        video.draw(*s, originX + g.x, originY + g.y, look);
    }
}

void drawCast(Video& video, const Fighter& f, double originX, double originY, double scale, int alpha, bool dark) {
    const Frame* frame = f.frame();
    if (!frame || frame->group < 0 || scale == 0 || alpha <= 0) return;
    const Sprite* s = f.character.sprites.find(frame->group, frame->number);
    if (!s) return;
    Look look;
    look.flipH = (f.facing < 0) != frame->flipH;
    look.flipV = (scale > 0) != frame->flipV;
    look.scaleX = f.scaleX();
    look.scaleY = std::fabs(scale) * f.scaleY();
    look.alpha = alpha;
    if (dark) look.tint = {0, 0, 0, 255};
    video.draw(*s, originX + f.x + frame->x * f.facing * f.scaleX(), originY - (f.y + frame->y * f.scaleY()) * scale,
               look);
}

void drawBoxes(Video& video, const Fighter& f, double originX, double originY) {
    const Frame* frame = f.frame();
    if (!frame) return;
    auto outline = [&](const Box& b, SDL_Color color) {
        double flip = (frame->flipH ? -1 : 1) * f.facing * f.scaleX();
        double a = originX + f.x + b.x1 * flip;
        double c = originX + f.x + b.x2 * flip;
        video.outline(static_cast<int>(std::min(a, c)), static_cast<int>(originY + f.y + b.y1 * f.scaleY()),
                      static_cast<int>(std::fabs(c - a)), static_cast<int>((b.y2 - b.y1) * f.scaleY()), color);
    };
    for (const Box& b : frame->body) outline(b, {80, 140, 255, 255});
    for (const Box& b : frame->attack) outline(b, {255, 60, 60, 255});
}

}

void drawScene(Video& video, Match& match, const Stage& stage, const Screenpack* effects, int ticks, bool boxes,
               const Particles* particles, const std::vector<Layer>* layers) {
    const std::vector<Layer>& background = layers ? *layers : stage.layers;
    double shake = 0;
    if (match.events.shakeTime > 0)
        shake = (match.events.shakeTime & 1) ? match.events.shakeAmplitude : -match.events.shakeAmplitude;
    double highest = 0;
    for (int i = 0; i < match.players(); ++i) highest = std::min(highest, match.fighter(i).y);
    double cameraY = std::max(stage.boundHigh, std::min(0.0, (highest + stage.floorTension) * stage.verticalFollow));
    // The canvas is larger or smaller than 320x240 when zoomed: lift keeps the floor at the same screen height.
    double zoom = match.zoom;
    double lift = stage.ground / zoom - stage.ground;
    int widen = video.width / 2 - stage.screenWidth / 2;
    std::vector<const PalFx*> stageFx;
    for (const PalFx* fx : {&match.events.allPalFx, &match.events.bgPalFx})
        if (fx->active()) stageFx.push_back(fx);
    std::vector<const PalFx*> allFx;
    if (match.events.allPalFx.active()) allFx.push_back(&match.events.allPalFx);
    video.effects = stageFx;
    if (stage.layers.empty()) backdrop(video, stage, match.camera, lift);
    else video.layers(stage.sprites, background, match.camera, ticks, cameraY, &stage.animations, false, lift, widen);
    video.effects = allFx;
    double originX = video.width / 2.0 - match.camera;
    double originY = stage.ground - cameraY + shake + lift;
    // Players in sprpriority order (in player order on a tie), then helpers as they were made.
    std::vector<const Fighter*> cast;
    for (int i = 0; i < match.players(); ++i) cast.push_back(&match.fighter(i));
    std::stable_sort(cast.begin(), cast.end(),
                     [](const Fighter* a, const Fighter* b) { return a->sprPriority < b->sprPriority; });
    for (size_t i = match.players(); i < match.entities().size(); ++i) cast.push_back(match.entities()[i].get());
    for (const Fighter* f : cast) {
        drawCast(video, *f, originX, originY, 1.0, stage.reflection * 255 / 256, false);
        drawCast(video, *f, originX, originY, stage.shadowScale, stage.shadowAlpha, true);
    }
    const EnvColor& env = match.events.envColor;
    if (env.time > 0 && env.under) drawEnvColor(video, env);
    for (const Fighter* f : cast) drawAfterImage(video, *f, originX, originY);
    // Fighters and explods by sprpriority; on a tie the fighter goes first, behind.
    struct Drawable {
        int priority;
        const Fighter* fighter;
        const Explod* explod;
        const Projectile* projectile = nullptr;
    };
    std::vector<Drawable> order;
    for (const Fighter* f : cast) {
        order.push_back({f->sprPriority, f, nullptr});
        for (const Explod& e : f->explods)
            if (!e.onTop) order.push_back({e.sprPriority, f, &e});
        for (const Projectile& p : f->projectiles) order.push_back({p.sprPriority, f, nullptr, &p});
    }
    std::stable_sort(order.begin(), order.end(), [](const Drawable& a, const Drawable& b) {
        bool aFighter = !a.explod && !a.projectile;
        bool bFighter = !b.explod && !b.projectile;
        return a.priority < b.priority || (a.priority == b.priority && aFighter && !bFighter);
    });
    for (const Drawable& d : order) {
        if (d.projectile) drawProjectile(video, *d.fighter, *d.projectile, originX, originY);
        else if (d.explod) drawExplod(video, *d.fighter, *d.explod, originX, originY, effects, zoom, stage.screenWidth);
        else drawFighter(video, *d.fighter, originX, originY);
    }
    if (particles) {
        std::vector<Dot> dots;
        for (const Particle& p : particles->all())
            dots.push_back({originX + p.x, originY + p.y, p.size, p.red, p.green, p.blue,
                            1.0 - p.age / static_cast<double>(p.life)});
        video.dots(dots);
    }
    for (const Spark& s : match.sparks) {
        int x = static_cast<int>(originX + s.x);
        int y = static_cast<int>(originY + s.y);
        if (effects) {
            auto it = effects->fxAnimations.find(s.anim);
            if (it != effects->fxAnimations.end()) {
                if (s.age >= it->second.totalTime()) continue;
                Frame frame = it->second.sample(s.age);
                const Sprite* sprite = effects->fxSprites.find(frame.group, frame.number);
                if (!sprite) continue;
                Look look;
                look.flipH = (s.facing < 0) != frame.flipH;
                look.flipV = frame.flipV;
                look.blend = frame.additive ? Blend::Add : Blend::Normal;
                look.alpha = frame.alpha;
                video.draw(*sprite, x + frame.x * s.facing, y + frame.y, look);
                continue;
            }
        }
        if (s.dust) {
            // A gray puff that grows and fades over 16 ticks.
            if (s.age >= 16) continue;
            int radius = 2 + s.age / 2;
            Uint8 alpha = static_cast<Uint8>(150 - s.age * 9);
            for (int dy = -radius; dy <= 0; ++dy) {
                int half = static_cast<int>(std::sqrt(static_cast<double>(radius * radius - dy * dy)));
                video.fill(x - half, y + dy, half * 2 + 1, 1, {200, 190, 170, alpha});
            }
            continue;
        }
        if (s.age > 12) continue;
        int reach = 4 + s.age;
        SDL_Color color{static_cast<Uint8>(s.guarded ? 90 : 255), static_cast<Uint8>(s.guarded ? 180 : 200),
                        static_cast<Uint8>(s.guarded ? 255 : 60), static_cast<Uint8>(255 - s.age * 18)};
        for (int i = 0; i < 8; ++i) {
            double angle = i * 0.785398;
            video.line(x + static_cast<int>(std::cos(angle) * reach / 2),
                       y + static_cast<int>(std::sin(angle) * reach / 2), x + static_cast<int>(std::cos(angle) * reach),
                       y + static_cast<int>(std::sin(angle) * reach), color, true);
        }
    }
    video.effects = stageFx;
    if (!stage.layers.empty())
        video.layers(stage.sprites, background, match.camera, ticks, cameraY, &stage.animations, true, lift, widen);
    video.effects = allFx;
    for (const Fighter* f : cast)
        for (const Explod& e : f->explods)
            if (e.onTop) drawExplod(video, *f, e, originX, originY, effects, zoom, stage.screenWidth);
    video.effects.clear();
    if (env.time > 0 && !env.under) drawEnvColor(video, env);
    if (boxes) {
        for (const Fighter* f : cast) drawBoxes(video, *f, originX, originY);
        for (int i = 0; i < 2; ++i) {
            const Fighter& f = match.fighter(i);
            video.text(nullptr, "S " + std::to_string(f.stateNo) + " A " + std::to_string(f.anim),
                       i == 0 ? widen + 6 : video.width - widen - 6, static_cast<int>(46 / zoom), i == 0 ? 1 : -1, 0,
                       {180, 255, 180, 255});
        }
    }
}

}
