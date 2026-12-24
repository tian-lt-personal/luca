#!/bin/sh
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/../../.." && pwd)
experiment="$root/research/experiments/current-ir-backends"
if [ "$#" -gt 1 ]; then
  echo "usage: $0 [output-directory]" >&2
  exit 2
fi
if [ "$#" -eq 1 ]; then
  mkdir -p "$1"
  output=$(CDPATH='' cd -- "$1" && pwd)
else
  output=$(mktemp -d "${TMPDIR:-/tmp}/luca-current-ir-XXXXXX")
  trap 'rm -rf "$output"' EXIT HUP INT TERM
fi
build=${LUCA_BUILD_DIR:-"$output/build"}
if [ -z "${LUCA_BUILD_DIR:-}" ]; then
  cmake -S "$root/src" -B "$build" -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
fi
cmake --build "$build" --parallel 4 --target luca
g++ -std=c++23 -Wall -Wextra -Wpedantic -Werror -I "$root/src" \
  "$experiment/emit.cpp" "$build/luca/libluca.a" -o "$output/emit"
python3 "$experiment/verify.py" "$output/emit" "$output"
