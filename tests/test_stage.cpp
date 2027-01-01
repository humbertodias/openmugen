// SPDX-License-Identifier: MIT

#include <cmath>
#include <filesystem>
#include <fstream>

#include <mugen/formats/text.hpp>
#include <mugen/game/character.hpp>
#include <mugen/game/match.hpp>
#include <mugen/game/stage.hpp>
#include "harness.hpp"

// Stage layers: masks, blending, the front layer, and Ikemen GO's layerno -1, behind the others.
OM_TEST(stage_layers) {
    om::Stage stage;
    stage.load(sample("om_stage.def",
                      "[BGdef]\n[BG back]\ntype = normal\nspriteno = 0,0\n"
                      "[BG front]\ntype = normal\nspriteno = 1,0\ntrans = add\nlayerno = 1\n"
                      "[BG far]\ntype = normal\nspriteno = 2,0\nlayerno = -1\n"));
    check(stage.layers.size() == 3 && !stage.layers[0].masked && stage.layers[1].masked && stage.layers[1].front,
          "stage layers loaded");
    check(!stage.layers[0].under && !stage.layers[1].under && stage.layers[2].under && !stage.layers[2].front,
          "layerno -1 is behind the fighters, under the others, not in front");
}

// Stage zoom: read from [Camera], out as the players part, in as they meet, 1 without it.
OM_TEST(zoom) {
    om::Stage stage;
    stage.load(sample("zoom.def", "[Camera]\nboundleft = -160\nboundright = 160\nzoomin = 1.5\nzoomout = 0.5\n"));
    om::Character kfm;
    kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
    om::Match fight(kfm, kfm, stage.bounds);
    auto place = [&](double left, double right, int ticks) {
        for (int i = 0; i < ticks; ++i) {
            fight.fighter(0).x = left;
            fight.fighter(1).x = right;
            fight.step(0, 0);
        }
    };
    place(-250, 250, 1);
    check(std::fabs(fight.zoom - 160.0 / 310) < 0.001 && fight.fighter(0).x == -250, "the camera zooms out at once");
    place(-20, 20, 1);
    check(fight.zoom < 0.54, "and back in gradually");
    place(-20, 20, 120);
    check(fight.zoom == 1.5, "up to zoomin");
    place(-900, 900, 1);
    check(fight.zoom == 0.5 && fight.fighter(0).x > -320 && fight.fighter(1).x < 320,
          "zoomout limits how far the players part");
    om::Match plain(kfm, kfm);
    plain.fighter(0).x = -900;
    plain.step(0, 0);
    check(plain.zoom == 1 && plain.fighter(0).x > -360, "no zoom by default");
}

// HD stages: the same dojo declared in 640x480 pixels is half the size in the world.
OM_TEST(hd_stages) {
    om::Stage plain, hd;
    plain.load("data/stages/dojo.def");
    std::string text = om::readFile("data/stages/dojo.def");
    size_t info = om::lower(text).find("[stageinfo]");
    text.insert(text.find('\n', info) + 1, "localcoord = 640,480\n");
    std::filesystem::path copy = std::filesystem::absolute("data/stages") / "dojo_hd_test.def";
    std::ofstream(copy, std::ios::binary) << text;
    hd.load(copy);
    std::filesystem::remove(copy);
    bool layers = hd.layers.size() == plain.layers.size();
    for (size_t i = 0; layers && i < hd.layers.size(); ++i)
        layers = hd.layers[i].scale == 0.5 && hd.layers[i].startX == plain.layers[i].startX * 0.5 &&
                 hd.layers[i].startY == plain.layers[i].startY * 0.5;
    check(hd.unit == 0.5 && plain.unit == 1 && hd.ground == plain.ground * 0.5 &&
              hd.bounds.left == plain.bounds.left * 0.5 && hd.bounds.startRight == plain.bounds.startRight * 0.5 &&
              layers && !hd.layers.empty(),
          "a 640x480 stage is scaled to the world");
}
