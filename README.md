
[![CI](https://github.com/humbertodias/openmugen/actions/workflows/ci.yml/badge.svg)](https://github.com/humbertodias/openmugen/actions/workflows/ci.yml)
[![web](https://github.com/humbertodias/openmugen/actions/workflows/web.yml/badge.svg)](https://github.com/humbertodias/openmugen/actions/workflows/web.yml)
[![Ask DeepWiki](https://img.shields.io/badge/Ask-DeepWiki-blue?logo=bookstack)](https://deepwiki.com/humbertodias/openmugen)
![GitHub all releases](https://img.shields.io/github/downloads/humbertodias/openmugen/total)


# 🥋 OpenMugen

**OpenMugen** is a free and open-source 2D fighting game engine inspired by the classic **M.U.G.E.N**, built with **SDL2**.  
Its main goal is to offer a **simple**, **extensible**, and **cross-platform** foundation for creating customizable fighting games.

Engine recomp written from scratch in **C++20**, that reads M.U.G.E.N file formats.


## 🎮 Controls

| Action            | Player 1        | Player 2           |
|-------------------|-----------------|--------------------|
| Movement          | `W` `A` `S` `D` | Arrow keys         |
| Punches (x, y, z) | `U` `I` `O`     | Keypad `4` `5` `6` |
| Kicks (a, b, c)   | `J` `K` `L`     | Keypad `1` `2` `3` |
| Start             | `Enter`         | Keypad `Enter`     |

Gamepads are supported soon.

| Key   | Function                              |
|-------|---------------------------------------|
| `Esc` | Go back; quit from the title screen   |
| `F`   | Debug panel: collision boxes, FPS and fighter data |
| `F1`  | Collision boxes and state numbers     |
| `F2`  | Restart the match                     |
| `F3`  | Pause                                 |
| `F4`  | Advance one frame while paused        |
| `F11` | Fullscreen                            |

---

## 🖥️ Desktop Version

### Requirements (Ubuntu/Debian)

```bash
sudo apt install cmake g++ libsdl2-dev
```

### Build Instructions

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

### Run

The engine looks for its `data` folder in the current directory first, then next to the executable, so it also starts from a release package or by double-clicking it:

```bash
./build/openmugen
```

No M.U.G.E.N installation or files are needed: the interface, fonts, stage and sounds come with the engine.

If you have your own M.U.G.E.N folder you can also load its content with `--mugen /path/to/mugen`, the `MUGEN_DIR` environment variable or a `mugen = /path/to/mugen` line in `openmugen.cfg`.

| Option | Description |
|--------|-------------|
| `--p1 kfm --p2 kfm --stage dojo` | Go straight to a fight |
| `--fullscreen` | Start in fullscreen |

## 🌐 Web Version

The engine also runs in the browser through [Emscripten](https://emscripten.org). The `data` folder is bundled into `index.data`, and touch screens get on-screen controls for player 1.

```bash
source /path/to/emsdk/emsdk_env.sh
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
python3 -m http.server -d build-web
```

Then open http://localhost:8000. The page must be served over HTTP: opening `index.html` as a file does not work.

The `web` workflow builds the web version on every push and pull request, and publishes it to GitHub Pages for `v*` tags or when run by hand.

## 🕹️ Game Modes

| Mode     | Description                                |
|----------|--------------------------------------------|
| Arcade   | Fights against the CPU, one per character  |
| VS Mode  | Two players                                |
| Training | No timer and no K.O., life refills         |
| Watch    | CPU against CPU                            |
| Options  | Time, rounds, difficulty and volume        |

## 📊 Status

| Area       | Working                                                    | Missing |
|------------|------------------------------------------------------------|---------|
| Sprites    | SFF v1, SFF v2 (raw, RLE8, RLE5, LZ5), ACT palettes        | PNG sprites in SFF v2 |
| Animation  | AIR with Clsn1/Clsn2, flips, scale, angle, additive and subtractive blend | |
| Characters | DEF, CNS, CMD, common triggers and state controllers       | Helpers, projectiles, explods, afterimage, palfx, redirects |
| Combat     | HitDef, hits, guarding, simple throws, K.O., time over     | Hit priority, juggling, air recovery, teams |
| Stages     | Normal, parallax and animated BGs, shadows, reflections, vertical follow | Zoom |
| Sound      | SND effects, announcer and K.O. sounds                     | Music |
| Interface  | Title, select, VS, options, rounds, lifebars, combo counter, FNT v1/v2 fonts | Team and survival modes, key configuration |
| Extras     | Basic CPU opponent                                         | CNS AI, storyboards, HD characters and stages |

## 📁 Project Layout

| Folder  | Contents |
|---------|----------|
| `src`   | Engine code |
| `data`  | Common states, commands, interface, stage, sounds and the sample character (Kung Fu Man, by Elecbyte, see its [readme](data/kfm/readme.txt)) |
| `audio` | Source audio clips, see the [credits](audio/CREDITS.md) |
| `fonts` | Source fonts, see the [credits](fonts/CREDITS.md) |
| `tools` | Builds the graphics and sound files (needs Python, FFmpeg and ImageMagick) |
| `tests` | Automated tests |

## 👥 Contributors

### Sahin Vardar: creator of the project

Sahin created [OpenMugen](http://openmugen.sourceforge.net/) in 2004, as a redevelopment of Elecbyte's M.U.G.E.N meant to be compatible with it. That code was released under the GPL, version 2 or later.

### [Humberto Dias](https://github.com/humbertodias): revival of the project

In 2025 Humberto brought the project to [GitHub](https://github.com/humbertodias/openmugen), moved it to SDL2 and CMake, added a web build and continuous integration, and kept it maintained. That code is available in his repository.

### [TheVixcho](https://github.com/TheVixcho): creator of the modern C++ version

TheVixcho leads the C++20 engine, written from scratch to stay close to the classic M.U.G.E.N. Its documented features are:

- **File formats:** readers for SFF v1 and v2, AIR, SND, FNT v1 and v2, DEF, CNS and CMD.
- **Combat:** common states, triggers and state controllers, hits, guarding, simple throws, getting up, K.O., time over and combo counter.
- **Screens:** title, character and stage select, VS, options, round announcements and lifebars.
- **Stages:** normal, parallax and animated layers, shadows, reflections and vertical camera follow.
- **Modes:** Arcade, VS, Training and Watch.
- **Content without M.U.G.E.N files:** its own interface, stage and sparks, free fonts ([credits](fonts/CREDITS.md)) and CC0 audio ([credits](audio/CREDITS.md)).

## 🚧 Roadmap

- [x] Player movement
- [x] Hitbox and collision system
- [x] Sound effects
- [x] Character animations and scripting
- [x] Basic AI opponent
- [x] Classic title, character select and VS screens
- [ ] Music
- [ ] Helpers, projectiles and explods
- [ ] Team and survival modes
- [ ] Key configuration
- [ ] HD characters and stages
- [x] Web build for the new engine


## 📜 Credits and History

See [CREDITS.md](CREDITS.md) and [CHANGELOG.md](CHANGELOG.md).

## 🤝 Contributing

Pull requests are welcome!  
If you find a bug or have a feature suggestion, feel free to [open an issue](https://github.com/humbertodias/openmugen/issues).


## 📄 License

OpenMugen is licensed under the [MIT License](LICENSE).

M.U.G.E.N is a creation of Elecbyte. This project is not affiliated with Elecbyte. The audio in `audio/` is CC0. The sample character in `data/` is by Elecbyte under a non-commercial license (see its [readme](data/kfm/readme.txt)).
