# Third-party code

Single-file decoders used for music, kept unchanged.

| File | Version | Source | License |
|---|---|---|---|
| `dr_mp3.h` | 0.7.4 | [mackron/dr_libs](https://github.com/mackron/dr_libs) at `aec2dd20667f54acfdb66031217df6d240f56c52` | Public domain or MIT-0 |
| `stb_vorbis.c` | 1.25 | [nothings/stb](https://github.com/nothings/stb) at `21866938dc8288aec83f31bb02e655a0d3847cd7` | Public domain or MIT |

Both are compiled in `libmugen/formats/src/decoders.cpp`. stb_vorbis is built without Ogg comments (`STB_VORBIS_NO_COMMENTS`): the engine doesn't use them, and a crafted comment length made it take seconds to refuse a file (#62).
