#!/usr/bin/env bash
# SPDX-License-Identifier: MIT

# Packages the macOS build, made with Homebrew's SDL2, as openmugen-<version>-macos-<arch>.tar.gz, with the
# SDL libraries next to the executable, then checks that the packaged game starts with only those.
#
#   tools/package_macos.sh <version> [build folder, build by default]

set -euo pipefail
cd "$(dirname "$0")/.."

version=$1
build=${2:-build}
package=openmugen-$version-macos-$(uname -m)

rm -rf "$package" "$package.tar.gz"
mkdir -p "$package"
cp "$build/openmugen" LICENSE README.md CREDITS.md "$package/"
cp -R data "$package/"

# The libraries a file links to that macOS doesn't have: not in /usr/lib or /System, nor already relative.
own_libraries() {
    otool -L "$1" | tail -n +2 | awk '{print $1}' | grep -v -e '^/usr/lib/' -e '^/System/' -e '^@' || true
}

# Copies a library into the package under the given name, then what it links to in turn.
add_library() {
    local from=$1 name=$2
    [ -e "$package/$name" ] && return
    cp -L "$from" "$package/$name"
    chmod u+w "$package/$name"
    install_name_tool -id "@executable_path/$name" "$package/$name" 2>/dev/null
    relink "$package/$name"
}

# Homebrew's rpaths point back into Homebrew, where a library missing from the package would be found.
drop_rpaths() {
    for rpath in $(otool -l "$1" | awk '/cmd LC_RPATH/{getline; getline; print $2}'); do
        install_name_tool -delete_rpath "$rpath" "$1" 2>/dev/null
    done
}

# Points a file's links to libraries outside macOS at copies next to the executable.
relink() {
    local file=$1 self
    drop_rpaths "$file"
    self=$(otool -D "$file" | tail -n +2)
    for lib in $(own_libraries "$file"); do
        [ "$lib" = "$self" ] && continue
        add_library "$lib" "$(basename "$lib")"
        install_name_tool -change "$lib" "@executable_path/$(basename "$lib")" "$file" 2>/dev/null
    done
}

relink "$package/openmugen"

# Homebrew's SDL2 is sdl2-compat: it opens libSDL3.dylib when the game starts instead of linking to it, so
# otool doesn't list it. It looks next to itself first (#63 was the same on Windows).
if grep -qa 'libSDL3\.dylib' "$package"/libSDL2*.dylib; then
    add_library "$(brew --prefix sdl3)/lib/libSDL3.dylib" libSDL3.dylib
fi

# Changing a file breaks its signature, and Apple silicon won't run it unsigned: sign again, ad hoc.
for file in "$package"/*.dylib "$package/openmugen"; do
    codesign --force --sign - "$file" 2>/dev/null
done

# No link may point outside the package and macOS.
for file in "$package"/*.dylib "$package/openmugen"; do
    if [ -n "$(own_libraries "$file")" ]; then
        echo "$file still links outside the package:" >&2
        own_libraries "$file" >&2
        exit 1
    fi
done

tar -czf "$package.tar.gz" "$package"

# Start the packaged game, listing the libraries it loads: it must run, with both SDL libraries from the package.
here=$(cd "$package" && pwd -P)
libraries=$(mktemp)
if ! (cd "$package" && DYLD_PRINT_LIBRARIES=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    ./openmugen --headless --frames 300 --p1 kfm --stage dojo 2>"$libraries"); then
    echo "the packaged game didn't run:" >&2
    grep -v '^dyld' "$libraries" >&2 || true
    exit 1
fi
loaded=$(grep -i '/libSDL' "$libraries" || true)
rm -f "$libraries"
for name in $(cd "$package" && ls libSDL*.dylib); do
    if ! echo "$loaded" | grep -q -F "$here/$name"; then
        echo "$name wasn't loaded from the package" >&2
        exit 1
    fi
done
if echo "$loaded" | grep -v -F "$here/" >/dev/null; then
    echo "SDL libraries loaded from outside the package:" >&2
    echo "$loaded" | grep -v -F "$here/" >&2
    exit 1
fi
echo "$package.tar.gz: $(cd "$package" && ls *.dylib | tr '\n' ' ')"
