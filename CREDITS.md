# Credits

## Project

| Who | When | Role |
|---|---|---|
| Sahin Vardar | 2004 | Created OpenMugen ([SourceForge](http://openmugen.sourceforge.net/)), released under GPL v2 or later |
| [Humberto Dias](https://github.com/humbertodias/openmugen) | 2025 | Revived the project with SDL2 and CMake |
| [TheVixcho](https://github.com/TheVixcho/openmugen) | 2026 | Wrote the C++20 engine |

The C++20 engine was written from scratch and does not include the code of the earlier engine.

## History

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

## Third-party content

| Content | Authors | License |
|---|---|---|
| Kung Fu Man, in `data/chars/kfm` | Elecbyte | Creative Commons Noncommercial, see its [readme](data/chars/kfm/readme.txt) |
| Audio clips | Kenney, independent.nu | CC0, see [audio credits](audio/CREDITS.md) |
| Music, in `data/sound` | tomcat, wipics and CaliDerium on OpenGameArt | CC0, see [music credits](data/sound/CREDITS.md) |
| Fonts | Press Start 2P, Anton and Kaushan Script authors | SIL OFL 1.1, see [font credits](fonts/CREDITS.md) |
| SDL3 | SDL authors | zlib |
| Lua, optional (`-DOM_LUA=ON`) | Copyright © 1994–2025 Lua.org, PUC-Rio | [MIT](https://www.lua.org/license.html) |
| cgltf, optional (`-DOM_GPU=ON`) | Copyright © 2018–2021 Johannes Kuhlmann | [MIT](https://github.com/jkuhlmann/cgltf/blob/v1.15/LICENSE) |
| Naming of the [Lua states](docs/lua.md), after Sourcy | [Mike](https://github.com/mikedottech/sourcy) | MIT, no code included |
| dr_mp3 and stb_vorbis, in `libmugen/third_party` | David Reid (after minimp3 by lieff), Sean Barrett | Public domain, MIT-0 or MIT, see [third-party code](libmugen/third_party/README.md) |

M.U.G.E.N is a creation of Elecbyte. This project is not affiliated with Elecbyte.
