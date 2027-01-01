#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Installs an OpenMugen release: the game, the character editor and the data folder, from the same version, into
# $HOME/openmugen, and puts that folder on the shell's PATH. Linux (x86_64, arm64) and macOS (arm64); on Windows,
# use install.ps1.
#
#   curl -fsSL https://raw.githubusercontent.com/humbertodias/openmugen/main/scripts/install.sh | bash
#
# Run it again to update. What you added is kept: openmugen.cfg, and characters, stages and other files in data.
# The release's files are written over the ones you have; editor/ is replaced.
#
# Settings, from the environment:
#   OPENMUGEN_HOME     where to install (default: $HOME/openmugen)
#   OPENMUGEN_VERSION  a release tag such as v1.2.0 (default: latest)
#   OPENMUGEN_EDITOR   0 to leave the editor out (default: 1)
#   OPENMUGEN_PATH     0 to leave the shell's startup file alone (default: 1)
#   OPENMUGEN_REPO     owner/repository of the releases (default: humbertodias/openmugen)
#   OPENMUGEN_API_URL, OPENMUGEN_DOWNLOAD_URL  GitHub's API and download addresses, for tests
set -euo pipefail

REPO="${OPENMUGEN_REPO:-humbertodias/openmugen}"
INSTALL_DIR="${OPENMUGEN_HOME:-$HOME/openmugen}"
VERSION="${OPENMUGEN_VERSION:-latest}"
WITH_EDITOR="${OPENMUGEN_EDITOR:-1}"
WITH_PATH="${OPENMUGEN_PATH:-1}"
API_URL="${OPENMUGEN_API_URL:-https://api.github.com}"
DOWNLOAD_URL="${OPENMUGEN_DOWNLOAD_URL:-https://github.com}"

bold() { printf '\033[1m%s\033[0m\n' "$*"; }
info() { printf '  %s\n' "$*"; }
warn() { printf '  warning: %s\n' "$*" >&2; }
die()  { printf 'error: %s\n' "$*" >&2; exit 1; }

need_cmd() {
  command -v "$1" >/dev/null 2>&1 || die "this needs $1"
}

detect_platform() {
  case "$(uname -s)" in
    Linux*)  PLATFORM=linux ;;
    Darwin*) PLATFORM=macos ;;
    MINGW*|MSYS*|CYGWIN*) die "on Windows, use install.ps1 in PowerShell" ;;
    *) die "no release for $(uname -s)" ;;
  esac
  case "$(uname -m)" in
    x86_64|amd64)  ARCH=x86_64 ;;
    arm64|aarch64) ARCH=arm64 ;;
    *) die "no release for $(uname -m)" ;;
  esac
  if [[ "$PLATFORM" == macos && "$ARCH" != arm64 ]]; then
    die "the macOS release is for Apple silicon (arm64) only"
  fi
}

resolve_version() {
  if [[ "$VERSION" != latest ]]; then
    TAG="$VERSION"
    return
  fi
  local json
  json="$(curl -fsSL "$API_URL/repos/$REPO/releases/latest")" || die "can't find the latest release of $REPO"
  TAG="$(printf '%s\n' "$json" | sed -n 's/.*"tag_name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' | head -n1)"
  [[ -n "$TAG" ]] || die "can't find the latest release's tag"
}

# Downloads a release asset into the work folder; fails quietly (status 1) when the release hasn't it.
fetch() {
  local asset="$1" url="$DOWNLOAD_URL/$REPO/releases/download/$TAG/$1"
  # Its first byte, quietly, to tell a missing asset from a failed download.
  curl -fsSL -r 0-0 -o /dev/null "$url" 2>/dev/null || return 1
  info "Downloading $asset"
  curl -fL --progress-bar -o "$WORK_DIR/$asset" "$url" || die "downloading $asset failed"
}

# Unpacks an archive apart, and prints the folder it holds.
unpack() {
  local archive="$1" into="$WORK_DIR/unpacked-$1"
  mkdir -p "$into"
  case "$archive" in
    *.tar.gz) tar -xzf "$WORK_DIR/$archive" -C "$into" ;;
    *.zip)
      if command -v unzip >/dev/null 2>&1; then
        unzip -q "$WORK_DIR/$archive" -d "$into"
      elif command -v bsdtar >/dev/null 2>&1; then
        bsdtar -xf "$WORK_DIR/$archive" -C "$into"
      elif command -v python3 >/dev/null 2>&1; then
        python3 -m zipfile -e "$WORK_DIR/$archive" "$into"
      else
        die "this needs unzip, bsdtar or python3 to unpack $archive"
      fi
      ;;
  esac
  local folder
  folder="$(find "$into" -mindepth 1 -maxdepth 1 -type d | head -n1)"
  [[ -n "$folder" ]] || die "$archive has no folder in it"
  printf '%s\n' "$folder"
}

install_game() {
  local asset="openmugen-$TAG-$PLATFORM-$ARCH.tar.gz" folder
  fetch "$asset" || die "the release $TAG has no $asset"
  folder="$(unpack "$asset")"
  mkdir -p "$INSTALL_DIR"
  # Over what is there: files of the player's own, such as openmugen.cfg, stay.
  cp -R "$folder/." "$INSTALL_DIR/"
  chmod +x "$INSTALL_DIR/openmugen"
}

install_data() {
  local asset="openmugen-data-$TAG.zip" folder
  if ! fetch "$asset"; then
    # Releases before the data had a package of its own brought it in the game's.
    [[ -d "$INSTALL_DIR/data" ]] || die "the release $TAG has no $asset, and the game came without data"
    warn "the release $TAG has no $asset: the game's package brought the data"
    return
  fi
  folder="$(unpack "$asset")"
  mkdir -p "$INSTALL_DIR/data"
  # Over what is there: characters, stages and other files the player added stay.
  cp -R "$folder/data/." "$INSTALL_DIR/data/"
}

install_editor() {
  local asset="openmugen-editor-$TAG-$PLATFORM-$ARCH.tar.gz" folder
  if ! fetch "$asset"; then
    warn "the release $TAG has no $asset: the editor is left out"
    EDITOR_PROGRAM=""
    return
  fi
  folder="$(unpack "$asset")"
  # In editor/ next to the game, where its Editor menu looks for it.
  rm -rf "$INSTALL_DIR/editor"
  mv "$folder" "$INSTALL_DIR/editor"
  if [[ "$PLATFORM" == macos ]]; then
    EDITOR_PROGRAM="$INSTALL_DIR/editor/openmugen-editor.app"
  else
    EDITOR_PROGRAM="$INSTALL_DIR/editor/openmugen-editor"
    chmod +x "$EDITOR_PROGRAM"
  fi
}

startup_file() {
  case "$(basename "${SHELL:-bash}")" in
    zsh) printf '%s\n' "${ZDOTDIR:-$HOME}/.zshrc" ;;
    bash)
      if [[ -f "$HOME/.bashrc" ]]; then printf '%s\n' "$HOME/.bashrc"
      elif [[ -f "$HOME/.bash_profile" ]]; then printf '%s\n' "$HOME/.bash_profile"
      else printf '%s\n' "$HOME/.profile"
      fi
      ;;
    fish) printf '%s\n' "$HOME/.config/fish/config.fish" ;;
    *) printf '%s\n' "$HOME/.profile" ;;
  esac
}

# OPENMUGEN_HOME and PATH in the shell's startup file, between markers, replaced when run again.
write_path() {
  local file begin="# >>> openmugen >>>" end="# <<< openmugen <<<" block
  file="$(startup_file)"
  mkdir -p "$(dirname "$file")"
  touch "$file"
  if [[ "$(basename "${SHELL:-}")" == fish ]]; then
    block="$begin
set -gx OPENMUGEN_HOME \"$INSTALL_DIR\"
contains \$OPENMUGEN_HOME \$PATH; or set -gx PATH \$OPENMUGEN_HOME \$PATH
$end"
  else
    block="$begin
export OPENMUGEN_HOME=\"$INSTALL_DIR\"
case \":\$PATH:\" in *\":\$OPENMUGEN_HOME:\"*) ;; *) export PATH=\"\$OPENMUGEN_HOME:\$PATH\" ;; esac
$end"
  fi
  local kept
  kept="$(mktemp)"
  # macOS awk takes no line breaks in -v: the old block is dropped, then the new one added.
  awk -v begin="$begin" -v end="$end" '$0 == begin { skip = 1; next } $0 == end { skip = 0; next } !skip { print }' \
    "$file" > "$kept"
  printf '\n%s\n' "$block" >> "$kept"
  cat "$kept" > "$file"
  rm -f "$kept"
  STARTUP_FILE="$file"
}

main() {
  bold "OpenMugen installer"
  need_cmd curl
  need_cmd tar
  detect_platform
  resolve_version
  info "Version : $TAG"
  info "Platform: $PLATFORM/$ARCH"
  info "Install : $INSTALL_DIR"
  echo

  WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/openmugen-install.XXXXXX")"
  trap 'rm -rf "$WORK_DIR"' EXIT

  install_game
  install_data
  EDITOR_PROGRAM=""
  if [[ "$WITH_EDITOR" != 0 ]]; then
    install_editor
  fi
  STARTUP_FILE=""
  if [[ "$WITH_PATH" != 0 ]]; then
    write_path
  fi

  echo
  bold "OpenMugen $TAG is installed in $INSTALL_DIR"
  info "Play: $INSTALL_DIR/openmugen"
  if [[ -n "$EDITOR_PROGRAM" ]]; then
    info "Editor: $EDITOR_PROGRAM, or from the game's Editor menu"
    if [[ "$PLATFORM" == linux ]]; then
      info "The editor needs Qt's xcb libraries; on Debian and Ubuntu:"
      info "  sudo apt install libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-render-util0 \\"
      info "    libxcb-shape0 libxkbcommon-x11-0"
    fi
  fi
  if [[ -n "$STARTUP_FILE" ]]; then
    info "$STARTUP_FILE puts it on PATH: open a new terminal, or run: source \"$STARTUP_FILE\""
  fi
}

main "$@"
