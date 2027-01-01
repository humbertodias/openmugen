#!/usr/bin/env python3
# SPDX-License-Identifier: MIT

import os
import pathlib
import shlex
import struct
import subprocess
import tempfile

SHADERS = pathlib.Path(__file__).resolve().parent.parent / "src" / "platform" / "shaders"


# The shaders for SDL_GPU: SPIR-V for Vulkan (glslc, from shaderc), MSL for Metal (spirv-cross, from that SPIR-V) and
# DXIL for Direct3D 12 (spirv-cross to HLSL, then Microsoft's dxc), each written as a header. The MSL entry point is
# main0, as spirv-cross names it; the registers spirv-cross gives the buffers, textures and samplers (the descriptor
# set as the space) are the ones SDL_GPU asks for (see SDL_CreateGPUShader).
#
# dxc is run as the DXC environment variable says, "dxc" unless set; {dir} in it is the folder of the files it
# compiles, which it is run in. Microsoft builds dxc for Windows and Linux only: on macOS, its Linux build runs in
# a container, as docs/building.md shows.
DXC = os.environ.get("DXC", "dxc")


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


def dxil(source, profile):
    with tempfile.TemporaryDirectory() as folder:
        folder = pathlib.Path(folder).resolve()
        subprocess.run(["glslc", "-O", str(source), "-o", str(folder / "shader.spv")], check=True)
        subprocess.run(["spirv-cross", "--hlsl", "--shader-model", "60", str(folder / "shader.spv"), "--output",
                        str(folder / "shader.hlsl")], check=True)
        command = shlex.split(DXC.replace("{dir}", str(folder)))
        subprocess.run(command + ["-T", profile, "-E", "main", "shader.hlsl", "-Fo", "shader.dxil"], cwd=folder,
                       check=True)
        return (folder / "shader.dxil").read_bytes()


def bytes_array(name, data):
    lines = [" ".join(f"0x{b:02x}," for b in data[i:i + 16]) for i in range(0, len(data), 16)]
    return f"inline constexpr unsigned char {name}[] = {{\n    " + "\n    ".join(lines) + "\n};\n"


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

    header = f"// SPDX-License-Identifier: MIT\n// Made by tools/make_shaders.py from {name}.vert and {name}.frag.\n\n"
    header += "#pragma once\n\nnamespace om {\n\n"
    header += bytes_array(f"{name}VertexDxil", dxil(vertex, "vs_6_0")) + "\n"
    header += bytes_array(f"{name}FragmentDxil", dxil(fragment, "ps_6_0")) + "\n}\n"
    (SHADERS / f"{name}_dxil.hpp").write_text(header)

    # As the format check wants them.
    subprocess.run(["clang-format", "-i"] + [str(SHADERS / f"{name}_{kind}.hpp") for kind in ("spv", "msl", "dxil")],
                   check=True)
