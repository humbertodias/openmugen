#!/usr/bin/env bash
# SPDX-License-Identifier: MIT

# Installs, on Ubuntu or Debian, what building OpenMugen needs: a compiler, CMake, and the headers SDL3 is built
# with when CMake downloads it because the system has no SDL3 (Ubuntu 24.04 has none). SDL builds without the
# ones that are missing, and then can't open a window or play sound with them: X11 and Wayland for video, ALSA,
# PulseAudio and PipeWire for sound, udev for gamepads plugged in while the game runs.
#
#   tools/linux_deps.sh

set -euo pipefail

packages=(
    cmake g++ ninja-build pkg-config
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev
    libxkbcommon-dev libwayland-dev libdecor-0-dev libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev
    libasound2-dev libpulse-dev libpipewire-0.3-dev
    libdbus-1-dev libibus-1.0-dev libudev-dev
)

sudo apt-get update -y
sudo apt-get install -y --no-install-recommends "${packages[@]}"
