#!/usr/bin/env bash
# SPDX-License-Identifier: MIT

# Fuzzes the readers of files made by others (tests/fuzz/fuzz.cpp) with libFuzzer, on Linux with clang.
#
#   tools/fuzz.sh [seconds per target] [target...]
#
# Targets: png music expr command sff air snd fnt ini (all by default), 60 seconds each by default. Seeds come
# from the repository's own files. Inputs that crash, hang or run out of memory are kept in
# build-fuzz/findings/<target>, and the script then exits with 1.

set -u
cd "$(dirname "$0")/.."

seconds=${1:-60}
shift || true
targets=${*:-png music expr command sff air snd fnt ini}
build=build-fuzz

CC=${CC:-clang} CXX=${CXX:-clang++} cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DOM_FUZZ=ON >/dev/null
for target in $targets; do
    cmake --build "$build" -j --target "om_fuzz_$target" >/dev/null || exit 1
done

# Seeds: real files of each kind, and the expressions and commands of Kung Fu Man and the common states.
seed() {
    local target=$1
    shift
    mkdir -p "$build/corpus/$target"
    for file in "$@"; do [ -f "$file" ] && cp "$file" "$build/corpus/$target/"; done
}
lines() {
    local target=$1 pattern=$2
    shift 2
    mkdir -p "$build/corpus/$target"
    grep -h -i -E "$pattern" "$@" | sed -E 's/^[^=]*=[[:space:]]*//; s/[[:space:]]*;.*$//' | sort -u | head -300 |
        awk -v dir="$build/corpus/$target" '{ print > (dir "/" NR) }'
}
seed png tests/png/*.png
seed music tests/music/*
seed sff tests/png/png_sprites.sff data/stages/dojo.sff data/fight.sff data/fightfx.sff
seed air data/fightfx.air data/chars/kfm/kfm.air
seed snd data/system.snd data/chars/kfm/kfm.snd
seed fnt data/*.fnt
seed ini data/chars/kfm/kfm.def data/chars/kfm/kfm.cmd data/common1.cns data/fight.def
lines expr '^[[:space:]]*trigger(all|[0-9]+)[[:space:]]*=' data/chars/kfm/kfm.cns data/common1.cns
lines command '^[[:space:]]*command[[:space:]]*=' data/chars/kfm/kfm.cmd

failed=0
for target in $targets; do
    findings="$build/findings/$target"
    mkdir -p "$findings"
    echo "== $target, $seconds s"
    "$build/om_fuzz_$target" "$build/corpus/$target" -max_total_time="$seconds" -timeout=10 -rss_limit_mb=2048 \
        -artifact_prefix="$findings/" -print_final_stats=1 2>&1 | grep -E "^(#[0-9]+.*DONE|==[0-9]+==ERROR|SUMMARY|stat::number_of_executed_units|artifact_prefix|Test unit written)" || true
    if [ -n "$(ls -A "$findings")" ]; then
        echo "FOUND in $target: $(ls "$findings" | tr '\n' ' ')"
        failed=1
    fi
done
exit $failed
