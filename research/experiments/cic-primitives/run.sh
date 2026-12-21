#!/bin/sh
set -eu

experiment_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/luca-cic-primitives-XXXXXX")
trap 'rm -rf "$scratch"' EXIT HUP INT TERM

cp "$experiment_dir/reference.v" "$scratch/"
(
  cd "$scratch"
  rocq compile -q reference.v > assumptions.log
  rocq check -silent reference
  printf '%s\n' 'Closed under the global context' 'Closed under the global context' \
    'Closed under the global context' > expected.log
  if ! cmp -s expected.log assumptions.log; then
    cat assumptions.log >&2
    printf '%s\n' 'unexpected proof assumptions' >&2
    exit 1
  fi
)
printf '%s\n' 'Rocq checked primitive examples, expected rejections, and assumptions'

"${CXX:-c++}" -std=c++23 -Wall -Wextra -Wpedantic -Werror \
  "$experiment_dir/native.cpp" -o "$scratch/native"
"$scratch/native"
printf '%s\n' 'C++ byte and embedded-NUL observations passed'
