# Building and running

- [Desktop](#desktop)
- [Web](#web)

## Desktop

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

The Windows and macOS packages bring the SDL libraries with them. The Linux packages use the system's SDL2: install it with `sudo apt install libsdl2-2.0-0` or your distribution's package.

Characters with [states written in Lua](lua.md) also need Lua 5.3 or later and `-DOM_LUA=ON` in the first `cmake` command. It is off by default.

No M.U.G.E.N installation or files are needed: the interface, fonts, stage and sounds come with the engine.

If you have your own M.U.G.E.N folder you can also load its content with `--mugen /path/to/mugen`, the `MUGEN_DIR` environment variable or a `mugen = /path/to/mugen` line in `openmugen.cfg`.

To see what your characters use that the engine doesn't run yet, check them without opening the game:

```bash
./build/openmugen --mugen /path/to/mugen --check all
```

```
kfm (/path/to/mugen/chars/kfm/kfm.def): ok
fighter (/path/to/mugen/chars/fighter/fighter.def): 2 problems
  controller attackdist
  trigger gametime
```

Each line is a character: `ok`, the state controllers and triggers it uses that the engine doesn't run, or why it didn't load. It exits with 1 when any isn't `ok`. A trigger used only in a controller's parameters shows when it runs, in the debug panel (`F`), not here.

The Options screen saves difficulty, time, rounds, volume, roster size and keyboard keys to the `[Options]` and `[Keys]` sections of the same `openmugen.cfg`, next to the executable, when you leave it. Keys use SDL key names, such as `p1.a = "Space"`. The web build doesn't keep them between visits.

| Option | Description |
|--------|-------------|
| `--p1 kfm --p2 kfm --stage dojo` | Go straight to a fight |
| `--fullscreen` | Start in fullscreen |
| `--test tests/fighters/kfm.test` | Watch a fighter test file on screen, add `--fast` to run it unthrottled (see [Testing](testing.md)) |
| `--seed 42` | Repeat the same random choices (CPU, `random` trigger, stage) on every run |
| `--check kfm` | Report what a character uses that the engine doesn't run, without opening the game; a name, a `.def` path or `all`, and more than one `--check` |

## Web

The engine also runs in the browser through [Emscripten](https://emscripten.org). The `data` folder is bundled into `index.data`, and touch screens get on-screen controls for player 1.

```bash
source /path/to/emsdk/emsdk_env.sh
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
python3 -m http.server -d build-web
```

Then open http://localhost:8000. The page must be served over HTTP: opening `index.html` as a file does not work.

The `web` workflow builds the web version on every push and pull request, and publishes it to GitHub Pages for `v*` tags or when run by hand.
