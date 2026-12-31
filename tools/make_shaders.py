#!/usr/bin/env python3
# SPDX-License-Identifier: MIT

import pathlib
import struct
import subprocess
import tempfile

SHADERS = pathlib.Path(__file__).resolve().parent.parent / "src" / "platform" / "shaders"


def words(source):
    with tempfile.NamedTemporaryFile() as out:
        subprocess.run(["glslc", "-O", str(source), "-o", out.name], check=True)
        data = pathlib.Path(out.name).read_bytes()
    return struct.unpack(f"<{len(data) // 4}I", data)


def array(name, values):
    lines = [" ".join(f"0x{v:08x}," for v in values[i:i + 8]) for i in range(0, len(values), 8)]
    return f"inline constexpr uint32_t {name}[] = {{\n    " + "\n    ".join(lines) + "\n};\n"


header = "// SPDX-License-Identifier: MIT\n\n#pragma once\n\n#include <cstdint>\n\nnamespace om {\n\n"
header += array("particleVertex", words(SHADERS / "particle.vert")) + "\n"
header += array("particleFragment", words(SHADERS / "particle.frag")) + "\n}\n"
(SHADERS / "particle_spv.hpp").write_text(header)
