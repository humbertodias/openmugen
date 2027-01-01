# Character editor

`openmugen-editor` edits a character's animations (its AIR file) and shows them as the game plays them, blending each frame (translucent, additive or subtractive) with the game's own arithmetic. It is built on [libmugen](architecture.md): the AIR file is kept as written (`AirDocument`), so saving changes only what was edited, and the actions are read by the same code as the game's.

- [Packages](#packages)
- [Building](#building)
- [In the browser](#in-the-browser)
  - [Running it locally](#running-it-locally)
- [Using it](#using-it)
- [What it doesn't do yet](#what-it-doesnt-do-yet)

## Packages

Each [release](https://github.com/humbertodias/openmugen/releases) has the editor's own packages, apart from the game's: `openmugen-editor-<version>-<system>-<arch>`, for Linux (x86_64 and arm64), macOS (arm64) and Windows (x86_64). Each holds the editor with the Qt it uses; its `README.md` says what Linux needs from the system. Characters, Kung Fu Man among them, are in the data package (`openmugen-data-<version>.zip`, in `data/chars`). `scripts/install.sh` and `install.ps1` install it with the game and the data, in the game's folder as `editor`, where the game's **Open full editor** finds it.

To make one, as the release does, from a portable build with the editor (with Qt's own builds on Linux and macOS, see below):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DOM_PORTABLE=ON -DOM_EDITOR=ON -DOM_PACKAGE_VERSION=v1.2.0 \
    -DCMAKE_PREFIX_PATH=/path/to/Qt/6.12.1/macos
cmake --build build -j --target openmugen-editor
cmake -DBUILD=build -P tools/package_editor.cmake
```

In a portable build, `cmake --install build --component editor` puts the editor in one folder with Qt's deploy tools (`macdeployqt`, `windeployqt`, or Qt's own on Linux); the game's package leaves it out. On macOS it is then an app bundle, `openmugen-editor.app`. `tools/package_editor.cmake` archives that folder in `build/package`, unpacks it apart, checks that the editor uses the package's Qt and nothing else from outside the system and that the package has no character, and starts it on the repository's Kung Fu Man, drawing its window to a PNG (without a display, except on macOS).

The `editor-package` workflow makes them for each release, and for pull requests that change the editor. It builds the commit its event is for, never a ref given to it, so a release run by hand has the editor's packages only when run on the tag itself (**Use workflow from**: the tag). On Linux and macOS it uses Qt's own builds of Qt 6.12.1 (from [aqtinstall](https://github.com/miurahr/aqtinstall)), as Ubuntu 24.04's Qt is too old and Homebrew's has no `macdeployqt`; on Windows, MSYS2's. The Linux packages are built on Ubuntu 24.04.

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
./build/editor/openmugen-editor data/chars/kfm/kfm.def
```

The `editor` ctest opens a copy of Kung Fu Man without a display (`QT_QPA_PLATFORM=offscreen`), edits it through the window, undoes, redoes and saves, and checks the file. CI builds and tests it on macOS with Homebrew's Qt, on Ubuntu with its own (Qt 6.10 on Ubuntu 26.04) and on Windows with MSYS2's (Qt 6.12), and keeps a screenshot of the window drawn there.

## In the browser

The same editor builds for the web with Qt for WebAssembly. Each Qt version is built with one Emscripten version, which the editor must use too: Qt 6.12.1 with Emscripten 5.0.5 (see [Qt for WebAssembly](https://doc.qt.io/qt-6/wasm.html)). That isn't the game's web build's (7.0.5): use an emsdk of its own. [`tools/qt_wasm.sh`](../tools/qt_wasm.sh) builds the Qt for WebAssembly it links, from Qt's source; its build tools come from the desktop Qt of the same version (Homebrew's, or [aqtinstall](https://github.com/miurahr/aqtinstall)'s `linux_gcc_64` on Linux):

```bash
git clone --depth 1 https://github.com/emscripten-core/emsdk.git emsdk-editor
emsdk-editor/emsdk install 5.0.5 && emsdk-editor/emsdk activate 5.0.5
source emsdk-editor/emsdk_env.sh
tools/qt_wasm.sh $PWD/qt-wasm /opt/homebrew   # the desktop Qt 6.12.1; a few minutes
sh qt-wasm/bin/qt-cmake -S . -B build-editor-web -DCMAKE_BUILD_TYPE=Release -DOM_EDITOR=ON -DQT_HOST_PATH=/opt/homebrew
cmake --build build-editor-web --target openmugen-editor
```

It builds libmugen and the editor only, not the game. The `editor-web` job of the web workflow builds it, with the Qt kept in its cache, and publishes it with the game to GitHub Pages, at https://humbertodias.github.io/openmugen/editor/, for `v*` tags or when run by hand. The page is [`editor/web/index.html`](../editor/web/index.html), with the project's logo while it loads, rather than the one Qt writes.

That Qt is qtbase alone, without what the editor doesn't use (networking, SQL, printing, graphics view, several widgets and image formats: see the script), with native Wasm exceptions, optimized for size and with link-time optimization. With Qt 6.12.1 and Emscripten 5.0.5, the editor's `.wasm`:

| Qt | Bytes | gzip (as GitHub Pages serves it) | brotli |
|---|---|---|---|
| Qt's prebuilt WebAssembly libraries (aqtinstall) | 19.7 MB | 6.81 MB | 4.89 MB |
| Without the features the editor doesn't use | 17.5 MB | 6.06 MB | 4.37 MB |
| ... and native Wasm exceptions | 16.8 MB | 5.96 MB | 4.32 MB |
| ... and for size, with link-time optimization: `tools/qt_wasm.sh` | 13.6 MB | 5.11 MB | 3.82 MB |

Qt's prebuilt libraries still build the editor (`qt-cmake` from aqtinstall's `wasm_singlethread`): CMake uses the exceptions the Qt was built with, Emscripten's JavaScript ones there. With native Wasm exceptions, Qt's `exec()` returns control to the page by unwinding `main()`, which runs its destructors: the web build's entry point, [`main_web.cpp`](../editor/src/main_web.cpp), keeps the application and the window on the heap. Qt still warns once on the console that it "caught an exception thrown from an event handler": that is this unwinding, not an error of the editor's.

In the browser the page has no access to the user's files:

- It opens with its own copy of Kung Fu Man.
- **Open character** asks for a folder: it is copied into the page, and its character's DEF is opened (the one named as its folder, such as `kfm/kfm.def`, otherwise the first DEF with `[Files]` naming an anim).
- If its DEF names files outside the folder, such as `sprite = ../shared/x.sff`, each is asked for in turn: **Choose file...** puts the one chosen where the DEF names it, **Skip** goes on without it.
- **Save** downloads the files that changed, to put back in the character's folder, in every browser alike, without a dialog. Browsers may ask before allowing several downloads at once.
- Dialogs don't block the page (Qt for WebAssembly can't wait for a dialog there), on the desktop alike.
- **Open stage** asks for a folder too, such as a MUGEN folder's `stages`: the stage DEFs in it are listed if there are more than one, and the one chosen opens. Its sprites are looked for next to it and in the folder above, as the game does, so they must be in the folder uploaded. **Save** downloads its DEF.
- While a character or a stage has changes not saved, closing or leaving the page makes the browser ask first. Browsers show their own question, not the editor's.

Checked in Firefox, on macOS: opening, editing, the unsaved changes question, saving (the downloaded file has the edit, and only it), opening an uploaded folder, opening, editing and saving a stage from an uploaded folder, and the page asking before it is left while an edit isn't saved, and not once it is; replacing and adding a sprite from a PNG and saving (the SFF downloaded has them, the other sprites as they were, and the game draws it). Then in Chrome 159 and Safari 27.3.1, on macOS: opening, a file outside the folder asked for and chosen, the page asking before it is left, and saving; a stage in Safari. Each browser was driven by a script, which hands the page the folder and the files: the browsers' own folder and file dialogs weren't used. Folder upload relies on `webkitdirectory`.

### Running it locally

Serve the build's `editor` folder over HTTP and open the page:

```bash
python3 -m http.server -d build-editor-web/editor 8000
```

Then open http://localhost:8000/. It opens with its own Kung Fu Man; **Open character** and **Open stage** take a folder from your computer. Serve it rather than open the HTML as a file: Chrome then refuses to load the `.wasm` and the page stops at "both async and sync fetching of the wasm failed". After a rebuild, reload the page without the browser's cache (a hard reload) so it gets the new `.wasm`.

The emsdk needs `source emsdk-editor/emsdk_env.sh` in each new terminal before building; serving the page doesn't.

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

What `openmugen --check` would find wrong in the AIR file shows in red: the action in the list, with every problem in its lines as the tooltip, and the element's row. These are elements showing a sprite the SFF doesn't have (again as sprites are added or removed in the Sprites tab), lines the game skips, actions without elements and an action number used twice.

`--action n`, `--tick t`, `--palette n`, `--tab name` (animations, character, states, commands, constants, sprites or sounds), `--state n` and `--screenshot file.png` open an action at a tick in a palette, or a tab or a statedef, and draw the window to a PNG, then quit, for documentation: `QT_QPA_PLATFORM=offscreen ./build/editor/openmugen-editor data/chars/kfm/kfm.def --action 200 --tick 3 --screenshot shot.png`.

## The Character tab

The DEF's `[Info]` fields (`pal.defaults`, the palette order, among them), the `[Files]` the game reads, `pal1` to `pal12` among them, and the `[Arcade]` storyboards (`intro.storyboard` and `ending.storyboard`, played before the first arcade fight and after the last), as written: a name keeps its quotes, and a field changes its line's value only, its comment and spacing kept. A field left empty that isn't in the file adds nothing; one that is there is emptied, not removed. A value with `;` is refused, as the game would read it cut there.

Next to each file, whether it is there, found as the game finds it (a storyboard without its quotes, as the game reads it): `required` for an empty `sprite`, `anim`, `cmd` or `cns`, which the game can't do without, and for `stcommon` not in the character's folder a note that the game also looks in its data folders, which the editor doesn't know.

The palettes follow the DEF at once (a new `palN` that exists joins the palette list). `sprite` and `anim` take effect when the character is opened again. Edits to the DEF and the AIR share one undo stack, and saving writes the DEF only when it changed.

## The States tab

The character's CNS, ST and CMD files, as the game reads them: `cns`, `st`, `st0` to `st9` and `cmd` from the DEF, each file once, and not `stcommon`, which every character shares. For the file chosen, its statedefs; for the statedef, its parameters and its controllers in the order the game runs them; for those, their entries as written, a value to change in place.

| Control | What it does |
|---|---|
| Add controller | A `Null` controller with `trigger1 = 1` right after the one shown, or first in the state |
| Remove | The controller shown, with its lines; comments and blank lines after it stay |
| Move up, Move down | Swap the controller with the one before or after it, each with the comments right above its header |
| Add entry, Remove entry | A `key = value` line after the last one of what is shown, or the line chosen |

A value or key with `;` is refused. Edits share the undo stack with the other tabs, and saving writes the files that changed.

What the game would find wrong, as `openmugen --check` reports it, shows in red where it is: the statedef, the controller and the entry. The message, with its line, is the tooltip. These are controllers the game doesn't run or without a type, expressions it can't read, triggers it doesn't know, and controllers without a parameter M.U.G.E.N's state controller reference lists as required (a ChangeState without `value`, a HitDef without `attr`), shown at the controller's type. They follow the edits as they are made and undone.

## The Commands tab

The CMD's `[Command]` sections, in the file's order, as the game reads them: the name without its quotes, the keys, and the time and buffer time, the command's own or, in grey, those of the `[Defaults]` before it (15 and 1 without one). **Read as** says how many steps the game reads, or that the command never fires, for a key it doesn't know.

| Control | What it does |
|---|---|
| A cell | Sets the command's `name` (quoted), `command`, `time` or `buffer.time` in place, keeping a comment after it. A time typed into a grey cell becomes the command's own; a cleared one removes it, back to the default |
| `[Defaults]` fields | The first `[Defaults]`'s `command.time` and `command.buffer.time` |
| Add command | `[Command]` with `name = "new"` and `command = a`, after the last one |
| Remove command | The command chosen, with its lines; comments and blank lines after it stay |
| Try | Keys held tick by tick; **Active on ticks** then says on which ticks the game would have each command active |

### Trying commands

Type in **Try** what the player holds, one group per tick, split by commas or spaces. A group is the keys held together, joined by `+`: the directions `U`, `D`, `F`, `B`, `UF`, `UB`, `DF` and `DB`, and the buttons `a`, `b`, `c`, `x`, `y`, `z` and `s` (start). `.` is a tick with nothing held, and `*N` holds a group N ticks. The player faces right, so `F` is right.

| Typed | Ticks | What it shows |
|---|---|---|
| `D, DF, F, x` | 4 | A quarter circle forward and x: `QCF_x` is active on tick 4 |
| `F . F` | 3 | A double tap: `FF` on tick 3. `F F` is F held two ticks, one press, and no double tap |
| `F*3 . DF` | 5 | `/F` (holding forward) on ticks 1-3 |

Each tick goes through the game's own `InputHistory`, the same check `Fighter::readInput` makes every tick, with each command's time and buffer time. The game tries every command each tick, whatever their order in the file, and the states see all those active. Which move wins is the order of the `[Statedef -1]` controllers that check them, which the States tab can move.

A CMD also holds states (`[Statedef -1]`): the States tab shows the same file, and both tabs edit one copy of its text, so neither saves over the other's edits.

## The Constants tab

The `[Data]`, `[Size]`, `[Velocity]` and `[Movement]` constants as the game keeps them: from the CNS, ST and CMD files in the order it reads them, the first entry of each key, with the file and line it comes from. In grey, the constants the game gives a character whose files don't set them (`data.power = 3000`, `movement.down.bounce.groundlevel = 12`, say): every built-in value the game reads, from one list in libmugen (`constantUses`) that the engine takes them from too.

The last column says what the game does with each, from where its code and its `common1.cns` read it: `data.attack` multiplies the damage of the character's hits, `velocity.walk.fwd` is state 20's walking speed. A key neither reads, such as `data.volume`, says so in italics: only the character's own states can read it, with `const()`. Velocities with no built-in value are 0 when no file sets them.

| Control | What it does |
|---|---|
| A value | Changes it where the game reads it from, keeping a comment after it; a grey one is written to the first file, the CNS. Cleared, the entry is removed, and the next one the game finds, if any, takes its place |
| Set constant | A key as `section.name` (`data.power`) and its value: changed where it is, or added after the last entry of its section in the CNS, or in a new section of its own |
| Remove constant | The entry chosen |

Keys outside the four sections, and values that are empty or hold `;`, are refused. The tab shares the CNS's text with the States tab.

## The Sprites tab

The character's SFF, a sprite per row in the file's order: group, number, size, axis and colors (shared, its own palette, or colors of its own in an SFF v2). The sprite chosen is drawn in the palette the Animations tab shows, with its axis as a red cross, and the actions that show it are named below.

| Control | What it does |
|---|---|
| Group, Number, Axis X, Axis Y | Change them in the table; a group and number another sprite has are refused |
| Add from image | A PNG, BMP or GIF as the sprite of the group and number below it, at the end, its axis at the middle of its bottom edge |
| Replace from image | The image in place of the sprite chosen, keeping its axis |
| Save as PNG | The sprite chosen: a palette sprite as a paletted PNG in the SFF's own colors, so that adding it back gives the same sprite |
| Remove | The sprite chosen; the status bar says when actions still show it |

An image becomes a sprite this way:

- Pixels with alpha below 128 are transparent: index 0.
- A paletted image keeps its indices. When its colors are the character's shared palette's, it is shared (the character's palettes recolor it); otherwise it brings its own palette.
- Other images are shared when every color is in the shared palette, and bring a palette of their own with 255 colors at most. With more, an SFF v2 keeps their colors (PNG); an SFF v1 can't, and the image is refused.

**Save** writes the SFF in the version it had, as libmugen's writer does (see [Architecture](architecture.md)): its bytes aren't the original's, the sprites are. In an SFF v1, the shared palette is the first one in the file, so when a sprite of its own colors would come first or between shared ones, the shared sprites are written first; the game finds sprites by group and number, so their order doesn't matter to it.

## The Sounds tab

The character's SND (`[Files] sound`), a sound per row in group and number order, with each WAV's format and length. **Add from WAV** (as the group and number below it), **Replace from WAV**, **Save as WAV** and **Remove** work as in the Sprites tab, and the group and number are changed in the table. Only RIFF WAVE files are taken; **Save** writes the SND. The tab doesn't play sounds.

## Stages

A stage opens in a window of its own, from `File > Open stage...` or from the command line:

```bash
./build/editor/openmugen-editor data/stages/dojo.def
```

With a character, `--stage` opens the stage with it standing at the start positions, as from the character's window, and `--tick t` and `--screenshot file.png` show the stage at a tick and draw it, to set beside the game's `--screenshot` of the same stage:

```bash
QT_QPA_PLATFORM=offscreen ./build/editor/openmugen-editor data/chars/kfm/kfm.def --stage data/stages/dojo.def \
    --tick 200 --screenshot stage.png
```

Copy a stage's folder before editing it if you want to keep the original: **Save** writes over the DEF and makes no backup.

The **Sprites** panel, next to **Properties**, is the stage's SFF as the character's Sprites tab shows one: sprites added or replaced from images, saved as PNG, removed, and their group, number and axis changed, drawn in the view at once. Edits are undone with the stage's; **Save** writes the SFF too, in the version it had, when it changed (in the browser it is downloaded). `--tab sprites` opens a stage with the panel shown.

The **Animations** panel lists the stage's actions (`[Begin Action n]` in its DEF, which layers of `type = anim` show with `actionno`) and the elements of the one chosen: group, number, x, y, time, flip and blend, each edited in its cell. **Add action** adds one with an element that stays (time -1), at the end of the DEF; a number already used is refused. **Insert element** adds a copy of the element chosen after it, **Remove element** removes it. The view draws the edits at once, they are undone with the stage's, and **Save** writes them in the DEF. `--tab animations` opens a stage with the panel shown.

`File > New stage...` makes one from an image (PNG, BMP or GIF): next to the DEF chosen, an SFF of the same name with the image as sprite 0,0 (SFF v1, or v2 for an image of more than 255 colors), and a DEF with one layer that shows it, centered and from the top of the screen, moving with the camera. The camera goes as far as the image reaches, and the fighters start at -70 and 70 and stand at 200, the game's values without those keys; change them, and add layers, as in any stage. It refuses to write over a DEF or SFF that is there. In the browser both files are downloaded at once, to put in a folder of their own, and **Save** downloads the DEF again.

The window has the layers on the left, the stage in the middle, drawn as the game draws it at the zoom chosen, and the properties on the right. Opened from a character's window (`File > Open stage...` or `New stage...`), the stage shows that character standing (action 0, in the palette shown) at both start positions, facing each other, with the shadow and reflection the stage gives them (`[Shadow]` and `[Reflection]`, as the game draws them); **Fighters** hides them.

### Looking around

| Control | What it does |
|---|---|
| Camera X, Camera Y | Move the camera inside the stage's limits, which are narrower zoomed out, as the game keeps the screen from showing past the stage's edges |
| Zoom | Show the stage as the game zooms it, between its `zoomout` and `zoomin` (from `startzoom`): more or less of it around the same ground line. Fixed at 1 when the stage doesn't zoom |
| Play | Runs the layers' animations and velocities; press again to stop |
| Ground and start positions | Shows the ground line and where player 1 (blue) and player 2 (red) start |
| A layer's box | Shows or hides the layer in the editor only; the file doesn't change |

### Layers

The list is in the file's order, which is the order the game draws them: a layer lower in the list covers the ones above it, among those of the same `layerno`.

| Control | What it does |
|---|---|
| Add | Asks a name and adds `[BG name]` with `type = normal` and `spriteno = 0, 0` after the last layer |
| Remove | Removes the layer chosen |
| Up, Down | Swaps the layer with the one above or below, with the comments right above its title |
| Drag on the stage | Moves the layer chosen, changing its `start` |

### Properties

**Layer** shows the values of the layer chosen and **Stage** those of the whole stage, as written in the DEF. Type a value and press Enter, or move to another field, to apply it. An empty field means the DEF doesn't have it, and the game uses its default; clearing a field removes its line. A value with `;` is refused.

| Field | DEF | Example |
|---|---|---|
| Type | `type` | `normal`, `parallax` or `anim` |
| Sprite | `spriteno` | `0, 1` |
| Action | `actionno`, for `anim` layers | `10` |
| Start | `start` | `0, 170` |
| Delta | `delta`: how much it follows the camera | `.25, 0` |
| Tile, Tile spacing | `tile`, `tilespacing` | `1, 0` |
| Velocity | `velocity`, pixels per tick | `-1, 0` |
| Layer | `layerno`: 1 draws over the fighters | `1` |
| Mask, Transparency, Alpha | `mask`, `trans`, `alpha` | `1`, `addalpha`, `128, 128` |
| Window | `window` | `0, 0, 319, 100` |
| Width, X scale, Y scale | `width`, `xscale`, `yscalestart`, `yscaledelta`, for `parallax` layers | `48, 118` |

| Field | DEF section and key |
|---|---|
| Name | `[Info] name` |
| Camera left, right, high | `[Camera] boundleft`, `boundright`, `boundhigh` |
| Vertical follow, Floor tension | `[Camera] verticalfollow`, `floortension` |
| Start zoom, Zoom in, Zoom out | `[Camera] startzoom`, `zoomin`, `zoomout` |
| Player 1 and 2 start | `[PlayerInfo] p1startx`, `p2startx` |
| Ground | `[StageInfo] zoffset` |
| Shadow intensity, Y scale | `[Shadow] intensity`, `yscale` |
| Reflection | `[Reflection] intensity` |
| Music | `[Music] bgmusic` |

The editor's view doesn't zoom or draw fighters, shadows or reflections: try those in the game.

### Undo and save

`Edit > Undo` and `Redo` cover every change. `File > Save` writes the DEF, changing only the lines edited: comments, spacing and order stay. A `*` in the title marks unsaved changes, and closing the window asks before losing them.

To try the stage, play it in the game:

```bash
./build/openmugen --p1 kfm --p2 kfm --stage dojo
```

### Not yet

- A stage's animation elements' collision boxes and interpolation (stages rarely have them): edit them in the DEF.
- Fighters moving in the view, and a stage opened on its own (from the command line or the stage window's own Open) has none: try the stage in the game.

## What it doesn't do yet

- Checking a parameter's value (a state number that doesn't exist, say): the States tab shows unknown controllers and triggers, expressions the game can't read and missing required parameters, not those.
- Trying a command by pressing keys, live: **Try** takes them typed, tick by tick.
- Moving commands. The game tries all of them each tick, so their order changes nothing it does.
- DEF sections and keys the game doesn't read: they stay in the file as written, but have no field.
- Playing sounds, drawing or recoloring sprites in the editor, and palettes (ACT files, an SFF v2's palette choices).
- In the browser: sprites or sounds from outside the uploaded folder.

## In the game

The title menu's **Editor** lists the roster. Choose a character to change its name, author, description, life, power, attack, defence, width and height (percent), then **Save**. The first save keeps the original `.def` and `.cns` as `.bak`.

**Open full editor** starts `openmugen-editor` on that character, when it was built with `-DOM_EDITOR=ON`.

The language of the menus is in **Options > Language** (English or Spanish).
