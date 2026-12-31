# Character editor

`openmugen-editor` edits a character's animations (its AIR file) and shows them as the game plays them, blending each frame (translucent, additive or subtractive) with the game's own arithmetic. It is built on [libmugen](architecture.md): the AIR file is kept as written (`AirDocument`), so saving changes only what was edited, and the actions are read by the same code as the game's.

- [Building](#building)
- [Using it](#using-it)
- [What it doesn't do yet](#what-it-doesnt-do-yet)

## Building

It needs Qt 6.5 or later (Widgets), and is left out of the game's build unless asked for. Qt comes from:

| System | Packages |
|---|---|
| macOS | `brew install qt` |
| Ubuntu 26.04 | `sudo apt-get install qt6-base-dev qt6-qpa-plugins`, after `tools/linux_deps.sh` |
| Windows (MSYS2 UCRT64) | `pacman -S mingw-w64-ucrt-x86_64-qt6-base`, with the game's MSYS2 packages |

Then:

```bash
cmake -S . -B build -DOM_EDITOR=ON
cmake --build build --target openmugen-editor
./build/editor/openmugen-editor data/kfm/kfm.def
```

The `editor` ctest opens a copy of Kung Fu Man without a display (`QT_QPA_PLATFORM=offscreen`), edits it through the window, undoes, redoes and saves, and checks the file. CI builds and tests it on macOS with Homebrew's Qt, on Ubuntu with its own (Qt 6.10 on Ubuntu 26.04) and on Windows with MSYS2's (Qt 6.12), and keeps a screenshot of the window drawn there.

## Using it

Open a character's `.def` (`File > Open character`, or on the command line). Its actions are listed on the left with their number of elements; the one chosen plays in the middle, around the character's position (the cross on the ground line), with its collision boxes: body in blue, attack in red, dashed when they are default boxes (`ClsnNDefault`), shared by every element without boxes of its own.

| Control | Does |
|---------|------|
| `Space`, Play/Pause | Play or pause the action |
| `,` `.`, Element buttons | Previous or next element, paused |
| Click a row | Show that element, paused |
| Edit a cell | Change that field of the element: group, number, x, y, time, flip, blending, scale, angle |
| Drag the sprite | Move the element shown (its x and y) |
| Click a box, drag it | Choose a box and move it; drag a corner to resize it |
| Insert element, Remove element | Add a copy of the element shown after it, or remove it with its own boxes |
| Move up, Move down | Swap the element shown with the one before or after it, each with its own boxes. A swap that would change more than their order is refused, with the reason in the status bar: default boxes or a `Loopstart` between them would then apply to other elements |
| Add body box, Add attack box | Add a box to the element shown: to the default boxes when it uses them, so to every element sharing them, otherwise to its own, which it gets if it has none |
| Remove box | Remove the box chosen |
| Own boxes | Copy the default boxes the element shows into a block of its own, written just before it, to edit them for it alone; the game reads the same boxes until one is changed |
| Palette | Show the character in another palette: the DEF's `pal1` to `pal12` ACT files, or those an SFF v2 brings, as the game chooses them |
| Add action, Remove action | Add an action with one element (a number already used is refused), or remove the one shown. A new action goes before the first action in the file with a higher number, above the comments over its header, or at the end when there is none |
| Mouse wheel | Zoom |
| The system's undo and redo keys | Undo, redo (Edit menu) |
| `Ctrl+S` | Save the AIR file |

A value that would break the line, such as one with a comma, is refused and the cell goes back. On macOS, `Ctrl` is `Cmd`.

`--action n`, `--tick t`, `--palette n` and `--screenshot file.png` open an action at a tick in a palette and draw the window to a PNG, then quit, for documentation: `QT_QPA_PLATFORM=offscreen ./build/editor/openmugen-editor data/kfm/kfm.def --action 200 --tick 3 --screenshot shot.png`.

## What it doesn't do yet

- The character's other files: DEF, CNS, CMD, SFF and SND.
- A web build (Qt for WebAssembly).
