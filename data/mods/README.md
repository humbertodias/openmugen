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

- `hit` has `x`, `y`, `damage`, `guarded` and `player` (the attacker, 1 or 2).
- `particles` takes `x`, `y`, `count`, `speed`, `gravity`, `size`, `life`, `red`, `green` and `blue`.
- A mod gets Lua's base, math, string and table libraries only.

To draw with Vulkan, build with `-DOM_GPU=ON` too and set Options → Experimental → Renderer to GPU.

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
