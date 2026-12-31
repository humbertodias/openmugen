# Mods

A mod today is a Lua script added to a character. The game does not load this folder by itself: it holds
examples to copy.

## Using a mod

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
