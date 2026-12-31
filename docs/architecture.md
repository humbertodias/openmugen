# Architecture

- [Libraries and folders](#libraries-and-folders)
- [One frame](#one-frame)
- [One match tick](#one-match-tick)
- [Where each file is read](#where-each-file-is-read)

## Libraries and folders

| Target | Folders | What it is |
|--------|---------|------------|
| `om_core` | `src/formats`, `src/game`, `src/ui` | Everything but SDL: file formats, the fight, screens' data. The tests link only this. |
| `openmugen` | `src/platform`, plus the SDL parts of `src/ui` | The executable: window, audio, input, menus and drawing, on top of `om_core`. |
| `om_tests` | `tests` | Unit tests in areas, one ctest each (see [Testing](testing.md)). |
| `om_fighter_tests` | `tests` | Runs the scripted move tests of `tests/fighters`. |

Headers are included by name (`#include "fighter.hpp"`): the folders only group them. Code in `formats`, `game` and the core files of `ui` (screenpack, storyboard) must not include SDL; `om_core` is built without it.

## One frame

`main` calls `App::frame` (`src/platform/app.cpp`) about 60 times a second; the web build does the same from the browser's animation frame (`main_web.cpp`).

1. SDL events: quit, gamepads plugged in or out, debug keys (`F`, `F1` to `F4`, `F11`), key binding in Options.
2. Input: the keyboard (`input.cpp`, with the keys from `openmugen.cfg`) and the first two gamepads become two 16-bit key sets, or the `--script` input.
3. `Game::step` (`src/ui/game.cpp`) moves the current screen on: title, select, VS, storyboard, options, or a fight, whose `Rounds` (`round.cpp`) steps the `Match`.
4. Sounds the step produced are played (`audio.cpp`), and the music the screen wants is started or kept.
5. `Game::draw` draws the screen (`menu.cpp`, `render.cpp`), then the debug panel and the pause text, and `Video` shows the frame.

## One match tick

`Match::step` (`src/game/match.cpp`) runs one tick of a fight:

1. Timers: screen shake, PalFX, EnvColor, sparks.
2. Each fighter reads its keys and finds which commands of its CMD fire (`InputHistory`, `command.cpp`); partners and helpers too. Opponents are chosen by distance.
3. During a SuperPause only explods and projectiles move.
4. `Fighter::update` for every player and helper: the engine's own transitions (walking, jumping, crouching, run and hop back), then states -3, -2, -1 and the current state. Each controller runs when its triggers hold (`Expr::eval`, `expr.cpp`), through `Fighter::execute` (`fighter.cpp`); a Lua state function, if any, runs after its CNS controllers.
5. Hits and projectiles are resolved, positions advance, binds apply, new helpers appear, explods and projectiles move.
6. Players are pushed apart and kept on screen, and the camera follows and zooms.
7. Destroyed helpers go, then K.O. and time over decide the round.

## Where each file is read

| File | Read in |
|------|---------|
| INI-like DEF, CNS, CMD, AIR text | `parseIni` in `src/formats/text.hpp` |
| SFF v1 and v2, PCX, ACT | `SpriteFile` in `src/formats/formats.cpp` (PNG sprites through `png.cpp`) |
| AIR | `loadAnimations` in `src/formats/formats.cpp` |
| SND | `SoundFile` in `src/formats/formats.cpp` |
| WAV, MP3, Ogg music | `src/formats/music.cpp`, with the decoders in `third_party` |
| FNT | `Font` in `src/ui/screenpack.cpp` |
| Character DEF, CNS, CMD | `Character::load` in `src/game/character.cpp` (expressions in `expr.cpp`, commands in `command.cpp`) |
| Stage DEF | `Stage::load` in `src/game/stage.cpp` |
| `system.def`, `fight.def` | `Screenpack::load` in `src/ui/screenpack.cpp` |
| Storyboards | `Storyboard::load` in `src/ui/storyboard.cpp` |
| `select.def`, `chars`, `stages` | `Game::scan` in `src/ui/roster.cpp` |
| `openmugen.cfg` | `src/game/settings.cpp` |
| Fighter tests (`.test`) | `src/game/fighter_test.cpp` |
| Lua states | `src/game/lua_script.cpp`, with `-DOM_LUA=ON` |
