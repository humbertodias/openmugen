# Building and running

- [Desktop](#desktop)
- [Libretro](#libretro)
- [Web](#web)
- [Code documentation](#code-documentation)

## Desktop

### Requirements

CMake, a C++20 compiler and SDL 3.2 or later. Without SDL3 on the system, CMake downloads SDL 3.4.22 the first time and builds it into the game.

| System | Install |
| --- | --- |
| Ubuntu/Debian | `tools/linux_deps.sh`: the compiler, CMake and the headers SDL is built with, for its X11, Wayland, sound and gamepad support. Ubuntu 24.04 has no SDL3 package; from 25.04, `libsdl3-dev` also works |
| macOS | `brew install cmake sdl3` |
| Windows (MSYS2 UCRT64) | `pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-sdl3` |

### Build Instructions

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

### Run

The engine looks for its `data` folder in the current directory first, then next to the executable, so it also starts when installed or by double-clicking it:

```bash
./build/openmugen
```

The release packages need nothing installed: SDL is built into the game, and so is the C++ runtime (libstdc++ and libgcc, and on Windows winpthread). On Linux it uses the system's glibc, X11 or Wayland and sound libraries: the Linux packages are built on Ubuntu 24.04, and run on systems with its glibc (2.39) or newer.

### Packages

A release has three kinds of package, which `scripts/install.sh` and `scripts/install.ps1` download and put together (the game, its `data` folder next to it, and the editor in `editor/`):

| Package | What it holds |
|---|---|
| `openmugen-<version>-<system>-<arch>` | The game, `LICENSE`, `README.md` and `CREDITS.md` |
| `openmugen-data-<version>.zip` | The `data` folder, the same for every system |
| `openmugen-editor-<version>-<system>-<arch>` | The character editor and the Qt it uses (see [Character editor](editor.md#packages)) |

The game's packages are portable builds packaged by CPack. To make one, as the release and CI do:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DOM_PORTABLE=ON -DOM_PACKAGE_VERSION=v1.2.0
cmake --build build
cmake -DBUILD=build -P tools/package.cmake
```

`-DOM_PORTABLE=ON` builds SDL from source into the game even when the system has SDL3, and links the C++ runtime statically: on Windows all of MinGW's, on Linux libstdc++ and libgcc (glibc stays shared). On Linux it also fails to configure when SDL would be built without its X11, Wayland, sound or gamepad backends; without it, that is a warning.

`tools/package.cmake` makes `build/package/openmugen-<version>-<system>-<arch>.tar.gz` (`.zip` on Windows), unpacks it apart, checks that the game links only to the system's own libraries and that the package has no `data` folder, and starts it from the package's folder with the repository's `data` next to it, with only Windows' own folders in `PATH` on Windows.

The data folder's package needs no build:

```bash
cmake -DVERSION=v1.2.0 -DOUTPUT=build/package -P tools/package_data.cmake
```

It makes `build/package/openmugen-data-<version>.zip`, with `data`, `LICENSE` and `CREDITS.md` in a folder of that name, and checks that it has what the game starts with.

CI runs `scripts/install.sh` on Ubuntu and `scripts/install.ps1` in Windows PowerShell 5.1 against its own packages, served as a release: it installs, starts the game from another folder, and installs again over a character and a `openmugen.cfg` of the player's, which must stay.

Characters with [states written in Lua](lua.md) need `-DOM_LUA=ON` in the first `cmake` command. It is off by default.

`-DOM_GPU=ON` adds the optional renderer on SDL_GPU (Options → Experimental → Renderer → GPU), with Metal on macOS, Direct3D 12 on Windows and Vulkan elsewhere (SDL's order: the `SDL_GPU_DRIVER` environment variable, `vulkan`, `direct3d12` or `metal`, asks for another); the particles are drawn there, and the mods' 3D models, read with [cgltf](https://github.com/jkuhlmann/cgltf) (MIT, fetched by CMake).

Its shaders are GLSL in [`src/platform/shaders`](../src/platform/shaders). `tools/make_shaders.py` compiles them to SPIR-V (`glslc`, from shaderc), translates that to MSL and to HLSL (`spirv-cross`), and compiles the HLSL to DXIL with Microsoft's [`dxc`](https://github.com/microsoft/DirectXShaderCompiler), as headers that are committed: run it after changing a shader. dxc is built for Windows and Linux only; on macOS (`brew install shaderc spirv-cross`), its Linux release runs in an x86_64 container, with the `DXC` variable saying how (`{dir}` is the folder of the files it compiles):

```bash
# the Linux release of dxc, unpacked in ~/dxc
DXC="docker run --rm --platform linux/amd64 -v $HOME/dxc:/dxc:ro -v {dir}:/work -w /work ubuntu:24.04 /dxc/bin/dxc" \
  python3 tools/make_shaders.py
```

`--headless` uses SDL's dummy video driver, which has no GPU: `SDL_VIDEO_DRIVER` set to the system's (`cocoa` on macOS, `windows` on Windows) keeps the window hidden with a GPU to draw on. [`tests/gpu_check.py`](../tests/gpu_check.py) checks the renderer that way: a mod draws a model, which must be on the screenshot. CI runs it on Windows, with Direct3D 12 on Windows' software adapter; it passes on Metal too.

No M.U.G.E.N installation or files are needed: the interface, fonts, stage and sounds come with the engine.

To add your own content, copy each character to `data/chars/<name>/<name>.def` and each stage's files to `data/stages`, next to the game. They appear the next time it starts, with no file to edit.

If you have your own M.U.G.E.N folder you can also load its content with `--mugen /path/to/mugen`, the `MUGEN_DIR` environment variable or a `mugen = /path/to/mugen` line in `openmugen.cfg`.

To see what your characters use that the engine doesn't run yet, check them without opening the game:

```bash
./build/openmugen --mugen /path/to/mugen --check all
```

```
kfm (/path/to/mugen/chars/kfm/kfm.def): ok
fighter (/path/to/mugen/chars/fighter/fighter.def): 2 problems
  /path/to/mugen/chars/fighter/fighter.cns:412:8: warning: unknown controller 'attackdist'
  /path/to/mugen/chars/fighter/fighter.cmd:880:12: warning: unknown trigger 'gametime'
```

Each character gets a line: `ok`, how many problems it has, or why it didn't load. Each problem follows as `file:line:column: severity: message`, as compilers write them, so editors and terminals can jump to it. The problems are state controllers and triggers the engine doesn't run, expressions it can't read (errors), controllers without a type, which it skips, controllers without a parameter M.U.G.E.N's state controller reference lists as required, and commands whose keys it can't read, which never fire. In the AIR file: lines the engine skips (an element with fewer than five values, a box before any `Clsn` line), actions without elements or whose number an earlier action has, and elements showing a sprite the SFF doesn't have. In the DEF: palettes, `stcommon` and storyboards it names that aren't there, which the game goes on without. It exits with 1 when any character isn't `ok`. A trigger used only in a controller's parameters shows when it runs, in the debug panel (`F`), not here.

To see what a character does tick by tick, `--inspect log.txt` writes every tick of each fight, for each player (not helpers): its state after the tick, where it came from and its time in it, then each controller that ran, in the order the game ran them, with the `trigger` group that held and its statedef (-3, -2, -1 or its own), and each `var`, `fvar` or `sysvar` the tick changed:

```
tick 0 P1 Kung Fu Man: state 200 (from 0) time 1
  kfm.cns:410:8: varset (trigger2, statedef 200)
  var(3) 0 -> 5
```

Controllers run by a Lua state aren't listed; the variables they change are. It comes from libmugen's `Match::inspector` ([`inspect.hpp`](../libmugen/game/include/mugen/game/inspect.hpp)), which a tool can set too.

The Options screen saves difficulty, time, rounds, volume, roster size and keyboard keys to the `[Options]` and `[Keys]` sections of the same `openmugen.cfg`, next to the executable, when you leave it. Keys use SDL key names, such as `p1.a = "Space"`. The web build doesn't keep them between visits.

| Option | Description |
|--------|-------------|
| `--p1 kfm --p2 kfm --stage dojo` | Go straight to a fight |
| `--fullscreen` | Start in fullscreen |
| `--test tests/fighters/kfm.test` | Watch a fighter test file on screen, add `--fast` to run it unthrottled (see [Testing](testing.md)) |
| `--seed 42` | Repeat the same random choices (CPU, `random` trigger, stage) on every run |
| `--check kfm` | Report what a character uses that the engine doesn't run, without opening the game; a name, a `.def` path or `all`, and more than one `--check` |
| `--inspect log.txt` | Write what each fighter does every tick of each fight: its state, the controllers that ran and the variables that changed (see below) |
| `--version` | Print the version and quit |

### libmugen as a CMake package

libmugen, the engine without SDL ([`libmugen/CMakeLists.txt`](../libmugen/CMakeLists.txt)), can be used by a project outside this repository. `-DOM_INSTALL_LIBMUGEN=ON` in the first `cmake` command makes `cmake --install` install it too: its static libraries, its headers and a CMake package, with the game:

```bash
cmake -S . -B build -DOM_INSTALL_LIBMUGEN=ON
cmake --build build -j
cmake --install build --prefix ~/libmugen
```

The project then finds it with `-DCMAKE_PREFIX_PATH=~/libmugen`:

```cmake
find_package(mugen 0.1 REQUIRED)
target_link_libraries(my_tool PRIVATE mugen::mugen)  # or one layer: mugen::formats, mugen::game...
```

[`tests/package`](../tests/package) is such a project, which CI builds against the installed package. The package is version 0.1.0, and a 0.x version only matches its own minor version: the layers' interfaces may still change. It needs C++20. With `-DOM_LUA=ON`, the package has Lua states too, and the Lua built from source (`om_lua`) goes with it; a system Lua stays where it is, linked by its path.

### Version

The game and the editor show their version: `--version`, a corner of OpenMugen's own title screen (not a MUGEN screenpack's), the editor's Help > About, and the first line of `--check`'s report and of an error, for bug reports. [`tools/version.cmake`](../tools/version.cmake) writes it at every build:

- `OM_PACKAGE_VERSION` when it is a tag (`v1.2.0`), as the release's builds have;
- otherwise what `git describe --tags --always --dirty` gives: the last tag, the commits since it and the commit (`v1.0.4-27-g221c602`), only the commit where the clone has no tags (as CI's do), and `-dirty` with changes not committed;
- otherwise, outside a git clone, `OM_PACKAGE_VERSION` (`dev`).

The web page's footer has the version deployed: the tag, or the commit when the workflow is run by hand.

The character editor is built with `-DOM_EDITOR=ON` and needs Qt 6, see [Character editor](editor.md).

## Libretro

From [Releases](https://github.com/humbertodias/openmugen/releases), download the core for your system and the matching `openmugen-data-<tag>.zip`. Extract both archives. The core package includes the library, RetroArch metadata and notices.

| System | Core package |
|---|---|
| Linux x86_64 | `openmugen-<tag>-linux-x86_64-libretro.tar.gz` |
| Linux ARM64 | `openmugen-<tag>-linux-arm64-libretro.tar.gz` |
| Windows x86_64 | `openmugen-<tag>-windows-x86_64-libretro.zip` |
| macOS ARM64 | `openmugen-<tag>-macos-arm64-libretro.tar.gz` |

To build from source, use the desktop dependencies. The release builds also set `-DOM_PORTABLE=ON -DOM_LUA=ON` to link SDL3 and Lua into the core. The `package_libretro` target writes the archive under `build-retro/libretro/`.

```sh
cmake -S . -B build-retro -DOM_LIBRETRO=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-retro --target om_libretro_test package_libretro
ctest --test-dir build-retro -R libretro --output-on-failure
retroarch -L build-retro/openmugen_libretro.dylib data/system.def
```

Use `openmugen_libretro.so` on Linux or `openmugen_libretro.dll` on Windows. For menu use, copy the library to RetroArch's cores directory and `openmugen_libretro.info` to its core info directory. A build linked to a shared SDL3 needs that library at runtime.

Open the unpacked **system.def** with its surrounding files intact. With the bundled data, characters and stages come from `data/chars` and `data/stages`. A `data/select.def` selects the M.U.G.E.N installation layout with the game root one level above `data`. Options go to `openmugen.cfg` in the frontend save directory when provided.

Both RetroPads use the D-pad or left stick to move, Y/X/L for punches, B/A/R for kicks, Start to confirm and Select to go back. The core uses software rendering at 60 Hz and stereo audio at 44100 Hz. Keyboard editing, launching the external editor, save states and cheats are unavailable.

## Web

The engine also runs in the browser through [Emscripten](https://emscripten.org), with its SDL3 port. The `data` folder is bundled into `index.data`, and touch screens get on-screen controls for player 1.

```bash
source /path/to/emsdk/emsdk_env.sh
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
python3 -m http.server -d build-web
```

Then open http://localhost:8000. The page must be served over HTTP: opening `index.html` as a file does not work.

The character editor has a web build of its own, with Qt for WebAssembly and another Emscripten version: see [building it](editor.md#in-the-browser) and [running it locally](editor.md#running-it-locally).

The `web` workflow builds the web version, and the [character editor's](editor.md#in-the-browser), on every push and pull request, and publishes both to GitHub Pages for `v*` tags or when run by hand: a front page (`web/home.html`) at the site's root, the game in `game/`, the editor in `editor/` and the [code documentation](#code-documentation) in `docs/`.

## Code documentation

The [`Doxyfile`](../Doxyfile) makes the code documentation with [Doxygen](https://www.doxygen.nl): libmugen, the game and the editor, with these guides and the README as its front page. The class and include graphs need Graphviz's `dot`.

```bash
# brew install doxygen graphviz, or apt install doxygen graphviz
doxygen
open build/docs/html/index.html
```

`OM_VERSION=v1.2.0 doxygen` puts a version under the title. Warnings go to `build/docs/warnings.log`. The `web` workflow builds it on every push and pull request and publishes it with the game, in `docs/`: https://humbertodias.github.io/openmugen/docs/.
