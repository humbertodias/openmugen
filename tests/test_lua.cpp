// SPDX-License-Identifier: MIT

#include <fstream>
#include <mugen/formats/text.hpp>
#include <mugen/game/character.hpp>
#include <mugen/game/match.hpp>
#include <mugen/game/mods.hpp>
#include <mugen/game/scene_script.hpp>
#include "harness.hpp"

#ifdef OM_LUA

// States written in Lua: triggers, controllers, their own statedef, and errors that don't stop the match.
OM_TEST(lua) {
    std::string def = om::readFile(testerDef("lua", ""));
    def.insert(def.find("[Files]") + 7, "\nlua = " + sample("moves.lua", R"lua(
        function state_m2(self)
            if self:stateno() == 0 and self:time() == 0 then self:changeState{ value = 9500 } end
        end
        statedef_9500 = { type = "S", physics = "N", ctrl = 0 }
        function state_9500(self)
            if self:time() == 0 then
                self:varSet{ v = 1, value = 7 }
                self:posAdd{ x = 10 }
                self:velSet{ x = "1 + var(1)" }
            end
            if self:var(1) == 7 and self:statetype() == "S" then self:varSet{ v = 2, value = 1 } end
            if self:time() == 2 then
                self:changeState{ value = 9501 }
                self:varSet{ v = 3, value = 1 }
            end
        end
        statedef_9501 = { type = "S" }
        function state_9501(self)
            if dofile or load or io or os then self:varSet{ v = 4, value = 1 } end
            while true do end
        end
    )lua")
                                                         .generic_string());
    om::Character scripted;
    scripted.load(sample("lua.def", def.c_str()), {"data"}, 1);
    om::Match fight(scripted, scripted);
    om::Fighter& p1 = fight.fighter(0);
    double start = p1.x;
    fight.step(0, 0);
    check(p1.stateNo == 9500 && p1.vars[1].toInt() == 7 && p1.x > start && p1.vx == 8, "a Lua state runs");
    for (int i = 0; i < 4; ++i) fight.step(0, 0);
    check(p1.stateNo == 9501 && p1.vars[2].toInt() == 1 && p1.vars[3].toInt() == 0, "leaving a Lua state ends it");
    check(p1.vars[4].toInt() == 0 && !p1.unsupported.empty(), "scripts are sandboxed and cannot hang");
    {
        sample("part.lua", R"lua(
        function Tester:state_m2()
            if self:stateNo() == 0 and self:time() == 0 then self:changeState{ value = 9600 } end
        end
        function Tester:state_9600()
            self:setStateParams{ stateType = "C", physics = "N", ctrl = 0 }
            if not (self:time()) and (self:alive()) then self.var[1] = (10 + (self:stateType() == "C")) end
            if (self:command("x") == 0) then self:varSet{ v = 2, value = self:getEnemy():stateNo() + 1 } end
        end
    )lua");
        std::string def = om::readFile(testerDef("sourcy", ""));
        def.insert(def.find("[Files]") + 7, "\nlua = " + sample("master.lua", R"lua(
        Tester = BaseClass(FightActor)
        require("debug")
        Tester.m_scriptList = { "part.lua" }
        FightActor.reloadScripts(Tester)
    )lua")
                                                             .generic_string());
        om::Character scripted;
        scripted.load(sample("sourcy.def", def.c_str()), {"data"}, 1);
        om::Match fight(scripted, scripted);
        om::Fighter& p1 = fight.fighter(0);
        for (int i = 0; i < 4; ++i) fight.step(0, 0);
        check(p1.stateNo == 9600 && p1.stateType == 'C' && p1.vars[1].toInt() == 11 && p1.vars[2].toInt() > 1,
              "a Sourcy character runs");
    }
    {
        sample("helper.lua", R"lua(return { value = 5 })lua");
        std::string def = om::readFile(testerDef("modules", ""));
        def.insert(def.find("[Files]") + 7, "\nlua = " + sample("modules.lua", R"lua(
            local helper = require "helper"
            commands = { { name = "tap", command = "a", time = 1 } }
            function state_m2(self)
                if self:command("tap") then self:varSet{ v = 1, value = helper.value } end
                self:varAdd{ v = 2, value = 1, persistent = 0 }
                self:varAdd{ v = 3, value = 1, ignorehitpause = 1 }
                self:varAdd{ v = 4, value = 1 }
                self.data.count = (self.data.count or 0) + 1
                self:varSet{ v = 5, value = self.data.count }
                self:getEnemy():varSet{ v = 6, value = 9 }
                if pcall(require, "../helper") then self:varSet{ v = 7, value = 1 } end
            end
        )lua")
                                                             .generic_string());
        om::Character scripted;
        scripted.load(sample("modules.def", def.c_str()), {"data"}, 1);
        om::Match fight(scripted, scripted);
        om::Fighter& p1 = fight.fighter(0);
        fight.step(om::KeyA, 0);
        p1.hitPause = 2;
        fight.step(0, 0);
        check(p1.vars[1].toInt() == 5 && p1.vars[7].toInt() == 0, "require and commands from Lua");
        check(p1.vars[2].toInt() == 1 && p1.vars[3].toInt() == 2 && p1.vars[4].toInt() == 1,
              "persistent and ignorehitpause");
        check(p1.vars[5].toInt() == 1 && fight.fighter(1).vars[5].toInt() == 2 && p1.vars[6].toInt() == 9,
              "each fighter has its own data and can change the other");
    }
    {
        std::filesystem::path folder = sample("modprobe", "").parent_path() / "mods";
        std::filesystem::create_directories(folder / "sparks");
        std::ofstream(folder / "sparks" / "mod.lua") << R"lua(
        function on_hit(hit)
            particles{ x = hit.x, y = hit.y, count = hit.guarded and 4 or 30 }
            if io or load then particles{} end
        end
    )lua";
        om::Mods mods;
        mods.load(folder);
        std::vector<om::Burst> bursts = mods.hit({10, -20, 50, false, 1});
        om::Particles particles;
        for (const om::Burst& b : bursts) particles.spawn(b);
        check(mods.names().size() == 1 && bursts.size() == 1 && particles.all().size() == 30, "a mod answers a hit");
        for (int i = 0; i < 100; ++i) particles.tick();
        check(particles.all().empty() && mods.errors().empty(), "and its particles end");
        mods.load(folder, {"sparks"});
        check(mods.names().empty(), "a disabled mod is not loaded");
        std::filesystem::remove_all(folder);
    }
}

OM_TEST(scene_script) {
    om::SceneScript script(sample("scene.lua", R"lua(
        function draw(scene)
            layer("Sky", { x = scene.tick, alpha = 999 })
            layer("floor", { visible = false })
            text{ text = scene.screen .. " " .. scene.p1.life .. " " .. scene.p1.name .. " " .. scene.time, x = 160, y = 20, align = 0 }
            box{ x = 1, y = 2, w = scene.width, h = 4, r = 10 }
            sprite{ group = 9000, number = 1, x = 20, flip = true }
            if scene.tick == 9 then while true do end end
        end
    )lua"));
    om::SceneView view;
    view.screen = "stage";
    view.tick = 5;
    view.players = {{0, 0, 800, 1000, 0, 500, 3000, "kfm"}};
    view.time = 42;
    const om::SceneOutput output = script.draw(view);
    check(output.texts.size() == 1 && output.texts[0].text == "stage 800 kfm 42" && output.boxes.size() == 1 &&
              output.boxes[0].w == 320 && output.boxes[0].color[0] == 10 && output.sprites.size() == 1 &&
              output.sprites[0].group == 9000 && output.sprites[0].flip,
          "a scene script draws text, boxes and sprites");
    om::Layer sky, floor, wall;
    sky.name = "sky";
    sky.scale = 0.5;
    floor.name = "floor";
    wall.name = "wall";
    const std::vector<om::Layer> layers = om::changedLayers({sky, floor, wall}, output);
    check(layers.size() == 2 && layers[0].startX == 2.5 && layers[0].alpha == 255 && layers[1].name == "wall",
          "and moves and hides layers by name");
    view.tick = 9;
    script.draw(view);
    check(!script.errors().empty(), "and cannot hang");
}

#endif
