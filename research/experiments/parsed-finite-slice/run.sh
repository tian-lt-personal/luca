#!/bin/sh
set -eu

experiment=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$experiment/../../.." && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/luca-parsed-finite-XXXXXX")
trap 'rm -rf "$scratch"' EXIT HUP INT TERM

cmake -S "$root/src" -B "$scratch/build" -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build "$scratch/build" --parallel 2
"${CXX:-c++}" -std=c++23 -Wall -Wextra -Wpedantic -Werror -I "$root/src" \
  "$experiment/parse.cpp" "$scratch/build/luca/libluca.a" -o "$scratch/parse"
python3 "$experiment/verify.py" "$scratch/parse" "$scratch"
