#!/usr/bin/env bash
# OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
# C++20 engine, 2026, by TheVixcho.
# SPDX-License-Identifier: MIT

# Packages the Windows build, made in an MSYS2 UCRT64 shell, as openmugen-<version>-windows-x86_64.zip, then
# checks that the packaged game starts with only the DLLs in the package.
#
#   tools/package_windows.sh <version> [build folder, build by default]

set -euo pipefail
cd "$(dirname "$0")/.."

version=$1
build=${2:-build}
package=openmugen-$version-windows-x86_64

rm -rf "$package" "$package.zip"
mkdir -p "$package"
cp "$build/openmugen.exe" LICENSE README.md CREDITS.md "$package/"
cp -r data "$package/"

# The MinGW and SDL DLLs a file links to, as ldd lists them.
ucrt_dlls() { ldd "$@" | sed -n 's/.*=> \(\/ucrt64\/bin\/[^ ]*\.dll\).*/\1/p'; }
dlls=$(ucrt_dlls "$build/openmugen.exe")
cp $dlls "$package/"

# MSYS2's SDL2 is sdl2-compat: it loads SDL3.dll when the game starts instead of linking to it, so ldd
# doesn't list it (#63).
if grep -qa 'SDL3\.dll' "$package/SDL2.dll"; then
    cp /ucrt64/bin/SDL3.dll "$package/"
    for dll in $(ucrt_dlls /ucrt64/bin/SDL3.dll); do
        cp -n "$dll" "$package/"
    done
fi

zip -qr "$package.zip" "$package"

# Start the packaged game with a PATH that has only Windows' own folders, as on a player's computer: a DLL
# missing from the package makes it fail here.
(cd "$package" && PATH=/c/Windows/System32:/c/Windows SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    ./openmugen.exe --headless --frames 300 --p1 kfm --stage dojo)
echo "$package.zip: $(ls "$package"/*.dll | xargs -n1 basename | tr '\n' ' ')"
