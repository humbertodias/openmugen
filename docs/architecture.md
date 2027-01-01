# Architecture

- [Libraries and folders](#libraries-and-folders)
- [One frame](#one-frame)
- [One match tick](#one-match-tick)
- [Where each file is read](#where-each-file-is-read)

## Libraries and folders

| Target | Folders | What it is |
|--------|---------|------------|
| `mugen::formats` | `libmugen/formats` | File formats: DEF/INI text, SFF, PCX, PNG, ACT, AIR, SND, FNT, and which music to play (`MusicCue`). |
| `mugen::music` | `libmugen/music` | Decoding WAV, MP3 and Ogg music. Links `formats`; only what plays music needs it. |
| `mugen::document` | `libmugen/document` | DEF, CNS, CMD and AIR text kept as written, for tools that edit and save it (`IniDocument`, `AirDocument` for actions, `StatesDocument` for statedefs and controllers, `CommandsDocument` for a CMD's commands and `StageDocument` for a stage's layers; `constantEntries` and `setConstant` for `[Data]`, `[Size]`, `[Velocity]` and `[Movement]`). Links `formats`. |
| `mugen::game` | `libmugen/game` | The fight: expressions, commands, controllers, characters, fighters, match, stages. Links `formats`. |
| `mugen::screens` | `libmugen/screens` | Screenpack (`system.def`, `fight.def`), storyboards and `select.def`. Links `game`. |
| `mugen::testing` | `libmugen/testing` | The scripted fighter tests. Links `game`. |
| `mugen::mugen` | | `formats`, `music`, `document`, `game` and `screens` together. |
| `openmugen` | `src/app`, `src/platform` | The executable: screens, menus, drawing, options, and SDL's window, audio and input, on top of libmugen. |
| `openmugen-editor` | `editor` | The character editor, in Qt 6 Widgets, on `formats` and `document` (see [Character editor](editor.md)). Built with `-DOM_EDITOR=ON`. |
| `om_tests` | `tests` | Unit tests in areas, one ctest each (see [Testing](testing.md)). |
| `om_fighter_tests` | `tests` | Runs the scripted move tests of `tests/fighters`. |

libmugen is everything MUGEN without SDL, for the game and for tools such as editors. Its headers are included as `<mugen/<layer>/<name>.hpp>`, and each layer sees only the headers of the layers it links: `formats` nothing, `music`, `document` and `game` `formats`, `screens` and `testing` `game`. A header from a later layer, or from the app, doesn't build. Nothing in `libmugen` may include SDL. The app's own headers are included by name (`#include "game.hpp"`).

## One frame

`main` calls `App::frame` (`src/platform/app.cpp`) about 60 times a second; the web build does the same from the browser's animation frame (`main_web.cpp`).

1. SDL events: quit, gamepads plugged in or out, debug keys (`F`, `F1` to `F4`, `F11`), key binding in Options.
2. Input: the keyboard (`input.cpp`, with the keys from `openmugen.cfg`) and the first two gamepads become two 16-bit key sets, or the `--script` input.
3. `Game::step` (`src/app/game.cpp`) moves the current screen on: title, select, VS, storyboard, options, or a fight, whose `Rounds` (`round.cpp`) steps the `Match`.
4. Sounds the step produced are played (`audio.cpp`), and the music the screen wants is started or kept.
5. `Game::draw` draws the screen (`menu.cpp`, `render.cpp`), then the debug panel and the pause text, and `Video` shows the frame.

## One match tick

`Match::step` (`libmugen/game/src/match.cpp`) runs one tick of a fight:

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
| INI-like DEF, CNS, CMD, AIR text | `parseIni` in `libmugen/formats/include/mugen/formats/text.hpp`; to edit and save, `IniDocument` in `libmugen/document/src/ini.cpp` |
| SFF v1 and v2, PCX, ACT | `SpriteFile` in `libmugen/formats/src/formats.cpp` (PNG sprites through `png.cpp`, which reads and writes PNG); it writes SFF v1 and v2 too (`encode`, `save`), and adds, inserts, replaces and removes sprites (`put`, `insert`, `remove`), knowing the version it read (`version`). In SFF v1 the shared palette is the first one in the file: when a shared sprite would read back not shared, the shared sprites are written first |
| AIR | `loadAnimations` and `parseAction` in `libmugen/formats/src/formats.cpp`; to edit and save, `AirDocument` in `libmugen/document/src/air.cpp` |
| SND | `SoundFile` in `libmugen/formats/src/formats.cpp`; it writes SND too (`encode`, `save`), and its sounds are a map to change (`waves`) |
| WAV, MP3, Ogg music | `libmugen/music/src/music.cpp`, with the decoders in `libmugen/third_party`; the music files are found by `findMusic` in `libmugen/formats/src/music_cue.cpp` |
| FNT | `Font` in `libmugen/formats/src/font.cpp` |
| Character DEF, CNS, CMD | `Character::load` in `libmugen/game/src/character.cpp` (expressions in `expr.cpp`, commands in `command.cpp`); to edit and save a CNS's or CMD's states, `StatesDocument` in `libmugen/document/src/states.cpp`, its commands `CommandsDocument` in `commands.cpp`, its constants in `constants.cpp`. The constants the game reads, with their built-in values and what it does with them: `constantUses` in `character.cpp`, which `Character::constant` takes the built-in values from |
| Stage DEF | `Stage::load` in `libmugen/game/src/stage.cpp` |
| `system.def`, `fight.def` | `Screenpack::load` in `libmugen/screens/src/screenpack.cpp` |
| Storyboards | `Storyboard::load` in `libmugen/screens/src/storyboard.cpp` |
| `select.def` | `loadSelect` in `libmugen/screens/src/select.cpp` |
| The roster (`select.def`, or the `chars` and `stages` folders) | `Game::scan` in `src/app/roster.cpp` |
| `openmugen.cfg` | `src/app/settings.cpp` |
| Fighter tests (`.test`) | `libmugen/testing/src/fighter_test.cpp` |
| Lua states | `libmugen/game/src/lua_script.cpp`, with `-DOM_LUA=ON` |
