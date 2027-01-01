# OpenMugen editor

`openmugen-editor` edits a character's animations, collision boxes, DEF, states, commands and constants, and a
stage's layers. See [the editor's documentation](https://github.com/humbertodias/openmugen/blob/main/docs/editor.md).

- **Install it with the game:** `scripts/install.sh` (Linux and macOS) and `scripts/install.ps1` (Windows) install the
  game, this editor and the data folder together: see https://github.com/humbertodias/openmugen#-play
- **Start it:** `openmugen-editor` (`openmugen-editor.exe` on Windows, `openmugen-editor.app` on macOS), then
  File → Open and a character's `.def`. Kung Fu Man is in the release's data package, `openmugen-data-<version>.zip`,
  as `data/chars/kfm/kfm.def`.
- **From the game:** put this folder in the game's folder and name it `editor`. The game's Editor menu then opens
  the full editor on a character (**Open full editor**).
- **In the browser:** https://humbertodias.github.io/openmugen/editor/

On Linux it uses the system's X11, OpenGL, fontconfig and FreeType libraries, which desktops have. Qt's X11
support also needs the xcb utility libraries; on Debian and Ubuntu:

```sh
sudo apt install libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-render-util0 libxcb-shape0 \
    libxkbcommon-x11-0
```

On Wayland it runs through XWayland.

## Licences

OpenMugen is under the MIT licence (`LICENSE`). The editor uses [Qt 6](https://www.qt.io/), whose libraries in this
folder are under the [GNU LGPL version 3](https://www.gnu.org/licenses/lgpl-3.0.html), and are unmodified. Qt's
source is at https://download.qt.io/official_releases/qt/ (and, for the Windows package, MSYS2's at
https://packages.msys2.org/base/mingw-w64-qt6-base). `CREDITS.md` lists the rest.
