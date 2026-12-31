#!/usr/bin/env bash
# SPDX-License-Identifier: MIT

# Packages the Linux build, made with SDL built from source into the game, as
# openmugen-<version>-linux-<arch>.tar.gz, then checks that the packaged game starts from its own folder and
# needs no library the system doesn't have.
#
#   tools/package_linux.sh <version> [build folder, build by default]

set -euo pipefail
cd "$(dirname "$0")/.."

version=$1
build=${2:-build}
arch=$(uname -m)
[ "$arch" = aarch64 ] && arch=arm64
package=openmugen-$version-linux-$arch

tools/check_linux_sdl.sh "$build"

# SDL must be in the game: players would otherwise need the same SDL3 as the computer that built it.
libraries=$(ldd "$build/openmugen")
if echo "$libraries" | grep -q -e 'libSDL' -e 'not found'; then
    echo "$build/openmugen needs libraries players may not have:" >&2
    echo "$libraries" | grep -e 'libSDL' -e 'not found' >&2
    echo "build it with SDL from source: cmake -DCMAKE_DISABLE_FIND_PACKAGE_SDL3=ON" >&2
    exit 1
fi

rm -rf "$package" "$package.tar.gz"
mkdir -p "$package"
cp "$build/openmugen" LICENSE README.md CREDITS.md "$package/"
cp -R data "$package/"
tar -czf "$package.tar.gz" "$package"

# Start the packaged game from its own folder, as a player would.
(cd "$package" && SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    ./openmugen --headless --frames 300 --p1 kfm --stage dojo)
echo "$package.tar.gz: $(echo "$libraries" | awk '{print $1}' | xargs -n1 basename | tr '\n' ' ')"
