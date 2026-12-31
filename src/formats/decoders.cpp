// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

// The third-party decoders' implementations, built here once, from memory only (see third_party/README.md).

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "../../third_party/dr_mp3.h"

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
// The engine doesn't read Ogg comments, and stb_vorbis reads them up to the length the file claims, byte by
// byte: a few kilobytes claiming 2 GB took seconds to refuse.
#define STB_VORBIS_NO_COMMENTS
#include "../../third_party/stb_vorbis.c"
