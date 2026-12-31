// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace om {

struct Burst {
    double x = 0;
    double y = 0;
    int count = 16;
    double speed = 3;
    double gravity = 0.15;
    double size = 3;
    int life = 20;
    int red = 255;
    int green = 180;
    int blue = 60;
};

struct Particle {
    double x, y, vx, vy, gravity, size;
    int age, life;
    int red, green, blue;
};

class Particles {
public:
    static constexpr size_t limit = 2000;

    void spawn(const Burst& b) {
        for (int i = 0; i < std::min(b.count, 200) && all_.size() < limit; ++i) {
            double angle = random() * 6.283185307179586;
            double speed = b.speed * (0.3 + 0.7 * random());
            all_.push_back({b.x, b.y, std::cos(angle) * speed, std::sin(angle) * speed, b.gravity, b.size, 0,
                            std::max(1, b.life), b.red, b.green, b.blue});
        }
    }

    void tick() {
        for (Particle& p : all_) {
            p.x += p.vx;
            p.y += p.vy;
            p.vy += p.gravity;
            ++p.age;
        }
        std::erase_if(all_, [](const Particle& p) { return p.age >= p.life; });
    }

    void clear() { all_.clear(); }
    const std::vector<Particle>& all() const { return all_; }

private:
    double random() {
        seed_ = seed_ * 1664525u + 1013904223u;
        return (seed_ >> 8) / 16777216.0;
    }

    std::vector<Particle> all_;
    uint32_t seed_ = 1;
};

}
