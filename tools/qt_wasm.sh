#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Builds the Qt the editor's web build links: qtbase for WebAssembly, static, with what the editor doesn't use left
# out, native Wasm exceptions, optimized for size and with link-time optimization. About a quarter smaller, gzipped,
# than Qt's prebuilt WebAssembly libraries (see docs/editor.md).
#
#   tools/qt_wasm.sh <install folder> <host Qt folder>
#
# Emscripten must be set up first (source emsdk_env.sh), in the version Qt asks for (https://doc.qt.io/qt-6/wasm.html);
# the host Qt is a desktop Qt of the same version, whose tools (moc, rcc, uic) the build runs.
set -euo pipefail

QT_VERSION=6.12.1
QT_SHA256=cd837bb9fd631e20439a04eaa0c2f252f19ad92fdf5adf10229d0fbc2fab2d53

prefix=$1
host=$2
work=$(cd "$(mktemp -d)" && pwd -P)  # its real path: Qt refuses one through a symlink (macOS's /var)
trap 'rm -rf "$work"' EXIT

archive=qtbase-everywhere-src-$QT_VERSION.tar.xz
curl -fsSL -o "$work/$archive" \
    "https://download.qt.io/official_releases/qt/${QT_VERSION%.*}/$QT_VERSION/submodules/$archive"
echo "$QT_SHA256  $work/$archive" | sha256sum -c - 2>/dev/null || echo "$QT_SHA256  $work/$archive" | shasum -a 256 -c -
tar -xf "$work/$archive" -C "$work"

# Left out: modules and widgets the editor doesn't use, image formats it doesn't read, and platform integrations a
# browser doesn't have. OpenGL stays (the wasm platform plugin needs it), CBOR too (qtbase's own code needs it), and
# GIF, PNG and BMP, the images the editor takes as sprites.
features=(
    -no-feature-network -no-feature-sql -no-feature-printsupport -no-feature-dbus -no-feature-concurrent
    -no-feature-testlib -no-feature-xml
    -no-feature-ico -no-feature-jpeg -no-feature-imageformat_ppm -no-feature-imageformat_xbm
    -no-feature-imageformat_xpm -no-feature-movie -no-feature-pdf -no-feature-picture -no-feature-mimetype-database
    -no-feature-textmarkdownreader -no-feature-textmarkdownwriter -no-feature-textodfwriter
    -no-feature-graphicsview -no-feature-graphicseffect -no-feature-mdiarea -no-feature-calendarwidget
    -no-feature-datetimeedit -no-feature-dial -no-feature-lcdnumber -no-feature-fontcombobox -no-feature-fontdialog
    -no-feature-colordialog -no-feature-wizard -no-feature-undoview -no-feature-textbrowser -no-feature-toolbox
    -no-feature-splashscreen -no-feature-commandlinkbutton -no-feature-keysequenceedit -no-feature-columnview
    -no-feature-whatsthis -no-feature-syntaxhighlighter -no-feature-errormessage -no-feature-progressdialog
    -no-feature-datawidgetmapper -no-feature-sizegrip -no-feature-rubberband
    -no-feature-tuiotouch -no-feature-vnc -no-feature-sessionmanager -no-feature-systemtrayicon -no-feature-gestures
    -no-feature-effects -no-feature-style-windows11 -no-feature-style-windowsvista
    -no-feature-sharedmemory -no-feature-systemsemaphore -no-feature-hijricalendar -no-feature-islamiccivilcalendar
    -no-feature-jalalicalendar -no-feature-transposeproxymodel -no-feature-concatenatetablesproxymodel
)

mkdir "$work/build"
cd "$work/build"
"$work/qtbase-everywhere-src-$QT_VERSION/configure" -platform wasm-emscripten -release -static -optimize-size -ltcg \
    -feature-wasm-exceptions -prefix "$prefix" -qt-host-path "$host" -nomake examples -nomake tests "${features[@]}"
cmake --build . --parallel
cmake --install .
