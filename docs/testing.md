# Testing

```bash
cmake -S . -B build && cmake --build build
ctest --test-dir build --output-on-failure                     # everything
build/om_fighter_tests tests/fighters/kfm.test                 # one fighter file
build/om_fighter_tests --record tests/fighters/kfm.test        # writes kfm.test.recorded
```

Run them from the repository root: the files load characters from `data`.

- [Unit tests](#unit-tests)
- [Fighter tests](#fighter-tests)

## Unit tests

[`tests/tests.cpp`](../tests/tests.cpp): expressions, commands, file loading and a few match situations (`om_tests`).

## Fighter tests

Scripted move tests, one file per character in [`tests/fighters/`](../tests/fighters/), each one a ctest (`fighter_<name>`). Every case resets the match, lets both fighters stand for 20 ticks, feeds player 1 its input and checks what happened. Player 2 stands still unless the case gives it an input.

```ini
[setup]
p1 = kfm                 ; data/<name>/<name>.def, or a path to a .def
p2 = kfm                 ; opponent

[case light punch]
input = 2 x3, 2+x        ; one entry per tick, see below
input2 = 4 x30           ; optional: player 2's input, same format
distance = 40            ; px between the fighters (default 40)
power = 3000             ; player 1's power at the start
life = 100               ; player 1's life at the start
ticks = 120              ; length of the case (default 120)
trace = 1                ; print both fighters every tick
expect.state = 400       ; states player 1 must reach (space separated); expect.nostate: must not
expect.damage = 23       ; damage to player 2: n or a..b
expect.dx = -4..4        ; how far player 1 moved forward, px
expect.top = 0..4        ; player 1's highest point above the ground, px
expect.len = 25..33      ; tick player 1 was last back to standing (state 0)
expect.end = 0           ; player 1's state at the end
```

**Input.** Entries are separated by commas, one per tick. Directions are numpad digits relative to the way the fighter faces (`6` forward, `4` back, `2` down, `8` up, `3` down-forward, `5` neutral) or the M.U.G.E.N letters `U` `D` `F` `B` (`DF`, `UB`…). Buttons are `a` `b` `c` `x` `y` `z` `s`. `+` combines them (`2+x`) and ` xN` holds an entry for N ticks (`6 x14`).

**Recording.** `--record` writes `<file>.recorded`: the same file with the `expect.*` lines of every case replaced by the measured values (`expect.nostate` lines stay as they are) (states from 100 up, exact damage and end state, dx, top and len within 4). Check the values before copying it over the original: a recording captures whatever the engine does, bugs included.

**Determinism.** Each case seeds the random generator with the same value, so cases give the same result whatever their order.

**New files** need CMake to run again (`cmake -S . -B build`) before ctest picks them up.
