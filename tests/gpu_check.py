#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
#
# Checks the GPU renderer (-DOM_GPU=ON, with Lua) on a machine that can draw: a mod draws a red unlit cube at the
# middle of the screen with draw_model{}, in a headless fight, and the screenshot must show it there.
#
#   tests/gpu_check.py <openmugen> [driver]
#
# driver, if given, is the SDL_GPU backend the game must say it draws with: vulkan, direct3d12 or metal. The game's
# data is copied from data/ next to this folder; only the Python standard library is needed. --headless uses SDL's
# dummy video driver, which has no GPU: set SDL_VIDEO_DRIVER to the system's (cocoa, windows, x11, wayland).

import json
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent


def cube():
    """A GLB: a cube of side 2 around its origin, red and unlit (its color as given, whatever the light)."""
    corners = [(x, y, z) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
    faces = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    indices = [i for a, b, c, d in faces for i in (a, b, c, a, c, d)]
    data = b"".join(struct.pack("<3f", *c) for c in corners) + struct.pack(f"<{len(indices)}H", *indices)
    data += b"\0" * (-len(data) % 4)
    gltf = {
        "asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "extensionsUsed": ["KHR_materials_unlit"],
        "materials": [{"pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 1]},
                       "extensions": {"KHR_materials_unlit": {}}}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "indices": 1, "material": 0}]}],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": 8, "type": "VEC3", "min": [-1] * 3, "max": [1] * 3},
            {"bufferView": 1, "componentType": 5123, "count": len(indices), "type": "SCALAR"},
        ],
        "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 96},
                        {"buffer": 0, "byteOffset": 96, "byteLength": len(indices) * 2}],
        "buffers": [{"byteLength": len(data)}],
    }
    text = json.dumps(gltf).encode()
    text += b" " * (-len(text) % 4)
    body = struct.pack("<I", len(text)) + b"JSON" + text + struct.pack("<I", len(data)) + b"BIN\0" + data
    return b"glTF" + struct.pack("<II", 2, 12 + len(body)) + body


def pixel(path, x, y):
    """The red, green and blue at x, y (from the top left) of a BMP of 24 or 32 bits a pixel, as --screenshot saves."""
    data = pathlib.Path(path).read_bytes()
    assert data[:2] == b"BM", "not a BMP"
    start, = struct.unpack("<I", data[10:14])
    width, height, _, bits, compression = struct.unpack("<iiHHI", data[18:34])
    assert bits in (24, 32) and compression in (0, 3), "a BMP this doesn't read"
    size = bits // 8
    stride = (width * size + 3) // 4 * 4
    row = height - 1 - y if height > 0 else y  # rows are stored bottom up unless the height is negative
    at = start + row * stride + x * size
    blue, green, red = data[at], data[at + 1], data[at + 2]
    return red, green, blue


def size(path):
    width, height = struct.unpack("<ii", pathlib.Path(path).read_bytes()[18:26])
    return width, abs(height)


def main():
    game = pathlib.Path(sys.argv[1]).resolve()
    driver = sys.argv[2] if len(sys.argv) > 2 else None
    with tempfile.TemporaryDirectory() as folder:
        folder = pathlib.Path(folder)
        shutil.copytree(ROOT / "data", folder / "data")
        mod = folder / "data" / "mods" / "gpucheck"
        mod.mkdir(parents=True)
        (mod / "cube.glb").write_bytes(cube())
        (mod / "mod.lua").write_text(
            'function on_draw() draw_model{ file = "cube.glb", x = 160, y = 120, scale = 30, yaw = 30, pitch = 20 } end\n')
        (folder / "openmugen.cfg").write_text("[Options]\nlua = 1\ngpu = 1\n")
        shot = folder / "shot.bmp"
        run = subprocess.run([str(game), "--headless", "--p1", "kfm", "--p2", "kfm", "--seed", "1", "--frames", "30",
                              "--screenshot", str(shot)], cwd=folder, capture_output=True, text=True, timeout=300)
        said = [line for line in run.stderr.splitlines() if line.startswith(("gpu:", "draw_model:"))]
        print("\n".join(said))
        if run.returncode != 0:
            sys.exit(f"the game failed ({run.returncode}):\n{run.stderr}")
        drawing = [line for line in said if line.startswith("gpu: drawing with ")]
        if not drawing:
            sys.exit("the GPU renderer didn't start")
        if driver and drawing[0] != f"gpu: drawing with {driver}":
            sys.exit(f"expected to draw with {driver}")
        if any(line.startswith("draw_model:") or "no 3D models" in line for line in said):
            sys.exit("the model wasn't drawn")
        width, height = size(shot)
        red, green, blue = pixel(shot, width // 2, height // 2)
        print(f"middle of the screen: {red}, {green}, {blue}")
        if not (red > 200 and green < 60 and blue < 60):
            sys.exit("the cube isn't at the middle of the screen")
    print("ok")


main()
