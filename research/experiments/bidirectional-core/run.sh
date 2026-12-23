#!/bin/sh
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/../../.." && pwd)
experiment="$root/research/experiments/bidirectional-core"
scratch=$(mktemp -d "${TMPDIR:-/tmp}/luca-bidirectional-XXXXXX")
trap 'rm -rf "$scratch"' EXIT HUP INT TERM
cmake -S "$root/src" -B "$scratch/build" -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build "$scratch/build" --parallel 2
"${CXX:-c++}" -std=c++23 -Wall -Wextra -Wpedantic -Werror -I "$root/src" \
  "$experiment/parse.cpp" "$scratch/build/luca/libluca.a" -o "$scratch/parse"
python3 "$experiment/verify.py" "$scratch/parse" "$scratch"
