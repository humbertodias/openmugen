# Mods

There are two kinds. A **game mod** is a folder here with a `mod.lua`: the game loads it in every fight. A
**character script** is added to one character.

## Game mods

Put the mod's folder here, build with `-DOM_LUA=ON` and turn on Options → Experimental → Activate Lua.

```lua
-- data/mods/my_mod/mod.lua
function on_hit(hit)
    particles{ x = hit.x, y = hit.y, count = 20 }
end
```

A mod defines the events it wants, as global functions:

| Event | When |
|-------|------|
| `on_match_start()` | A fight begins |
| `on_tick(tick)` | Each tick of the fight, counted from 0 |
| `on_hit(hit)` | A hit lands: `hit` has `x`, `y`, `damage`, `guarded` and `player` (the attacker, 1 or 2) |
| `on_round_end(winner)` | A round's winner is known: 1 or 2, 0 for a draw |
| `on_draw()` | Each frame of a fight, to draw over it (see below) |

In any of them:

- `fight()` gives the fight as it is now: `round` (from 1), `timer` (ticks left, 60 a second; -1 without a time limit), `winner` (-1 while the round goes on, then as `on_round_end` says it) and `players`, each with `name`, `side` (1 or 2), `life`, `lifemax`, `power`, `x`, `y`, `state` and `facing` (1 right, -1 left). It reads the fight, it doesn't change it.
- `particles` takes `x`, `y`, `count`, `speed`, `gravity`, `size`, `life`, `red`, `green` and `blue`.

```lua
function on_round_end(winner)
    local f = fight()
    if winner > 0 then
        local p = f.players[winner]
        particles{ x = p.x, y = p.y - 60, count = 80, red = 255, green = 220, blue = 80 }
    end
end
```

In `on_draw`, a mod draws over the fight and its lifebars, in the screen's coordinates (320 by 240, from the top left), as a lifebar script does ([Lua](../../docs/lua.md)). Each frame starts from nothing; mods draw in their folders' order, and in each boxes first, then 3D models, then sprites, then text:

- `text{ text, x, y, align, font, r, g, b }`: `align` is 0 centred, 1 left or -1 right; `font` is a number from the `[Files]` of `fight.def`, the engine's own font when it names none.
- `box{ x, y, w, h, r, g, b, a }`: a filled rectangle.
- `sprite{ group, number, x, y, flip, file }`: from `sprites.sff` in the mod's folder, or the lifebars' SFF with `file = "fight"`, or the stage's with `file = "stage"`. A mod without `sprites.sff` draws no sprite of its own.

- `draw_model{ file, x, y, scale, yaw, pitch, roll }`: a 3D model of the mod's folder, glTF 2.0 (`.glb`, or `.gltf` with its files). Its origin goes at `x`, `y`; `scale` is pixels to its unit (1 unless given); it is turned by `yaw` around its up axis, then `pitch` (its top toward the viewer), then `roll`, in degrees. Only the GPU renderer draws models: with the classic one, the game says so once and leaves them out. A file outside the mod's folder is an error.

At most 256 of each in a frame, and 32 models, all mods together. `fight()` and `particles` work in `on_draw` too.

A model is read once, the first time it is drawn. Of glTF, the meshes of its scene are drawn as its nodes place them, with each material's base color, its PNG texture and alpha mode, and `KHR_materials_unlit`; one light from above, left and in front shades the others. Animations, skins, morph targets and the other material maps are left out, and a file that requires another extension (such as Draco compression) isn't drawn. The models of a frame are drawn together, with depth, over the fight: a nearer part hides a farther one, of any model; parts with alpha blending are drawn in the file's order, unsorted.

```lua
local frame = 0
function on_draw()
    frame = frame + 1
    draw_model{ file = "models/cube.glb", x = 160, y = 110, scale = 28, yaw = frame * 3, pitch = 25 }
end
```

```lua
function on_draw()
    local p = fight().players[1]
    box{ x = 20, y = 210, w = 280, h = 8, r = 30, g = 30, b = 30 }
    box{ x = 20, y = 210, w = math.floor(280 * p.life / p.lifemax), h = 8, b = 255, g = 200 }
    text{ text = "Round " .. fight().round, x = 160, y = 60, r = 255, g = 220 }
end
```

In any event, a mod plays sounds, changes the music and plays cinematics:

- `sound{ group, number, volume, pan, channel, file }`: a sound of `sounds.snd` in the mod's folder, or of the lifebars' SND with `file = "fight"`. `volume` is 0 to 2 (1 as recorded), `pan` -1 left to 1 right, and a sound on a `channel` (0 to 64) stops the mod's last one there. At most 32 in a frame, all mods together.
- `music{ file, loop, volume }`: plays a file of the mod's folder (`music/theme.ogg`; WAV, MP3 or Ogg Vorbis) instead of the stage's music, until `music{}` gives that back or the fight ends. `loop` is true unless given. A file outside the mod's folder, above it with `..` or by an absolute path, is an error.

- `cinematic{ file }`: plays a storyboard of the mod's folder (a MUGEN storyboard DEF, as a character's intro) with the fight paused; the fight goes on where it was once it is over or skipped. It starts after the event, the last one asked if several; not from `on_draw`. A file outside the mod's folder is an error.

```lua
function on_round_end(winner)
    sound{ group = 1, number = 0 }
    if winner > 0 then music{ file = "win.ogg", loop = false } end
end
```

- A mod gets Lua's base, math, string and table libraries only.

To draw on the GPU (Metal on macOS, Direct3D 12 on Windows, Vulkan elsewhere), and to draw 3D models, build with `-DOM_GPU=ON` too and set Options → Experimental → Renderer to GPU.

### Mod details

A `mod.def` next to `mod.lua` fills the card shown in Options → Mods. Every line is optional.

```ini
[Info]
name = "My mod"
version = "1.0"
author = "Your name"
description = "What it does."
requires = other_mod, gpu
notes = "Anything else players should know."
```

- `requires` lists other mod folders, or `gpu` for the GPU renderer. A mod missing one shows **Blocked** and is not loaded.
- Options → Mods turns each mod on or off. A change applies from the next fight.
- Write the text without accents: the menu font has ñ, but no accented vowels.

## Character scripts

1. Use a build with Lua: `cmake -S . -B build -DOM_LUA=ON`, then `cmake --build build`.
2. Copy the mod's `.lua` files next to the character's `.def`.
3. Name the script in the DEF:

   ```ini
   [Files]
   lua = moves.lua
   ```

4. In the game, turn on Options → Experimental → Activate Lua.

A character takes one `lua` file; it can load others from its folder with `require "name"`.

## Examples

| Folder | What it does |
|--------|--------------|
| `warp` | A dash with a trail on `x+y`, through the opponent, for Kung Fu Man |

To write your own, see [Lua states](https://github.com/humbertodias/openmugen/blob/main/docs/lua.md).
