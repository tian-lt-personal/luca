#!/bin/sh
set -eu

experiment_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/luca-app-store-XXXXXX")
trap 'rm -rf "$scratch"' EXIT HUP INT TERM

python3 "$experiment_dir/generate.py" "$scratch/good"
if ! cmp -s "$experiment_dir/example.luca" "$scratch/good/example.luca"; then
  echo 'example.luca differs from the experimental model' >&2
  exit 1
fi
python3 "$experiment_dir/../cic-core-slice/recognize.py" "$scratch/good/example.luca"

(
  cd "$scratch/good"
  rocq compile -q generated.v > rocq.log
  rocq check -silent generated
  printf '%s\n' 'Closed under the global context' 'Closed under the global context' \
    'Closed under the global context' 'Closed under the global context' \
    'Closed under the global context' 'Closed under the global context' \
    'Closed under the global context' > expected.log
  if ! cmp -s expected.log rocq.log; then
    cat rocq.log >&2
    echo 'unexpected theorem assumptions' >&2
    exit 1
  fi
  echo 'Rocq checked seven assumption-free results and rejected two invalid proofs'
)

python3 "$experiment_dir/generate.py" "$scratch/bad-core" --bad-core
if rocq compile -q "$scratch/bad-core/generated.v" > "$scratch/bad-core.log" 2>&1; then
  echo 'incorrect shared transition was accepted by Rocq' >&2
  exit 1
fi
if ! grep -q 'expected_launch Installed PrimaryPressed' "$scratch/bad-core.log"; then
  cat "$scratch/bad-core.log" >&2
  echo 'shared transition failed for an unexpected reason' >&2
  exit 1
fi
echo 'incorrect shared transition rejected by Rocq'

"${CXX:-c++}" -std=c++23 -Wall -Wextra -Wpedantic -Werror -O2 -I "$scratch/good" \
  "$experiment_dir/runtime.cpp" -o "$scratch/runtime"
"$scratch/runtime"
python3 "$experiment_dir/differential.py" "$scratch/good" "$scratch/runtime"

python3 "$experiment_dir/generate.py" "$scratch/bad-cpp" --bad-cpp
if ! cmp -s "$scratch/good/generated.v" "$scratch/bad-cpp/generated.v"; then
  echo 'C++ mutation unexpectedly changed the Rocq artifact' >&2
  exit 1
fi
"${CXX:-c++}" -std=c++23 -Wall -Wextra -Wpedantic -Werror -O2 -I "$scratch/bad-cpp" \
  "$experiment_dir/runtime.cpp" -o "$scratch/bad-runtime"
if "$scratch/bad-runtime" > "$scratch/bad-runtime.log" 2>&1; then
  echo 'incorrect C++ was accepted by the runtime tests' >&2
  exit 1
fi
if ! grep -q 'transition mismatch' "$scratch/bad-runtime.log"; then
  cat "$scratch/bad-runtime.log" >&2
  echo 'incorrect C++ failed for an unexpected reason' >&2
  exit 1
fi
echo 'incorrect C++ detected by the runtime tests'
if python3 "$experiment_dir/differential.py" "$scratch/good" "$scratch/bad-runtime" > "$scratch/bad-diff.log" 2>&1; then
  echo 'incorrect C++ agreed with the Rocq observations' >&2
  exit 1
fi
if ! grep -q 'Rocq/C++ mismatch' "$scratch/bad-diff.log"; then
  cat "$scratch/bad-diff.log" >&2
  echo 'differential check failed for an unexpected reason' >&2
  exit 1
fi
echo 'incorrect C++ detected by the Rocq/C++ comparison'
