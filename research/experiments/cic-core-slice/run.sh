#!/bin/sh
set -eu

experiment_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/luca-cic-slice-XXXXXX")
trap 'rm -rf "$scratch"' EXIT HUP INT TERM

python3 "$experiment_dir/recognize.py" "$experiment_dir/example.luca"
sed 's/inductive Nat : Type/inductive Nat Type/' "$experiment_dir/example.luca" > "$scratch/bad.luca"
if python3 "$experiment_dir/recognize.py" "$scratch/bad.luca" > "$scratch/bad-parse.log" 2>&1; then
  echo 'invalid grammar was accepted' >&2
  exit 1
fi
echo 'invalid grammar rejected'

cp "$experiment_dir/reference.v" "$experiment_dir/assumption.v" "$scratch/"
(
  cd "$scratch"
  rocq compile -q reference.v > reference.log
  rocq check -silent reference
  printf '%s\n' 'Closed under the global context' 'Closed under the global context' \
    'Closed under the global context' 'Closed under the global context' > expected.log
  if ! cmp -s expected.log reference.log; then
    cat reference.log >&2
    echo 'unexpected theorem assumptions' >&2
    exit 1
  fi
  echo 'Rocq checked four assumption-free results and six expected rejections'

  sed 's/Cons Bool m (negate b) (flip m tail)/Cons Bool m BFalse (flip m tail)/' reference.v > bad.v
  if cmp -s reference.v bad.v; then
    echo 'shared-definition mutation did not apply' >&2
    exit 1
  fi
  if rocq compile -q bad.v > bad.log 2>&1; then
    echo 'incorrect shared definition was accepted' >&2
    exit 1
  fi
  echo 'incorrect shared definition rejected by Rocq'

  rocq compile -q assumption.v > assumption.log
  if ! grep -q '^assumed :' assumption.log; then
    cat assumption.log >&2
    echo 'indirect assumption was not reported' >&2
    exit 1
  fi
  echo 'indirect assumption reported'
)

"${CXX:-c++}" -std=c++23 -Wall -Wextra -Wpedantic -Werror -O2 \
  "$experiment_dir/runtime.cpp" -o "$scratch/runtime"
"$scratch/runtime"

"${CXX:-c++}" -std=c++23 -Wall -Wextra -Wpedantic -Werror -O2 -DLUCA_BROKEN_CPP \
  "$experiment_dir/runtime.cpp" -o "$scratch/bad-runtime"
if "$scratch/bad-runtime" > "$scratch/bad-runtime.log" 2>&1; then
  echo 'incorrect C++ was accepted by the runtime tests' >&2
  exit 1
fi
echo 'incorrect C++ detected by the runtime tests'
