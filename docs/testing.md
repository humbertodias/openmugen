# Testing

```bash
cmake -S . -B build && cmake --build build
ctest --test-dir build --output-on-failure                     # everything
build/om_tests zoom                                            # one unit test area
build/om_fighter_tests tests/fighters/kfm.test                 # one fighter file
build/om_fighter_tests --record tests/fighters/kfm.test        # writes kfm.test.recorded
./build/openmugen --test tests/fighters/kfm.test               # watch the cases on screen
./build/openmugen --test tests/fighters/kfm.test --fast        # same, as fast as possible
```

Run them from the repository root: the files load characters from `data`.

- [Unit tests](#unit-tests)
- [Fighter tests](#fighter-tests)
- [Fuzzing](#fuzzing)

## Unit tests

Expressions, commands, file loading, controllers and match situations, in `om_tests`. They are grouped in areas, each one a ctest of its own (`engine_<area>`), so a failure names its area and the areas run in parallel with `ctest -j`. `om_tests <area>` runs one area, `om_tests` all of them.

| File | Areas |
|------|-------|
| [`test_core.cpp`](../tests/test_core.cpp) | random, expressions, commands, palfx, screenpack, select, sprite_colors, options, png, hostile_files |
| [`test_kfm.cpp`](../tests/test_kfm.cpp) | kfm_files, kfm_moves, juggle, palm, hd_characters |
| [`test_controllers.cpp`](../tests/test_controllers.cpp) | controllers, controllers_known, triggers_known, explods, helpers, projectiles, targets, ai, simul |
| [`test_stage.cpp`](../tests/test_stage.cpp) | stage_layers, zoom, hd_stages |
| [`test_media.cpp`](../tests/test_media.cpp) | storyboards, music |
| [`test_document.cpp`](../tests/test_document.cpp) | documents: every text file of `data` and `tests` given back byte for byte and read as `parseIni` reads it, and edits; air_documents: every action read as `loadAnimations` reads it, and element, box and action edits; states_documents: every CNS and CMD's statedefs and controllers as `Character::loadStates` reads them, odd files read by the engine itself, and controller and entry edits; commands_documents: every CMD's commands as `loadCommands` reads them, with odd files read by the engine itself, and command and `[Defaults]` edits; constants_documents: every CNS, ST and CMD's constants as `Character::loadStates` keeps them, odd files read by the engine itself, and constants set in place or in new entries and sections |
| [`test_lua.cpp`](../tests/test_lua.cpp) | lua, only built with `-DOM_LUA=ON` |

A new area is a function written with `OM_TEST(name)` (see [`harness.hpp`](../tests/harness.hpp)) and its name added to `OM_TEST_AREAS` in `CMakeLists.txt`; the `engine_areas` test fails when the two disagree. Each area starts from the same random seed, whatever ran before it.

`editor`, with `-DOM_EDITOR=ON`, edits a copy of Kung Fu Man through the editor's window without a display ([`editor_tests.cpp`](../editor/tests/editor_tests.cpp)).

`check_command` runs `openmugen --check` on the characters in [`tests/check/`](../tests/check/) and checks its output and exit status ([`check.cmake`](../tests/check.cmake)), with each problem's file, line and column (`places.def`: indented headers, a tab, comments and a CMD's commands).

## Fighter tests

Scripted move tests, one file per character in [`tests/fighters/`](../tests/fighters/), each one a ctest (`fighter_<name>`). Every case resets the match, lets both fighters stand for 20 ticks, feeds player 1 its input and checks what happened. Player 2 stands still unless the case gives it an input.

```ini
[setup]
p1 = kfm                 ; data/chars/<name>/<name>.def, or a path to a .def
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
expect.p2state = 5000    ; states player 2 must reach; expect.p2nostate: must not
expect.p2top = 8..16     ; player 2's highest point above the ground, px
expect.p2end = 5120      ; player 2's state at the end
```

**Input.** Entries are separated by commas, one per tick. Directions are numpad digits relative to the way the fighter faces (`6` forward, `4` back, `2` down, `8` up, `3` down-forward, `5` neutral) or the M.U.G.E.N letters `U` `D` `F` `B` (`DF`, `UB`…). Buttons are `a` `b` `c` `x` `y` `z` `s`. `+` combines them (`2+x`) and ` xN` holds an entry for N ticks (`6 x14`).

**Recording.** `--record` writes `<file>.recorded`: the same file with the `expect.*` lines of every case replaced by the measured values (`expect.nostate` lines stay as they are) (states from 100 up, exact damage and end state, dx, top and len within 4; the player 2 lines only when player 2 reached a state from 100 up, left the ground or did not end standing). Check the values before copying it over the original: a recording captures whatever the engine does, bugs included.

**Watching.** `openmugen --test` runs the same cases with the same code inside the game, so the results always match `om_fighter_tests`. It shows the case name and tick, then PASS or the failures for a moment, prints the same report and exits with 1 when a case fails. `--fast` drops the 60 Hz pacing and the sounds and quits at the end; without it the summary stays until `Esc`. `F2` restarts the case, `F3` pauses, `F4` advances one tick, `F1` shows the collision boxes and `F` the debug panel. `--stage` picks the backdrop (default `dojo`); it does not change the results.

**Determinism.** Each case seeds the random generator with the same value, so cases give the same result whatever their order.

**New files** need CMake to run again (`cmake -S . -B build`) before ctest picks them up.

## Fuzzing

The readers of files made by others are fuzzed with [libFuzzer](https://llvm.org/docs/LibFuzzer.html), on Linux with clang:

```bash
tools/fuzz.sh                # every target, 60 seconds each
tools/fuzz.sh 300 sff air    # some targets, 5 minutes each
```

The targets are `png`, `music`, `expr` (CNS expressions), `command` (CMD commands), `sff`, `air`, `snd`, `fnt` and `ini` (INI documents, which must give back any input byte for byte; `air` also checks that the AIR document reads what the engine reads), all in [`tests/fuzz/fuzz.cpp`](../tests/fuzz/fuzz.cpp). The engine is built with AddressSanitizer and UndefinedBehaviorSanitizer (`-DOM_FUZZ=ON`), and the seeds are the repository's own files. A refused file is fine; a crash, a sanitizer report, a hang over 10 seconds or more than 2 GB of memory is kept in `build-fuzz/findings/<target>`, and the script exits with 1. Run a kept input again with `build-fuzz/om_fuzz_<target> <file>`.

The `fuzz` workflow runs every target for 2 minutes each Sunday, and on demand; it keeps what it finds as an artifact. A fixed finding gets a check in the `hostile_files` test area.
