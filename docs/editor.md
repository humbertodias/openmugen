# Character editor

`openmugen-editor` edits a character's animations (its AIR file) and shows them as the game plays them. It is built on [libmugen](architecture.md): the AIR file is kept as written (`AirDocument`), so saving changes only what was edited, and the actions are read by the same code as the game's.

- [Building](#building)
- [Using it](#using-it)
- [What it doesn't do yet](#what-it-doesnt-do-yet)

## Building

It needs Qt 6 (Widgets), and is left out of the game's build unless asked for:

```bash
brew install qt                     # macOS; elsewhere, Qt 6 from your system or qt.io
cmake -S . -B build -DOM_EDITOR=ON
cmake --build build --target openmugen-editor
./build/editor/openmugen-editor data/chars/kfm/kfm.def
```

The `editor` ctest opens a copy of Kung Fu Man without a display (`QT_QPA_PLATFORM=offscreen`), edits it through the window, undoes, redoes and saves, and checks the file. CI builds and tests it on macOS with Homebrew's Qt.

## Using it

Open a character's `.def` (`File > Open character`, or on the command line). Its actions are listed on the left with their number of elements; the one chosen plays in the middle, around the character's position (the cross on the ground line), with its collision boxes: body in blue, attack in red.

| Control | Does |
|---------|------|
| `Space`, Play/Pause | Play or pause the action |
| `,` `.`, Element buttons | Previous or next element, paused |
| Click a row | Show that element, paused |
| Edit a cell | Change that field of the element: group, number, x, y, time, flip, blending, scale, angle |
| Drag the sprite | Move the element shown (its x and y) |
| Mouse wheel | Zoom |
| The system's undo and redo keys | Undo, redo (Edit menu) |
| `Ctrl+S` | Save the AIR file |

A value that would break the line, such as one with a comma, is refused and the cell goes back. On macOS, `Ctrl` is `Cmd`.

`--action n`, `--tick t` and `--screenshot file.png` open an action at a tick and draw the window to a PNG, then quit, for documentation: `QT_QPA_PLATFORM=offscreen ./build/editor/openmugen-editor data/chars/kfm/kfm.def --action 200 --tick 3 --screenshot shot.png`.

## What it doesn't do yet

- Adding or removing elements, actions and collision boxes from the window: libmugen can (`addElement`, `removeElement`, `addAction`, `removeAction`), the window doesn't offer it yet.
- Editing boxes by dragging them.
- Other palettes than the character's first one, and subtractive blending in the preview (drawn as normal).
- The character's other files: DEF, CNS, CMD, SFF and SND.
- Linux, Windows and web builds are not tested yet: only macOS with Homebrew's Qt.

## In the game

The title menu's **Editor** lists the roster. Choose a character to change its name, author, description, life, power, attack, defence, width and height (percent), then **Save**. The first save keeps the original `.def` and `.cns` as `.bak`.

**Open full editor** starts `openmugen-editor` on that character, when it was built with `-DOM_EDITOR=ON`.

The language of the menus is in **Options > Language** (English or Spanish).
