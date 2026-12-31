# Lua states

A character can write states in Lua, next to or instead of CNS. It is a first base: states only, not commands, stages or menus.

- [Building with Lua](#building-with-lua)
- [Writing a state](#writing-a-state)
- [Sourcy characters](#sourcy-characters)
- [Limits](#limits)
- [Credits](#credits)

## Building with Lua

Lua is optional and off by default. It needs Lua 5.3 or later.

```bash
cmake -S . -B build -DOM_LUA=ON
cmake --build build
```

Then turn on Options → Experimental → Activate Lua; it is off by default.

## Writing a state

Name the file in the `[Files]` section of the character's DEF:

```ini
lua = moves.lua
```

```lua
-- Only needed for a state that the CNS does not define.
statedef_9500 = { type = "S", physics = "N", ctrl = 0 }

function state_9500(self)
    if self:time() == 0 then
        self:posAdd{ x = 10 }
        self:velSet{ x = "1 + var(1)" }
    end
    if self:command("a") then
        self:changeState{ value = 0, ctrl = 1 }
    end
end

-- States -1, -2 and -3 are state_m1, state_m2 and state_m3.
function state_m2(self)
end
```

- `self:name{ ... }` runs the state controller of that name, with the CNS's parameters. `_` stands for `.`, as in `ground_velocity`. A list is a comma separated value, and a string is read as a CNS expression.
- `self:name(...)` is the trigger of that name: `self:time()`, `self:vel_x()`, `self:var(1)`. `self:command("x")` is `true` or `false`; the other triggers return numbers, so compare them (`0` is true in Lua). `statetype` and `movetype` return a letter.
- The function runs after the state's CNS controllers, and not during a hit pause. Changing state ends it, as in CNS.

## Sourcy characters

[Sourcy](https://github.com/mikedottech/sourcy) translates a character's CNS to Lua. Copy its `.lua` files next to the DEF and name the master:

```ini
[Files]
lua = Name_master.lua
```

- The states in those files replace the CNS's. Keep the CNS and CMD entries: constants and commands are still read from them.
- Its `== 0`, `== 1` and bare `time`, `animTime`, `num...` and `var` tests are rewritten on load to mean what they meant in CNS. Other numbers used as a test are still true when 0.
- `persistent`, `ignorehitpause` and helpers' and targets' controllers are not run yet.

## Limits

- Scripts only get Lua's base, math, string and table libraries, without `load` or `dofile`, and a call that runs too long is stopped.
- Errors don't stop the match: they are counted with the character's unsupported features.
- Fighters using the same character share the script's global variables; keep per fighter values in `var` and `fvar`.
- The web build and the release builds don't include Lua: there the option shows "Not built".

## Credits

Lua is by the Lua team at PUC-Rio, under the MIT license.

The `self:` calls and state function names follow the output of [Sourcy](https://github.com/mikedottech/sourcy), Mike's CNS to Lua and C++ translator (MIT), shared in issue #5. No code of Sourcy is included.
