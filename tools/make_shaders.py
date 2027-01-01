#!/usr/bin/env python3
# SPDX-License-Identifier: MIT

import pathlib
import struct
import subprocess
import tempfile

SHADERS = pathlib.Path(__file__).resolve().parent.parent / "src" / "platform" / "shaders"


# The shaders for SDL_GPU: SPIR-V for Vulkan (glslc, from shaderc) and MSL for Metal (spirv-cross, from that SPIR-V),
# each written as a header. The MSL entry point is main0, as spirv-cross names it; SDL_GPU wants a vertex shader's
# uniform buffers at [[buffer(0)]] on, which is what spirv-cross gives them (see SDL_CreateGPUShader).


def words(source):
    with tempfile.NamedTemporaryFile() as out:
        subprocess.run(["glslc", "-O", str(source), "-o", out.name], check=True)
        data = pathlib.Path(out.name).read_bytes()
    return struct.unpack(f"<{len(data) // 4}I", data)


def array(name, values):
    lines = [" ".join(f"0x{v:08x}," for v in values[i:i + 8]) for i in range(0, len(values), 8)]
    return f"inline constexpr uint32_t {name}[] = {{\n    " + "\n    ".join(lines) + "\n};\n"


def msl(source):
    with tempfile.NamedTemporaryFile() as spirv, tempfile.NamedTemporaryFile() as out:
        subprocess.run(["glslc", "-O", str(source), "-o", spirv.name], check=True)
        subprocess.run(["spirv-cross", "--msl", "--msl-version", "20100", spirv.name, "--output", out.name], check=True)
        return pathlib.Path(out.name).read_text()


def text(name, value):
    return f'inline constexpr char {name}[] = R"msl(\n{value})msl";\n'


# Each shader pair, name.vert and name.frag, as name_spv.hpp and name_msl.hpp.
for name in ("particle", "model"):
    vertex, fragment = SHADERS / f"{name}.vert", SHADERS / f"{name}.frag"
    header = "// SPDX-License-Identifier: MIT\n\n#pragma once\n\n#include <cstdint>\n\nnamespace om {\n\n"
    header += array(f"{name}Vertex", words(vertex)) + "\n"
    header += array(f"{name}Fragment", words(fragment)) + "\n}\n"
    (SHADERS / f"{name}_spv.hpp").write_text(header)

    header = f"// SPDX-License-Identifier: MIT\n// Made by tools/make_shaders.py from {name}.vert and {name}.frag.\n\n"
    header += "#pragma once\n\nnamespace om {\n\n"
    header += text(f"{name}VertexMsl", msl(vertex)) + "\n"
    header += text(f"{name}FragmentMsl", msl(fragment)) + "\n}\n"
    (SHADERS / f"{name}_msl.hpp").write_text(header)

    # As the format check wants them.
    subprocess.run(["clang-format", "-i", str(SHADERS / f"{name}_spv.hpp"), str(SHADERS / f"{name}_msl.hpp")], check=True)
