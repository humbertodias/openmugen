# Contributing

Pull requests are welcome!  
If you find a bug or have a feature suggestion, feel free to [open an issue](https://github.com/humbertodias/openmugen/issues).  
For questions, or to talk about an idea before writing it, join the [Discord](https://discord.gg/tBuKzrvBux).

To build the engine, see [Building and running](docs/building.md). To run and write tests, see [Testing](docs/testing.md). For how the code fits together, see [Architecture](docs/architecture.md).

## Pull requests

- One feature or fix per pull request, on a branch of its own.
- Update [`CHANGELOG.md`](CHANGELOG.md) and, when what works changes, [`docs/status.md`](docs/status.md) in the same pull request.
- Run `ctest --test-dir build` before pushing. A new controller, trigger or file format gets a unit test area (see [Testing](docs/testing.md)); a new move or behavior of a character, a case in its `tests/fighters/*.test`.
- CI builds and tests on Linux, macOS and Windows, with sanitizers, warnings as errors and a format check, and builds the web version. On Linux it builds with two GCCs: the release's (GCC 13.3 on Ubuntu 24.04) and the newest Ubuntu's newest (GCC 16 on Ubuntu 26.04). It must pass before merging.
- Commit messages: a short summary in the imperative ("Add", "Fix", "Move"), then what changed and why.
- A new source file starts with `// SPDX-License-Identifier: MIT` (`#` in CMake, YAML, shell and Python). Authors and history go in [`CREDITS.md`](CREDITS.md), not in the files.
- The graphics and sounds in `data` that the engine ships (interface, fonts, stage, sparks, common sounds) are made by [`tools/make_assets.py`](tools/make_assets.py): change the script and run it, rather than editing the files.
- Only add content you may share: your own, or under a license that allows it, with its credits in [`CREDITS.md`](CREDITS.md).

## Project layout

| Folder  | Contents |
|---------|----------|
| `libmugen/formats` | File formats: SFF, PNG, AIR, SND, FNT, music cues, and the INI reader (`text.hpp`) |
| `libmugen/music`   | Decoding WAV, MP3 and Ogg music |
| `libmugen/document` | DEF, CNS, CMD and AIR text kept as written, to edit and save |
| `libmugen/game`    | The fight: characters, fighters, match, CNS expressions and commands, stages |
| `libmugen/screens` | Screenpack (`system.def`, `fight.def`), storyboards and `select.def` |
| `libmugen/testing` | The scripted fighter tests (`.test` files) |
| `src/app`      | Screens: title, menus, select, VS, rounds, drawing a match, debug panel, options file |
| `src/platform` | SDL: window and video, audio, input, the app loop and `main` |
| `editor` | The character editor, in Qt 6 (`-DOM_EDITOR=ON`) |
| `data`  | Common states, commands, interface, stage, sounds and the sample character (Kung Fu Man, by Elecbyte, see its [readme](data/chars/kfm/readme.txt)) |
| `audio` | Source audio clips, see the [credits](audio/CREDITS.md) |
| `fonts` | Source fonts, see the [credits](fonts/CREDITS.md) |
| `tools` | Builds the graphics and sound files (needs Python, FFmpeg and ImageMagick) |
| `tests` | Automated tests |

## Formatting

Code follows `.clang-format`, checked in CI with clang-format 23.1.8. Other versions may format some lines differently. To format before a pull request:

```bash
pip install clang-format==23.1.8   # or brew install clang-format, if it is that version
git ls-files 'libmugen/*.cpp' 'libmugen/*.hpp' 'src/*.cpp' 'src/*.hpp' 'tests/*.cpp' 'tests/*.hpp' 'editor/*.cpp' 'editor/*.hpp' \
  | grep -v '^libmugen/music/src/decoders.cpp$' | xargs clang-format -i
```

Warnings fail the CI build (`-DCMAKE_COMPILE_WARNING_AS_ERROR=ON`); local builds only show them.
