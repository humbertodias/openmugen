# Changelog

## 2026, C++20 engine (TheVixcho, Humberto Dias)

- New engine in `src/`, written from scratch in C++20 and SDL2.
- Readers for SFF v1 and v2, AIR, SND, FNT, DEF, CNS and CMD.
- Arcade, VS, Training and Watch modes, with title, select, VS and options screens.
- Lifebars, round announcements and combo counter in the classic style.
- Own graphics, OFL fonts and CC0 audio: no M.U.G.E.N files are needed.
- The earlier engine, its launchers, its web build and its release workflows were removed.
- Continuous integration builds and tests the new engine.
- In-game debug panel on the `F` key.
- Web build of the new engine with Emscripten, published to GitHub Pages by the `web` workflow.
- Release workflow; Windows builds with MSYS2 UCRT64, and CI builds and tests on Linux, Windows and macOS.
- Packages need nothing installed: SDL is built into the game, and on Windows the C++ runtime. CPack makes them, in the release and in CI, which checks that each links only to the system's libraries, starts it on its own and keeps it for a week.
- Scripted move tests for each fighter, which can be watched on screen with `--test`.
- KFM specials, audio volume and random sounds.
- Combat common states, visual effects (afterimages, PalFX), simple controllers and sound channels.
- Explods, helpers, projectiles, trigger redirects and target controllers.
- Saved options, key configuration and Survival mode.
- Team Arcade, Team VS and Team Co-op.
- CPU opponents driven by the character's CNS AI through AILevel.
- Camera zooms out as the players part and back in as they meet.
- PNG sprites in SFF v2, and HD characters and stages scaled by their localcoord.
- Intro and ending storyboards in Arcade.
- MP3, Ogg and WAV music in menus, stages and storyboards, with CC0 tracks for the menus and the dojo.
- Run forward and hop back on double taps.
- Optional Lua states for characters (`-DOM_LUA=ON`).
- Lua scripts for stages, menus and lifebars.
- Experimental page in Options: the HD mod (drawing at a higher resolution, 16:9 stages), Lua states and the roster size.
- The dojo has a parallax floor and a zooming camera.
- Gamepad buttons documented.
- State controllers and triggers the engine doesn't run are reported when a character loads.
- `openmugen --check` reports, without opening the game, what each character uses that the engine doesn't run.
- SDL3 in place of SDL2, on the desktop and the web. Without SDL3 on the system, CMake builds it from source into the game, as on Ubuntu 24.04.
- CI runs the tests with sanitizers, fails on warnings and checks the formatting; the unit tests run as one ctest per area.
- Sources grouped in `src/formats`, `src/game`, `src/ui` and `src/platform`, with an [architecture](docs/architecture.md) page and contribution guidelines.
- The engine without SDL is libmugen (`libmugen/`), in layers (formats, game, screens, testing) that each build as a library and include as `<mugen/<layer>/<name>.hpp>`, for tools such as editors to reuse. The game's screens and SDL code stay in `src/app` and `src/platform`. Music decoding is a layer of its own, so the game and the screens build without the decoders, and the FNT and `select.def` readers are in the library.
- libmugen's `IniDocument` (`mugen::document`) keeps a DEF, CNS, CMD or AIR file as written, for editors: saving gives it back byte for byte, comments, case, spacing and line ends included, and setting a value changes only that value. `AirDocument` reads a file's actions as the engine does and edits their elements, boxes and actions the same way.
- `openmugen-editor`, a character editor in Qt 6 Widgets (`-DOM_EDITOR=ON`): it plays a character's actions with their collision boxes and edits their elements in a table or by dragging the sprite, with undo, saving the AIR file as written. It adds and removes elements, actions and collision boxes, and moves and resizes boxes by dragging them, keeping each block's count right. An element can take a copy of the default boxes it shares to edit them apart, and the character can be shown in any of its palettes. Elements move up and down with their own boxes. New actions go in number order, and the preview blends frames as the game does, subtractive ones included. CI builds and tests it on macOS, Linux and Windows, and it passes file paths to and from Qt in UTF-16, whatever the system's code page. A Character tab edits the DEF's `[Info]` and `[Files]` as written, saying which files are missing. A States tab edits the CNS and CMD's statedefs and controllers, on libmugen's new `StatesDocument`. A Commands tab edits the CMD's commands and `[Defaults]`, showing which times come from there and which commands the game can't read, on libmugen's new `CommandsDocument`; it and the States tab share one copy of the CMD. A Constants tab edits `[Data]`, `[Size]`, `[Velocity]` and `[Movement]` as the game keeps them across the character's files, with where each comes from and the values the game sets itself. The editor builds for the browser with Qt for WebAssembly, opening Kung Fu Man or an uploaded folder and downloading the files it saves. `spriteColors` in libmugen gives a sprite's colors without SDL.
- Releases have the data folder once, in a package of its own (`openmugen-data-<version>.zip`): the game's and the editor's packages come without it. `scripts/install.sh` (Linux and macOS) and `scripts/install.ps1` (Windows) install the game, the editor and the data together, and keep the player's own files when run again.
- The game and the editor show their version: `--version`, a corner of the title screen, Help > About, and the first line of `--check` and of an error. A release's is its tag; any other build's is what `git describe` gives, such as `v1.0.4-27-g221c602`, with the commit. The web page's footer has the version deployed.
- Editor: Sprites and Sounds tabs, adding, replacing, saving as PNG or WAV and removing a character's sprites and sounds, with their group, number and axis edited in place; Save writes the SFF (in its version) and the SND. SFF v1: when the first sprite isn't shared, or one of its own colors is between shared ones, the shared sprites are written first, so they stay shared.
- Editor: the Character tab edits the `[Arcade]` storyboards (`intro.storyboard`, `ending.storyboard`), saying whether each is found as the game finds it.
- Constants: one list of every constant the game reads (`constantUses`), with its built-in value and what the game does with it; the engine takes its built-in values from it, and `const()` gives them too when no file sets the constant (it gave 0). The editor's Constants tab shows every built-in value, and what each constant does.
- Checks: a controller without a parameter M.U.G.E.N's state controller reference lists as required is a warning, in `openmugen --check` and the editor's States tab. Kung Fu Man's state 191 had one (a PlaySnd whose `value = F5,2` was commented out): the line is back, as in Elecbyte's copy.
- Checks: the AIR file's problems, with their line (an element whose sprite isn't in the SFF, lines the game skips, actions without elements or used twice), in `openmugen --check` and in red in the editor's Animations tab; and the DEF's palettes, `stcommon` and storyboards that aren't there.
- `openmugen --inspect log.txt` and libmugen's `Match::inspector`: each tick, each player's state, the controllers that ran (file, line, the trigger that held) and the variables that changed.
- Editor: `File > New stage...` makes a stage from an image, an SFF and a DEF with one layer.
- Editor: a stage's sprites, in a Sprites panel of the stage window, saved with the stage.
- Editor: a stage's animations, in an Animations panel of the stage window.
- Editor: the stage view zooms as the game does, between the stage's zoomout and zoomin.
- Editor: a stage opened from a character's window shows that character standing at the start positions, with the stage's shadow and reflection.
- Mods: `on_match_start`, `on_tick` and `on_round_end`, and `fight()` to read the round, the time and each player.
- Stages: a layer of `layerno = -1` (Ikemen GO) is drawn behind those of layer 0, in the game and the editor, not in front of the fighters.
- Editor: `--stage stage.def` opens a stage with the character standing in it, and `--screenshot` draws it.
- Mods: `on_draw`, with `text`, `box` and `sprite` as lifebar scripts have them, a mod's sprites from its own `sprites.sff`.
- Mods: `sound{}` from a mod's own `sounds.snd` or the lifebars', and `music{}` from its folder instead of the stage's.
- Mods: `cinematic{}` plays a storyboard of a mod's folder with the fight paused. A mod's wrong `music{}` no longer jumps over C++ objects when it raises its Lua error.
- The GPU renderer (`-DOM_GPU=ON`) draws with Metal on macOS too: `tools/make_shaders.py` translates its shaders to MSL.
- Mods: `draw_model{}` draws a glTF 2.0 model of the mod's folder, placed, scaled and turned, with the GPU renderer: drawn with depth to a texture and put over the fight.
- libmugen installs as a CMake package with `-DOM_INSTALL_LIBMUGEN=ON`: `find_package(mugen)` gives its `mugen::<layer>` targets to projects outside the repository.
- The editor's web build links a Qt for WebAssembly of its own (`tools/qt_wasm.sh`: what it doesn't use left out, native Wasm exceptions, for size): its `.wasm` is 5.11 MB gzipped instead of 6.81 MB. Its page is the project's, with the logo while it loads; the game's web page shows the logo too.
- The GPU renderer draws with Direct3D 12 on Windows: `tools/make_shaders.py` compiles its shaders to DXIL with `dxc`. `tests/gpu_check.py` checks that it draws a mod's model, in CI on Windows.
- libmugen writes SFF v2 files too, with PNG sprites and palette choices, and PNG images (`encodePng`).
- libmugen writes SFF v1 and SND files (`SpriteFile::save`, `SoundFile::save`), which read back as the same sprites and sounds, and adds, replaces and removes sprites: the first step to importing sprites and sounds in the editor.
- The editor's Commands tab tries the commands: type the keys held tick by tick, and it shows on which ticks the game would have each command active.
- The editor in the browser opens stages from an uploaded folder, listing its stages when there are more than one, and downloads the DEF it saves. While a character or a stage has unsaved changes, the page asks before it is closed or left.
- `openmugen --check` says where each problem is, as `file:line:column: severity: message`, from libmugen's new `Diagnostic` (file, line, column, severity, message) that `Character` fills as it loads: controllers and triggers the engine doesn't run, expressions it can't read, controllers without a type, and commands that never fire. The editor's States tab shows the same problems in red where they are, as the text changes (`checkStates`).
- Releases have the editor's own packages for Linux, macOS and Windows, with the Qt it uses and Kung Fu Man, made and checked by `tools/package_editor.cmake` (the `editor-package` workflow). Unpacked in the game's folder as `editor`, the game's Open full editor finds it, on macOS too.
- `openmugen-editor` edits stages too: it shows a stage with the camera moving inside its limits, adds, removes, moves and drags its layers, and edits their values and the stage's, with undo; libmugen's `StageDocument` keeps the DEF as written.
- [Discord server](https://discord.gg/tBuKzrvBux) for the community.
- Code documentation with Doxygen (`Doxyfile`): libmugen, the game, the editor and the guides, published by the `web` workflow on GitHub Pages in `docs/`.

## 2025, revival (Humberto Dias)

- April: repository published on GitHub, SDL2 with an Emscripten web build, release pipeline, Valgrind and clang-format.
- July: CMake updates, renamed to OpenMugen, web template and log validation in CI.
- August: format check in CI.

## 2004, origin (Sahin Vardar)

- OpenMugen is created as a redevelopment of Elecbyte's M.U.G.E.N, published on SourceForge under GPL v2 or later.
