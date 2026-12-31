# OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
# C++20 engine, 2026, by TheVixcho.
# SPDX-License-Identifier: MIT

import math
import random
import struct
import subprocess
from pathlib import Path

DATA = Path(__file__).resolve().parent.parent / "data"
AUDIO = DATA.parent / "audio"
FONTS = DATA.parent / "fonts"

NAMED = [
    (38, 30, 54), (58, 46, 78), (120, 74, 44), (146, 94, 56), (168, 112, 68), (84, 50, 34),
    (226, 214, 188), (200, 186, 160), (150, 40, 40), (110, 28, 32), (240, 196, 90), (60, 40, 32),
    (236, 236, 236), (16, 16, 24), (130, 20, 20), (196, 36, 36), (255, 236, 120), (250, 190, 30),
    (20, 30, 70), (80, 170, 255), (40, 100, 220), (255, 90, 90), (255, 150, 40), (10, 14, 48),
    (22, 34, 100), (44, 66, 160),
]


NARROW = {
    "A": "010 101 111 101 101", "B": "110 101 110 101 110", "C": "011 100 100 100 011",
    "D": "110 101 101 101 110", "E": "111 100 110 100 111", "F": "111 100 110 100 100",
    "G": "011 100 101 101 011", "H": "101 101 111 101 101", "I": "1 1 1 1 1",
    "J": "001 001 001 101 010", "K": "101 101 110 101 101", "L": "100 100 100 100 111",
    "M": "10001 11011 10101 10001 10001", "N": "110 101 101 101 101",
    "O": "010 101 101 101 010", "P": "110 101 110 100 100", "Q": "010 101 101 110 011",
    "R": "110 101 110 101 101", "S": "011 100 010 001 110", "T": "111 010 010 010 010",
    "U": "101 101 101 101 111", "V": "101 101 101 101 010", "W": "10001 10001 10101 11011 10001",
    "X": "101 101 010 101 101", "Y": "101 101 010 010 010", "Z": "111 001 010 100 111",
    "0": "111 101 101 101 111", "1": "010 110 010 010 111", "2": "110 001 010 100 111",
    "3": "110 001 010 001 110", "4": "101 101 111 001 001", "5": "111 100 110 001 110",
    "6": "011 100 111 101 111", "7": "111 001 010 010 010", "8": "111 101 111 101 111",
    "9": "111 101 111 001 110", ".": "0 0 0 0 1", "!": "1 1 1 0 1", "-": "000 000 111 000 000",
    "'": "1 1 0 0 0", ":": "0 1 0 1 0", "?": "110 001 010 000 010",
}

CLOCK = {
    "0": "0111110 1111111 1100011 1100011 1100011 1100011 1100011 1100011 1100011 1111111 0111110",
    "1": "0011000 0111000 1111000 0011000 0011000 0011000 0011000 0011000 0011000 1111110 1111110",
    "2": "0111110 1111111 1100011 0000011 0000111 0001110 0011100 0111000 1110000 1111111 1111111",
    "3": "0111110 1111111 1100011 0000011 0011110 0011110 0000011 0000011 1100011 1111111 0111110",
    "4": "0001110 0011110 0011110 0110110 0110110 1100110 1100110 1111111 1111111 0000110 0000110",
    "5": "1111111 1111111 1100000 1100000 1111110 1111111 0000011 0000011 1100011 1111111 0111110",
    "6": "0111110 1111111 1100000 1100000 1111110 1111111 1100011 1100011 1100011 1111111 0111110",
    "7": "1111111 1111111 0000011 0000110 0000110 0001100 0001100 0011000 0011000 0011000 0011000",
    "8": "0111110 1111111 1100011 1100011 0111110 0111110 1100011 1100011 1100011 1111111 0111110",
    "9": "0111110 1111111 1100011 1100011 1100011 1111111 0111111 0000011 0000011 1111111 0111110",
    "-": "0000000 0000000 0000000 0000000 0111110 0111110 0000000 0000000 0000000 0000000 0000000",
}

COUNT = {
    "0": "011110 110011 110011 110011 110011 011110", "1": "001100 011100 001100 001100 001100 011110",
    "2": "111110 000011 000110 011100 110000 111111", "3": "111110 000011 001110 000011 000011 111110",
}

GREY, SHADE, BORDER, LOWER = 251, 98, 97, 99

FIRE, SILVER, ACTIVE, WATER, SPARK, CYAN, CRIMSON = 130, 146, 162, 180, 200, 216, 232
PRINTABLE = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.!-:'?,()/"
PIXEL, HEAVY, SCRIPT = "PressStart2P-Regular.ttf", "Anton-Regular.ttf", "KaushanScript-Regular.ttf"


def gradient(stops, count):
    out = []
    for i in range(count):
        position = i / (count - 1) * (len(stops) - 1)
        low = min(int(position), len(stops) - 2)
        part = position - low
        out.append(tuple(round(a + (b - a) * part) for a, b in zip(stops[low], stops[low + 1])))
    return out


def render(font, text, size, spacing=0):
    raw = subprocess.check_output(["magick", "-background", "black", "-fill", "white", "+antialias",
                                   "-font", str(FONTS / font), "-pointsize", str(size), "-kerning", str(spacing),
                                   "label:" + text.replace("%", "%%"), "-depth", "8", "pgm:-"])
    _, width, height, _, pixels = raw.split(maxsplit=4)
    width, height = int(width), int(height)
    pixels = pixels[-width * height:]
    return [[pixels[y * width + x] > 110 for x in range(width)] for y in range(height)]


def bounds(mask):
    rows = [y for y, row in enumerate(mask) if any(row)]
    columns = [x for x in range(len(mask[0])) if any(row[x] for row in mask)]
    return columns[0], rows[0], columns[-1] + 1, rows[-1] + 1


def paint(mask, ramp, edge=0, shadow=0, outline=None, tall=None):
    height, width = len(mask), len(mask[0])
    tall = tall or height
    image = canvas(width + edge * 2 + shadow, height + edge * 2 + shadow)
    lit = [(x, y) for y in range(height) for x in range(width) if mask[y][x]]
    if shadow:
        for x, y in lit:
            rect(image, x + edge + shadow, y + edge + shadow, 1, 1, BLACK)
    if edge:
        for x, y in lit:
            rect(image, x, y, edge * 2 + 1, edge * 2 + 1, outline or BLACK)
    for x, y in lit:
        rect(image, x + edge, y + edge, 1, 1, ramp + min(15, y * 16 // tall))
    return image


def bitmap_font(glyphs, space, spacing=0):
    height = glyphs[0][1][1]
    width = sum(image[0] for _, image in glyphs) + space
    sheet = canvas(width, height)
    lines = ["[Def]", "Size = %d, %d" % (space, height), "Spacing = %d, 0" % spacing, "Offset = 0, 0",
             "Type = variable", "[Map]"]
    at = 0
    for character, image in glyphs:
        for row in range(height):
            sheet[2][row * width + at:row * width + at + image[0]] = image[2][row * image[0]:(row + 1) * image[0]]
        lines.append("%s %d %d" % (character, at, image[0]))
        at += image[0]
    lines.append("0x20 %d %d" % (at, space))
    picture = pcx(width, height, bytes(sheet[2]))
    text = "\r\n".join(lines).encode()
    head = bytearray(64)
    head[0:12] = b"ElecbyteFnt\0"
    struct.pack_into("<IIIII", head, 12, 0x01000100, 64, len(picture), 64 + len(picture), len(text))
    return bytes(head) + picture + text


def typeface(font, size, characters, space, ramp, edge=0, shadow=0):
    masks = [(c, render(font, c, size)) for c in characters]
    rows = [y for _, mask in masks for y, row in enumerate(mask) if any(row)]
    top, bottom = min(rows), max(rows) + 1
    glyphs = []
    for character, mask in masks:
        left, _, right, _ = bounds(mask)
        trimmed = [row[left:right] for row in mask[top:bottom]]
        glyphs.append((character, paint(trimmed, ramp, edge, shadow)))
    return bitmap_font(glyphs, space)


def small():
    glyphs = []
    for character, shape in NARROW.items():
        rows = shape.split()
        image = canvas(len(rows[0]) + 1, len(rows) + 1)
        for offset, shade in ((1, True), (0, False)):
            for y, row in enumerate(rows):
                for x, bit in enumerate(row):
                    if bit == "1":
                        rect(image, x + offset, y + offset, 1, 1, SHADE if shade else GREY + y)
        glyphs.append((character, image))
    return bitmap_font(glyphs, 4)


def digits(shapes, shades):
    glyphs = []
    for character, shape in shapes.items():
        rows = shape.split()
        image = canvas(len(rows[0]) + 2, len(rows) + 2)
        lit = [(x, y) for y, row in enumerate(rows) for x, bit in enumerate(row) if bit == "1"]
        for x, y in lit:
            rect(image, x, y, 3, 3, SHADE)
        for x, y in lit:
            rect(image, x + 1, y + 1, 1, 1, GREY + shades[y])
        glyphs.append((character, image))
    return bitmap_font(glyphs, 4)


def fonts():
    (DATA / "name.fnt").write_bytes(small())
    (DATA / "time.fnt").write_bytes(digits(CLOCK, (0, 0, 0, 1, 2, 3, 2, 1, 0, 1, 2)))
    (DATA / "count.fnt").write_bytes(digits(COUNT, (0, 0, 1, 1, 2, 3)))
    for name, ramp in (("menu", SILVER), ("active", ACTIVE), ("cyan", CYAN), ("red", CRIMSON)):
        (DATA / (name + ".fnt")).write_bytes(typeface(PIXEL, 8, PRINTABLE, 6, ramp, shadow=1))


def lettering(font, text, tall, ramp, edge, outline=None, spacing=0):
    left, top, right, bottom = bounds(render(font, text, 100, spacing))
    size = 100 * tall / (bottom - top)
    mask = render(font, text, round(size), spacing)
    left, top, right, bottom = bounds(mask)
    return paint([row[left:right] for row in mask[top:bottom]], ramp, edge, 1, outline)


def palette(extra=()):
    colors = [(0, 0, 0)] * 256
    for i in range(64):
        colors[1 + i] = (40 + i * 3, 30 + i * 2, 70 + i)
    for i, c in enumerate(NAMED):
        colors[100 + i] = c
    for start, stops in (
        (FIRE, ((255, 255, 210), (255, 236, 40), (255, 150, 0), (200, 40, 0))),
        (SILVER, ((255, 255, 255), (225, 232, 245), (150, 160, 190), (210, 215, 235))),
        (ACTIVE, ((255, 255, 230), (255, 240, 80), (220, 170, 0), (255, 225, 90))),
        (WATER, ((24, 52, 140), (50, 96, 190), (98, 150, 214), (170, 214, 240))),
        (SPARK, ((255, 255, 255), (255, 250, 150), (255, 180, 20), (220, 70, 0))),
        (CYAN, ((220, 255, 255), (60, 235, 235), (0, 180, 190), (0, 130, 150))),
        (CRIMSON, ((255, 190, 180), (240, 50, 40), (190, 10, 10), (130, 0, 0))),
    ):
        colors[start:start + 16] = gradient(stops, 16)
    colors[248:251] = [(68, 68, 28), (93, 93, 48), (188, 190, 128)]
    life = [(234, 218, 117), (238, 202, 93), (242, 186, 76), (246, 170, 52), (255, 137, 12), (255, 125, 0)]
    colors[65:81] = gradient(life, 16)
    colors[81:97] = [tuple(round(v * 0.9) for v in c) for c in colors[65:81]]
    colors[97:100] = [(68, 68, 68), (72, 72, 72), (85, 85, 85)]
    colors[251:256] = [(v, v, v) for v in (248, 224, 200, 176, 152)]
    colors[1:1 + len(extra)] = extra
    return colors


WHITE, BLACK, DARKRED, RED, YELLOW, GOLD, NAVY, SKY, BLUE, PINK, ORANGE, DEEP, MIDBLUE, LIGHTBLUE = range(112, 126)


def pcx(width, height, pixels, extra=()):
    stride = width + (width & 1)
    header = bytearray(128)
    struct.pack_into("<BBBBHHHH", header, 0, 10, 5, 1, 8, 0, 0, width - 1, height - 1)
    header[65] = 1
    struct.pack_into("<HH", header, 66, stride, 1)
    body = bytearray()
    for y in range(height):
        row = pixels[y * width:(y + 1) * width] + bytes(stride - width)
        x = 0
        while x < stride:
            run = 1
            while x + run < stride and run < 63 and row[x + run] == row[x]:
                run += 1
            if run > 1 or row[x] >= 0xC0:
                body.append(0xC0 | run)
            body.append(row[x])
            x += run
    tail = bytearray([12])
    for c in palette(extra):
        tail.extend(c)
    return bytes(header) + bytes(body) + bytes(tail)


def sff(sprites, extra=()):
    head = bytearray(512)
    head[0:12] = b"ElecbyteSpr\0"
    head[12:16] = bytes([0, 1, 0, 1])
    struct.pack_into("<IIIIB", head, 16, 1, len(sprites), 512, 32, 1)
    out = bytearray(head)
    for group, number, axis_x, axis_y, (width, height, image) in sprites:
        data = pcx(width, height, bytes(image), extra)
        following = len(out) + 32 + len(data)
        sub = bytearray(32)
        struct.pack_into("<IIhhHHHB", sub, 0, following, len(data), axis_x, axis_y, group, number, 0, 0)
        out += sub + data
    return bytes(out)


def snd(waves):
    head = bytearray(512)
    head[0:12] = b"ElecbyteSnd\0"
    head[12:16] = bytes([0, 1, 0, 1])
    struct.pack_into("<II", head, 16, len(waves), 512)
    out = bytearray(head)
    for group, number, samples in waves:
        rate = 22050
        body = b"".join(struct.pack("<h", int(max(-1, min(1, s)) * 30000)) for s in samples)
        wave = b"RIFF" + struct.pack("<I", 36 + len(body)) + b"WAVEfmt "
        wave += struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16)
        wave += b"data" + struct.pack("<I", len(body)) + body
        following = len(out) + 16 + len(wave)
        out += struct.pack("<IIII", following, len(wave), group, number) + wave
    return bytes(out)


def clip(name, pitch=1.0, gain=1.0):
    source = next(AUDIO.glob(name + ".*"))
    chain = "aresample=22050,asetrate=%d,aresample=22050,volume=%f" % (int(22050 * pitch), gain)
    raw = subprocess.check_output(["ffmpeg", "-v", "error", "-i", str(source), "-ac", "1", "-ar", "22050",
                                   "-af", chain, "-f", "s16le", "-"])
    return [value / 30000 for (value,) in struct.iter_unpack("<h", raw)]


def mix(*tracks):
    total = max(len(t) for t in tracks)
    return [sum(t[i] for t in tracks if i < len(t)) for i in range(total)]


def silence(seconds):
    return [0.0] * int(22050 * seconds)


def canvas(width, height, color=0):
    return width, height, bytearray([color]) * (width * height)


def rect(image, x, y, w, h, color):
    width, height, data = image
    for row in range(max(y, 0), min(y + h, height)):
        for column in range(max(x, 0), min(x + w, width)):
            data[row * width + column] = color


def frame(image, x, y, w, h, color):
    rect(image, x, y, w, 1, color)
    rect(image, x, y + h - 1, w, 1, color)
    rect(image, x, y, 1, h, color)
    rect(image, x + w - 1, y, 1, h, color)


def bar(width, height, top, bottom):
    image = canvas(width, height, bottom)
    rect(image, 0, 0, width, height // 2, top)
    return image


OLIVE = gradient(((45, 46, 22), (68, 68, 28), (93, 93, 48), (101, 101, 60), (141, 141, 93), (182, 182, 129),
                  (226, 226, 170)), 16)


def sheen(x, peaks, base):
    return base + round(max(max(0, 1 - abs(x - at) / reach) * rise for at, reach, rise in peaks))


def lifebar_frame():
    image = canvas(142, 21)
    for y in range(21):
        left, right = (max(0, 10 - y), min(142, 66 + y * 2)) if y < 10 else (0, 142)
        for x in range(left, right):
            tone = 1 + sheen(x, ((34, 34, 10), (104, 30, 2)), 2)
            if y == 0 or (y == 10 and x >= 66 + y * 2):
                tone = sheen(x, ((34, 40, 8), (110, 40, 6)), 6)
            elif y == 19:
                tone = sheen(x, ((30, 30, 7), (100, 34, 8)), 6)
            elif y == 20:
                tone = 2
            if x in (left, right - 1) or (x == left + 1 and y > 2):
                tone = 1
            rect(image, x, y, 1, 1, 1 + min(15, tone))
    rect(image, 10, 12, 130, 8, 0)
    return image


def power_frame():
    image = canvas(115, 7)
    lit = lambda x: 1 + min(15, sheen(x, ((12, 34, 9), (52, 26, 5), (92, 24, 8)), 5))
    for x in range(115):
        rect(image, x, 0, 1, 1, lit(x))
    for start, end, top in ((7, 40, 5), (40, 77, 4), (77, 113, 3)):
        for x in range(start, end):
            rect(image, x, top, 1, 1, lit(x))
            rect(image, x, top + 1, 1, 1, 3)
    for x, top in ((40, 4), (77, 3)):
        rect(image, x, top + 1, 1, 1, lit(x))
    rect(image, 6, 1, 1, 5, 3)
    rect(image, 7, 1, 1, 4, 5)
    rect(image, 113, 1, 1, 3, 5)
    rect(image, 114, 1, 1, 2, 3)
    rect(image, 113, 3, 1, 1, 3)
    return image


def fight_pack():
    life_back = canvas(130, 8)
    frame(life_back, 0, 0, 130, 8, 97)
    life = canvas(128, 6)
    for x in range(128):
        step = max(0, round((x - 58) * 15 / 69))
        rect(life, x, 0, 1, 6, 65 + step)
        rect(life, x, 0, 1, 1, 81 + step)
        rect(life, x, 5, 1, 1, 81 + step)
    face_back = canvas(26, 26, 249)
    frame(face_back, 0, 0, 26, 26, 248)
    sprites = [
        (10, 0, 138, 13, lifebar_frame()),
        (11, 0, 128, 1, life_back),
        (12, 0, 127, 0, bar(128, 6, RED, RED)),
        (13, 0, 127, 0, life),
        (41, 0, 112, 0, power_frame()),
        (43, 0, 105, -1, bar(106, 2, 17, 18)),
    ]
    mirrored = [(50, 0, 0, 0, face_back)]
    knockout = lettering(HEAVY, "K.O.", 44, FIRE, 2, DARKRED, 3)
    start = lettering(HEAVY, "FIGHT!", 34, FIRE, 2, DARKRED, 3)
    words = [(80, 0, start[0] // 2, start[1] // 2, start), (200, 0, knockout[0] // 2, knockout[1] // 2, knockout)]
    (DATA / "fight.sff").write_bytes(sff(sprites + mirrored + words, OLIVE + [(113, 145, 190), (125, 170, 222)]))

    sounds = [(0, n, clip("round_%d" % min(n, 5))) for n in range(1, 10)]
    sounds += [
        (1, 0, clip("fight")),
        (2, 0, mix(clip("hit_huge", 0.6, 1.4), silence(0.12) + clip("hit_heavy", 0.45))),
        (2, 1, mix(clip("hit_huge", 0.55, 1.4), silence(0.3) + clip("hit_huge", 0.45, 1.2))),
        (2, 2, clip("time")),
        (21, 0, clip("power")),
    ]
    (DATA / "fight.snd").write_bytes(snd(sounds))


def boxed(size, fill, edge, thickness=1):
    image = canvas(size, size, fill)
    for i in range(thickness):
        frame(image, i, i, size - i * 2, size - i * 2, edge)
    return image


def system_pack():
    title = lettering(SCRIPT, "OpenMugen", 58, CYAN, 1, MIDBLUE)
    versus = lettering(SCRIPT, "VS", 34, SILVER, 1)
    sprites = [
        (0, 0, title[0] // 2, 0, title),
        (100, 0, 0, 0, water()),
        (200, 0, versus[0] // 2, versus[1] // 2, versus),
        (100, 1, 0, 0, canvas(64, 80, DEEP)),
        (150, 0, 0, 0, boxed(27, NAVY, LIGHTBLUE)),
        (160, 0, 0, 0, boxed(27, 0, SKY, 2)),
        (161, 0, 0, 0, boxed(27, 0, WHITE, 2)),
        (170, 0, 0, 0, boxed(27, 0, PINK, 2)),
        (171, 0, 0, 0, boxed(27, 0, ORANGE, 2)),
    ]
    (DATA / "system.sff").write_bytes(sff(sprites))
    (DATA / "system.snd").write_bytes(snd([(100, 0, clip("cursor")), (100, 1, clip("done")),
                                           (100, 2, clip("cancel"))]))


def water(width=256, height=256):
    image = canvas(width, height)
    tau = 2 * math.pi
    for y in range(height):
        for x in range(width):
            u, v = x / width * tau, y / height * tau
            value = (math.sin(9 * v + 2.2 * math.sin(2 * u + v)) * 0.45
                     + math.sin(3 * u + 17 * v + 1.5 * math.sin(3 * v)) * 0.3
                     + math.sin(2 * u - 3 * v + 2 * math.sin(u + 2 * v)) * 0.55)
            image[2][y * width + x] = WATER + min(15, max(0, int((value + 1.3) / 2.6 * 16)))
    return image


def spark(radius, rays, seed, core):
    size = radius * 2 + 1
    image = canvas(size, size)
    rng = random.Random(seed)
    reach = [rng.uniform(0.45, 1.0) for _ in range(rays)]
    for y in range(size):
        for x in range(size):
            dx, dy = x - radius, y - radius
            distance = math.hypot(dx, dy) / radius
            turn = (math.atan2(dy, dx) / (2 * math.pi) + 0.5) * rays
            spike = reach[int(turn) % rays] * (1 - abs(turn % 1 - 0.5) * 1.5)
            limit = max(core, spike)
            if distance < limit:
                image[2][y * size + x] = SPARK + min(15, int(distance / limit * 16))
    return image


def effects_pack():
    sprites, actions = [], []
    for number, radius, rays, core in ((0, 14, 9, 0.25), (1, 20, 11, 0.3), (2, 28, 13, 0.3), (3, 34, 15, 0.35),
                                       (40, 16, 6, 0.45)):
        actions.append("[Begin Action %d]" % number)
        for step, scale in enumerate((0.55, 1.0, 0.85, 0.6)):
            image = spark(max(3, int(radius * scale)), rays, number * 7 + step, core)
            sprites.append((number + 100, step, image[0] // 2, image[1] // 2, image))
            actions.append("%d,%d, 0,0, %d, , A" % (number + 100, step, 2 if step < 3 else 3))
        actions.append("")
    (DATA / "fightfx.sff").write_bytes(sff(sprites))
    (DATA / "fightfx.air").write_text("\n".join(actions))
    common = [(5, 0, clip("hit_light")), (5, 1, clip("hit_medium")), (5, 2, clip("hit_hard")),
              (5, 3, clip("hit_heavy")), (5, 4, clip("hit_huge")), (6, 0, clip("guard", 1.5, 0.8)),
              (7, 0, clip("fall", 0.7)), (7, 1, clip("fall", 0.5, 1.3))]
    (DATA / "common.snd").write_bytes(snd(common))


def sky():
    # 60 rows above the old top, so zooming out never shows past it.
    image = canvas(64, 260)
    for y in range(260):
        rect(image, 0, y, 64, 1, 1 + min(63, max(0, y - 60) * 64 // 200))
    return image


def mountains():
    image = canvas(320, 90)
    rng = random.Random(7)
    level = 45
    for x in range(320):
        level = max(12, min(70, level + rng.choice((-2, -1, 0, 1, 2))))
        if x > 280:
            level += (45 - level) // max(1, 320 - x)
        rect(image, x, level, 1, 90 - level, 101)
        rect(image, x, level + 24, 1, 66 - level, 100)
    return image


def wall():
    image = canvas(160, 110)
    rect(image, 0, 0, 160, 10, 111)
    rect(image, 0, 10, 160, 4, 108)
    rect(image, 8, 14, 144, 80, 106)
    for x in range(8, 152, 24):
        rect(image, x, 14, 2, 80, 107)
    for y in (40, 68):
        rect(image, 8, y, 144, 2, 107)
    rect(image, 0, 10, 8, 100, 108)
    rect(image, 2, 10, 2, 100, 109)
    rect(image, 152, 10, 8, 100, 108)
    rect(image, 0, 94, 160, 16, 105)
    rect(image, 0, 94, 160, 2, 110)
    return image


def floor():
    # Planks running away from the viewer, drawn as a parallax layer: narrow at the back, wide at the front.
    # 80 rows, so zooming out never shows past the bottom.
    image = canvas(64, 80, 103)
    rng = random.Random(11)
    for plank, shade in enumerate((102, 103, 104, 103)):
        x = plank * 16
        rect(image, x, 0, 16, 80, shade)
        rect(image, x, 0, 1, 80, 105)
        y = rng.randrange(4, 24)
        while y < 80:
            rect(image, x, y, 16, 1, 105)
            y += rng.randrange(22, 34)
    rect(image, 0, 0, 64, 2, 105)
    return image


def stage():
    target = DATA / "stages"
    target.mkdir(parents=True, exist_ok=True)
    sprites = [(0, 0, 0, 0, sky()), (0, 1, 160, 90, mountains()), (0, 2, 80, 110, wall()), (0, 3, 0, 0, floor())]
    (target / "dojo.sff").write_bytes(sff(sprites))


if __name__ == "__main__":
    fonts()
    fight_pack()
    system_pack()
    effects_pack()
    stage()
