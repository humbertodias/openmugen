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
    {
        // The other events, and fight(): each answer is a burst whose x and y carry what the mod saw.
        std::filesystem::path folder = sample("modevents", "").parent_path() / "mods";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder / "watch");
        std::ofstream(folder / "watch" / "mod.lua") << R"lua(
        function on_match_start()
            local f = fight()
            particles{ x = f.players[1].life, y = f.round, count = #f.players }
            particles{ x = f.players[2].lifemax, y = f.timer, count = f.players[2].side }
        end
        function on_tick(tick)
            local f = fight()
            if f == nil then particles{ x = -1 } return end
            particles{ x = tick, y = f.players[1].x, count = f.players[1].state }
        end
        function on_round_end(winner)
            particles{ x = winner, y = fight().winner }
        end
    )lua";
        om::Character kfm;
        kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
        om::Match match(kfm, kfm);
        om::Mods mods;
        mods.load(folder);
        std::vector<om::Burst> none = mods.tick(0);
        check(none.size() == 1 && none[0].x == -1, "fight() is nil outside a fight");
        mods.setFight(&match, 2);
        match.fighter(0).life = 640;
        std::vector<om::Burst> start = mods.matchStart();
        check(start.size() == 2 && start[0].x == 640 && start[0].y == 2 && start[0].count == 2 && start[1].x == 1000 &&
                  start[1].y == 99 * 60 && start[1].count == 2,
              "on_match_start, and fight(): the players' life and its most, their side, the round and the time");
        match.fighter(0).x = -70;
        std::vector<om::Burst> ticked = mods.tick(12);
        check(ticked.size() == 1 && ticked[0].x == 12 && ticked[0].y == -70 && ticked[0].count == 0,
              "on_tick, with a player's place and state");
        match.winner = 1;
        std::vector<om::Burst> ended = mods.roundEnd(2);
        check(ended.size() == 1 && ended[0].x == 2 && ended[0].y == 2 && mods.errors().empty(),
              "on_round_end, with the winner as fight() says it");
        mods.setFight(nullptr, 0);
        std::filesystem::remove_all(folder);
    }
    {
        // on_draw: text, boxes and sprites, from the mod's own sprites.sff or the fight's and the stage's.
        std::filesystem::path folder = sample("moddraw", "").parent_path() / "mods";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder / "a_hud");
        std::filesystem::create_directories(folder / "b_bare");
        std::filesystem::create_directories(folder / "c_broken");
        std::filesystem::copy_file("data/stages/dojo.sff", folder / "a_hud" / "sprites.sff");
        std::ofstream(folder / "a_hud" / "mod.lua") << R"lua(
        function on_draw()
            text{ text = "Round " .. fight().round, x = 160, y = 20, align = 0, r = 255, g = 200, b = 0 }
            box{ x = 10, y = 30, w = 50, h = 4, r = 255, a = 128 }
            sprite{ group = 0, number = 0, x = 5, y = 6 }
            sprite{ group = 1, number = 2, x = 7, y = 8, file = "fight" }
            sprite{ group = 3, number = 4, x = 9, y = 10, file = "Stage", flip = true }
            particles{ x = 0, y = -40, count = 5 }
        end
    )lua";
        std::ofstream(folder / "b_bare" / "mod.lua") << R"lua(
        function on_draw()
            sprite{ group = 0, number = 0, x = 1, y = 1 }
            text{ text = "bare" }
        end
    )lua";
        std::ofstream(folder / "c_broken" / "mod.lua") << "function on_draw() error('broken draw') end\n";
        om::Character kfm;
        kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
        om::Match match(kfm, kfm);
        om::Mods mods;
        mods.load(folder);
        mods.setFight(&match, 3);
        const om::SceneOutput& drawn = mods.draw();
        check(drawn.texts.size() == 2 && drawn.texts[0].text == "Round 3" && drawn.texts[0].x == 160 &&
                  drawn.texts[0].color[1] == 200 && drawn.texts[1].text == "bare",
              "on_draw: text from every mod, in their order");
        check(drawn.boxes.size() == 1 && drawn.boxes[0].w == 50 && drawn.boxes[0].color[3] == 128, "and boxes");
        check(drawn.sprites.size() == 3, "a sprite from a mod without sprites.sff is left out");
        check(drawn.sprites.size() == 3 && drawn.sprites[0].sprites && drawn.sprites[0].sprites->find(0, 0) &&
                  drawn.sprites[0].x == 5,
              "a mod's own sprite comes from its sprites.sff");
        check(drawn.sprites.size() == 3 && !drawn.sprites[1].sprites && !drawn.sprites[1].stage &&
                  !drawn.sprites[2].sprites && drawn.sprites[2].stage && drawn.sprites[2].flip,
              "file = \"fight\" and \"stage\" (in any case) name the lifebars' and the stage's");
        check(mods.bursts().size() == 1 && mods.bursts()[0].count == 5, "particles from on_draw");
        check(mods.errors().size() == 1 && mods.errors().begin()->find("broken draw") != std::string::npos,
              "an error in on_draw is reported, and the others still draw");
        check(mods.draw().texts.size() == 2, "each frame starts from nothing");
        mods.setFight(nullptr, 0);
        std::filesystem::remove_all(folder);
    }
    {
        // sound{} and music{}: the mod's own sounds.snd and files, the lifebars' sounds with file = "fight".
        std::filesystem::path folder = sample("modsound", "").parent_path() / "mods";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder / "a_loud" / "music");
        std::filesystem::create_directories(folder / "b_quiet");
        std::filesystem::copy_file("data/chars/kfm/kfm.snd", folder / "a_loud" / "sounds.snd");
        std::ofstream(folder / "a_loud" / "music" / "Theme.ogg") << "not read here";
        std::ofstream(folder / "a_loud" / "mod.lua") << R"lua(
        function on_match_start()
            sound{ group = 5, number = 1, volume = 0.5, channel = 3, pan = -2 }
            sound{ group = 7, number = 0, file = "fight" }
            music{ file = "music/theme.ogg", loop = false, volume = 0.8 }
        end
        function on_tick(tick)
            if tick == 1 then music{ file = "../b_quiet/mod.lua" } end
            if tick == 2 then music{ file = "/etc/hosts" } end
            if tick == 3 then music{} end
        end
    )lua";
        std::ofstream(folder / "b_quiet" / "mod.lua")
            << "function on_match_start() sound{ group = 0, number = 0 } end\n";
        om::SoundFile lifebars;
        om::Mods mods;
        mods.load(folder);
        mods.setFightSounds(&lifebars);
        om::Character kfm;
        kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
        om::Match match(kfm, kfm);
        mods.setFight(&match, 1);
        mods.matchStart();
        const std::vector<om::Sound> sounds = mods.takeSounds();
        check(sounds.size() == 2 && sounds[0].group == 5 && sounds[0].number == 1 && sounds[0].volume == 0.5 &&
                  sounds[0].channel == 3 && sounds[0].pan == -1 && sounds[0].owner && sounds[0].owner != &lifebars &&
                  sounds[1].owner == &lifebars && sounds[1].group == 7,
              "sound{}: from the mod's sounds.snd, its pan kept in -1 to 1, or the lifebars' with file = \"fight\"; "
              "none from a mod without sounds.snd");
        check(mods.takeSounds().empty(), "the sounds are taken once");
        check(mods.music() && om::lower(mods.music()->file.filename().string()) == "theme.ogg" && !mods.music()->loop &&
                  mods.music()->volume == 0.8,
              "music{}: a file of the mod's folder, its case loosely");
        mods.tick(1);
        mods.tick(2);
        check(mods.music() && om::lower(mods.music()->file.filename().string()) == "theme.ogg" &&
                  mods.errors().size() == 2,
              "nothing above the mod's folder, nor an absolute path: an error, the music as it was");
        mods.tick(3);
        check(!mods.music(), "music{} gives the stage's music back");
        mods.matchStart();
        mods.setFight(nullptr, 0);
        check(!mods.music(), "and the fight's end too");
        std::filesystem::remove_all(folder);
    }
    {
        // cinematic{}: a storyboard of the mod's folder, for the game to play; the last one asked.
        std::filesystem::path folder = sample("modcinematic", "").parent_path() / "mods";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder / "scenes" / "story");
        std::ofstream(folder / "scenes" / "story" / "First.def") << "[SceneDef]\n";
        std::ofstream(folder / "scenes" / "story" / "second.def") << "[SceneDef]\n";
        std::ofstream(folder / "scenes" / "mod.lua") << R"lua(
        function on_tick(tick)
            if tick == 0 then cinematic{ file = "story/first.def" } cinematic{ file = "story/second.def" } end
            if tick == 1 then cinematic{ file = "../scenes/story/second.def" } end
            if tick == 2 then cinematic{ file = "story/missing.def" } end
        end
        function on_draw() cinematic{ file = "story/first.def" } end
    )lua";
        om::Mods mods;
        mods.load(folder);
        check(mods.takeCinematic().empty(), "no cinematic until one is asked");
        mods.tick(0);
        const std::filesystem::path asked = mods.takeCinematic();
        check(asked.filename() == "second.def" && std::filesystem::is_regular_file(asked),
              "cinematic{}: a storyboard of the mod's folder, the last one asked");
        check(mods.takeCinematic().empty(), "taken once");
        mods.tick(1);
        mods.tick(2);
        check(mods.takeCinematic().empty() && mods.errors().size() == 2,
              "none from above the mod's folder, nor one that isn't there: errors");
        mods.draw();
        check(mods.takeCinematic().empty(), "nor from on_draw");
        std::filesystem::remove_all(folder);
    }
    {
        // draw_model{}: a glTF file of the mod's folder, placed and turned, for the GPU renderer.
        std::filesystem::path folder = sample("modmodel", "").parent_path() / "mods";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder / "ship" / "models");
        std::ofstream(folder / "ship" / "models" / "Ship.glb") << "glTF";
        std::ofstream(folder / "ship" / "mod.lua") << R"lua(
        local frame = 0
        function on_draw()
            frame = frame + 1
            draw_model{ file = "models/ship.glb", x = 160, y = 120, scale = 40, yaw = frame * 90, pitch = 10 }
            draw_model{ file = "models/ship.glb" }
            if frame == 2 then draw_model{ file = "../ship/models/ship.glb" } end
            if frame == 3 then draw_model{ file = "models/missing.glb" } end
            if frame == 6 then for i = 1, 40 do draw_model{ file = "models/ship.glb" } end end
        end
    )lua";
        om::Mods mods;
        mods.load(folder);
        const om::SceneOutput& drawn = mods.draw();
        check(drawn.models.size() == 2 &&
                  om::lower(std::filesystem::path(drawn.models[0].file).filename().string()) == "ship.glb" &&
                  drawn.models[0].x == 160 && drawn.models[0].y == 120 && drawn.models[0].scale == 40 &&
                  drawn.models[0].yaw == 90 && drawn.models[0].pitch == 10 && drawn.models[0].roll == 0,
              "draw_model{}: a model of the mod's folder, its case loosely, placed and turned");
        check(drawn.models[1].x == 0 && drawn.models[1].scale == 1 && drawn.models[1].yaw == 0,
              "at 0, 0, its own size and unturned when not said");
        check(mods.draw().models.size() == 2 && mods.draw().models.size() == 2 && mods.errors().size() == 2,
              "none from above the mod's folder, nor one that isn't there: errors");
        check(mods.draw().models.size() == 2 && mods.draw().models[0].yaw == 90 * 5, "asked again each frame");
        check(mods.draw().models.size() == 32 && mods.errors().size() == 2, "at most 32 in a frame");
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
