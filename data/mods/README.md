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
