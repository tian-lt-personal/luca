#!/bin/sh
set -eu

experiment_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/luca-rocq-stdlib-XXXXXX")
trap 'rm -rf "$scratch"' EXIT HUP INT TERM

cp "$experiment_dir/logical.v" "$experiment_dir/machine.v" "$experiment_dir/axioms.v" "$scratch/"
(
  cd "$scratch"
  rocq compile -q logical.v > logical.log
  printf '%s\n' 'Closed under the global context' 'Closed under the global context' \
    'Closed under the global context' 'Closed under the global context' \
    'Closed under the global context' 'Closed under the global context' \
    'Closed under the global context' 'Closed under the global context' > expected.log
  if ! cmp -s expected.log logical.log; then
    cat logical.log >&2
    printf '%s\n' 'unexpected assumptions in inductive-library facts' >&2
    exit 1
  fi

  rocq compile -q machine.v > machine.log
  rocq compile -q axioms.v > axioms.log
  rocq check -silent logical machine axioms

  grep -Fq 'PrimInt63.add : int -> int -> int' machine.log
  grep -Fq 'length : string -> int' machine.log
  grep -Fq 'eqb : float -> float -> bool' machine.log
  if grep -Fq 'add_spec :' machine.log; then
    printf '%s\n' 'unexpected library axiom in concrete primitive proof' >&2
    exit 1
  fi
  grep -Fq 'add_spec :' axioms.log
  grep -Fq 'of_to_Z :' axioms.log
  grep -Fq 'length_spec :' axioms.log

  printf '%s\n' 'Inductive-library facts are closed under the global context'
  printf '%s\n' 'Concrete primitive proofs report kernel primitive declarations:'
  cat machine.log
  printf '%s\n' 'Generic library laws additionally report explicit axioms:'
  cat axioms.log
)

"${CXX:-c++}" -std=c++23 -Wall -Wextra -Wpedantic -Werror \
  "$experiment_dir/native.cpp" -o "$scratch/native"
"$scratch/native"
printf '%s\n' 'C++ width and wrapping comparisons passed'
