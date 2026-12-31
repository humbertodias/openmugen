# Contributing

Pull requests are welcome!  
If you find a bug or have a feature suggestion, feel free to [open an issue](https://github.com/humbertodias/openmugen/issues).

To build the engine, see [Building and running](docs/building.md). To run and write tests, see [Testing](docs/testing.md).

## Project layout

| Folder  | Contents |
|---------|----------|
| `src/formats`  | File formats: SFF, PNG, AIR, SND, music, and the INI reader (`text.hpp`) |
| `src/game`     | The fight: characters, fighters, match, CNS expressions and commands, stages |
| `src/ui`       | Screens: title, menus, select, VS, rounds, screenpack, storyboards, drawing a match |
| `src/platform` | SDL: window and video, audio, input, the app loop and `main` |
| `data`  | Common states, commands, interface, stage, sounds and the sample character (Kung Fu Man, by Elecbyte, see its [readme](data/kfm/readme.txt)) |
| `audio` | Source audio clips, see the [credits](audio/CREDITS.md) |
| `fonts` | Source fonts, see the [credits](fonts/CREDITS.md) |
| `tools` | Builds the graphics and sound files (needs Python, FFmpeg and ImageMagick) |
| `tests` | Automated tests |

## Formatting

Code follows `.clang-format`, checked in CI with clang-format 23.1.8. Other versions may format some lines differently. To format before a pull request:

```bash
pip install clang-format==23.1.8   # or brew install clang-format, if it is that version
git ls-files 'src/*.cpp' 'src/*.hpp' 'tests/*.cpp' 'tests/*.hpp' | grep -v '^src/formats/decoders.cpp$' | xargs clang-format -i
```

Warnings fail the CI build (`-DCMAKE_COMPILE_WARNING_AS_ERROR=ON`); local builds only show them.
