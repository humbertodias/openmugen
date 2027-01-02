[![CI](https://github.com/humbertodias/openmugen/actions/workflows/ci.yml/badge.svg)](https://github.com/humbertodias/openmugen/actions/workflows/ci.yml)
[![web](https://github.com/humbertodias/openmugen/actions/workflows/web.yml/badge.svg)](https://github.com/humbertodias/openmugen/actions/workflows/web.yml)
[![Ask DeepWiki](https://img.shields.io/badge/Ask-DeepWiki-blue?logo=bookstack)](https://deepwiki.com/humbertodias/openmugen)
![GitHub all releases](https://img.shields.io/github/downloads/humbertodias/openmugen/total)
[![Discord](https://img.shields.io/badge/Discord-join-5865F2?logo=discord&logoColor=white)](https://discord.gg/tBuKzrvBux)


# 🥋 OpenMugen

**OpenMugen** is a free and open-source 2D fighting game engine inspired by the classic **M.U.G.E.N**, built with **SDL3**.  
Its main goal is to offer a **simple**, **extensible**, and **cross-platform** foundation for creating customizable fighting games.

Engine recomp written from scratch in **C++20**, that reads M.U.G.E.N file formats.

## 🎮 Play

- **In the browser:** https://humbertodias.github.io/openmugen/game/, and the character editor at https://humbertodias.github.io/openmugen/editor/
- **Code documentation:** https://humbertodias.github.io/openmugen/docs/
- **On your computer:** install the latest release, with the game, the character editor and the data folder:

```bash
# Linux and macOS
curl -fsSL https://raw.githubusercontent.com/humbertodias/openmugen/main/scripts/install.sh | bash
```

```powershell
# Windows (PowerShell)
irm https://raw.githubusercontent.com/humbertodias/openmugen/main/scripts/install.ps1 | iex
```

It installs in `~/openmugen` (`%USERPROFILE%\openmugen` on Windows) and puts `openmugen` on your `PATH`. Run it again to update: your `openmugen.cfg` and the characters and stages you added to `data` stay. `OPENMUGEN_HOME`, `OPENMUGEN_VERSION` and `OPENMUGEN_EDITOR=0` change where, which release, and leave the editor out; see the [scripts](scripts/).

Or download the packages from [Releases](https://github.com/humbertodias/openmugen/releases) and put them together: the game (`openmugen-<version>-<system>-<arch>`), the data folder next to it (`openmugen-data-<version>.zip`, the same for every system), and the editor in an `editor` folder next to it (`openmugen-editor-<version>-<system>-<arch>`). Or build it:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/openmugen
```

For RetroArch, download the [libretro package for your system](docs/building.md#libretro) and the data archive, then load `data/system.def`.

No M.U.G.E.N installation or files are needed: the interface, fonts, stage and sounds come with the engine.

Player 1 moves with `W` `A` `S` `D`, punches with `U` `I` `O`, kicks with `J` `K` `L` and confirms with `Enter`. See all the [controls](docs/playing.md).

## 🧩 Mods in Lua

A character can gain moves from a Lua script, in builds with `-DOM_LUA=ON`:

1. Write `moves.lua` next to the character's `.def`, and add `lua = moves.lua` under `[Files]`.
2. Turn on Options → Experimental → Activate Lua.

```lua
commands = { { name = "hop", command = "x+y", time = 1 } }

function state_m2(self)
    if self:command("hop") and self:ctrl() == 1 then
        self:velSet{ x = 8 }
    end
end
```

See [Lua states](docs/lua.md) for everything a script can do and [data/mods](data/mods/README.md) for an example to copy.

## 📚 Documentation

| Page | Contents |
|------|----------|
| [Code documentation](https://humbertodias.github.io/openmugen/docs/) | libmugen, the game and the editor, with Doxygen: classes, files and sources, and these pages |
| [Building and running](docs/building.md) | Requirements, desktop and web builds, command line options, loading your own M.U.G.E.N folder |
| [Playing](docs/playing.md) | Controls, debug keys and game modes |
| [Status and roadmap](docs/status.md) | What works, what is missing and what comes next |
| [Character editor](docs/editor.md) | Building and using `openmugen-editor`, which edits characters' animations |
| [Lua states](docs/lua.md) | Writing a character's states in Lua (optional) |
| [Testing](docs/testing.md) | Unit tests and the scripted move tests for each fighter |
| [Architecture](docs/architecture.md) | Libraries and folders, one frame, one match tick, where each file is read |
| [Contributing](CONTRIBUTING.md) | How to help and the project layout |
| [Credits](CREDITS.md) | Contributors, project history and third-party content |
| [Changelog](CHANGELOG.md) | Changes by year |

## 💬 Community

Join the [OpenMugen Discord](https://discord.gg/tBuKzrvBux) to ask questions, share characters and stages, and follow development. Bugs and feature requests go in the [issues](https://github.com/humbertodias/openmugen/issues).

## 📄 License

OpenMugen is licensed under the [MIT License](LICENSE).

M.U.G.E.N is a creation of Elecbyte. This project is not affiliated with Elecbyte. The audio in `audio/` is CC0. The sample character in `data/` is by Elecbyte under a non-commercial license (see its [readme](data/chars/kfm/readme.txt)).
