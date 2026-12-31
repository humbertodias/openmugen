#!/usr/bin/env bash
# SPDX-License-Identifier: MIT

# Checks that the SDL CMake downloaded and built into the game (when the system has no SDL3) has its Linux video
# and sound backends. SDL leaves out, without failing, a backend whose headers are missing (tools/linux_deps.sh
# installs them), and the game would then open no window or play no sound on players' computers.
#
#   tools/check_linux_sdl.sh [build folder, build by default]

set -euo pipefail
cd "$(dirname "$0")/.."

build=${1:-build}
config=$(ls "$build"/_deps/sdl3-build/include-config-*/build_config/SDL_build_config.h 2>/dev/null | head -1 || true)
if [ -z "$config" ]; then
    echo "SDL wasn't built from source in $build: nothing to check"
    exit 0
fi
missing=0
for backend in VIDEO_DRIVER_X11 VIDEO_DRIVER_WAYLAND AUDIO_DRIVER_ALSA AUDIO_DRIVER_PULSEAUDIO AUDIO_DRIVER_PIPEWIRE \
    JOYSTICK_LINUX; do
    if ! grep -q "^#define SDL_$backend 1" "$config"; then
        echo "SDL was built without $backend" >&2
        missing=1
    fi
done
[ $missing = 0 ] && echo "SDL has its X11, Wayland, ALSA, PulseAudio, PipeWire and gamepad backends"
exit $missing
