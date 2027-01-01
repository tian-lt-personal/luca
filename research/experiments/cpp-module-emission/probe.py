#!/usr/bin/env python3
"""Probe the current Luca/Rocq boundary and handwritten C++ representations."""

import os
import re
import subprocess
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
LUCA = Path(os.environ.get("LUCA_BIN", ROOT / "src/b_/dev/cli/luca")).resolve()
CXX = os.environ.get("CXX", "g++")

SOURCES = {
    "Sample": r"""
inductive Decision : Type { Deny; Allow; }.
function decide(b: Bool) -> Decision =
  match b { False => Deny; True => Allow; }.
function permitted(d: Decision) -> Bool =
  match d { Deny => False; Allow => True; }.
test allowed = permitted(decide(True)).
theorem denied() : Eq(Decision, decide(False), Deny) = refl(Decision, Deny).
""",
    "Dependent": r"""
function Choice(b: Bool) -> Type =
  match b return Type { False => Nat; True => Bool; }.
function pick(b: Bool) -> Choice(b) =
  match b as x return Choice(x) { False => Zero; True => True; }.
function get_nat() -> Nat = pick(False).
function get_bool() -> Bool = pick(True).
test check_bool = get_bool.
theorem check_nat() : Eq(Nat, get_nat, Zero) = refl(Nat, Zero).
""",
    "Higher": r"""
function compose(f: Bool -> Bool, g: Bool -> Bool) -> Bool -> Bool =
  function (x: Bool) => f(g(x)).
function negate(b: Bool) -> Bool = match b { False => True; True => False; }.
function both(f: Bool -> Bool, b: Bool) -> Bool = f(f(b)).
test check = compose(negate, negate)(True).
test check_partial = both(negate)(True).
""",
    "ProofValues": r"""
inductive Flag : Prop { Witness; }.
inductive Holder : Type { Held(p: Flag); }.
function proof() -> Flag = Witness.
function use(h: Holder) -> Bool = match h { Held(p) => True; }.
test use_holder = use(Held(proof)).
""",
    "Equality": r"""
function cast(A: Type, B: Type, p: Eq(Type, A, B), x: A) -> B =
  match p in Eq(T) return T { refl => x; }.
function run() -> Bool = cast(Bool, Bool, refl(Type, Bool), True).
test casting = run.
""",
    "Existential": r"""
inductive Box : Type { Pack(A: Type, x: A); }.
function box() -> Box = let n: Nat = 42 in Pack(Nat, n).
""",
    "Bad": "function bad(x: Bool) -> Bool = Zero.\n",
    "FalseTest": "test must_pass = False.\n",
}

CPP = r"""
#include <cstddef>
#include <stdexcept>
#include <vector>

enum class Decision : unsigned char { Deny, Allow };

Decision decide(bool b) { return b ? Decision::Allow : Decision::Deny; }

bool checked_decision(Decision decision) {
  switch (decision) {
    case Decision::Deny: return false;
    case Decision::Allow: return true;
  }
  throw std::invalid_argument("invalid Decision");
}

unsigned long checked_index(unsigned long n, const std::vector<bool>& values) {
  if (n != values.size()) throw std::invalid_argument("invalid index");
  return n;
}

int main() {
  if (checked_decision(decide(false)) || !checked_decision(decide(true))) return 1;
  try {
    (void)checked_decision(static_cast<Decision>(2));
    return 2;
  } catch (const std::invalid_argument&) {}
  std::vector<bool> one{true};
  if (checked_index(1, one) != 1) return 3;
  try {
    (void)checked_index(2, one);
    return 4;
  } catch (const std::invalid_argument&) {}
}
"""


def run(args, cwd, expected=0):
    result = subprocess.run([str(arg) for arg in args], cwd=cwd, text=True, capture_output=True)
    if (result.returncode == 0) != (expected == 0):
        raise RuntimeError(f"unexpected status {result.returncode}: {args}\n{result.stdout}\n{result.stderr}")
    return result


def main():
    with tempfile.TemporaryDirectory(prefix="luca-cpp-module-") as directory:
        work = Path(directory)
        for name, source in SOURCES.items():
            (work / f"{name}.luca").write_text(source)
        ir = run([LUCA, "dump", "ir", work / "Bad.luca"], work).stdout
        if "name=bad" not in ir or "name=Zero" not in ir:
            raise RuntimeError("bad program did not lower as expected")
        for name in SOURCES:
            expected = 1 if name in {"Bad", "FalseTest"} else 0
            result = run([LUCA, "compile", work / f"{name}.luca", "-o", work / f"{name}.v"], work, expected)
            if expected and ("Error:" not in result.stderr or "Rocq could not check" not in result.stderr):
                raise RuntimeError(f"{name} failed before Rocq checking:\n{result.stderr}")
        print("Current Luca: enum sample, dependent result types, higher-order values, proof fields, equality transport and existential data accepted")
        print("Negative controls: ill-typed program lowers but fails Rocq; false source test fails")

        for name, roots in [("Dependent", "Dependent.pick Dependent.get_nat Dependent.get_bool"),
                            ("ProofValues", "ProofValues.use ProofValues.proof"),
                            ("Equality", "Equality.cast Equality.run")]:
            generated = (work / f"{name}.v").read_text()
            generated += ("\nFrom Stdlib Require Extraction.\nExtraction Language OCaml.\n"
                          f'Extraction "Extracted{name}.ml" {roots}.\n')
            (work / f"Extract{name}.v").write_text(generated)
            run(["rocq", "compile", "-q", f"Extract{name}.v"], work)
        dependent = (work / "ExtractedDependent.ml").read_text()
        proof = (work / "ExtractedProofValues.ml").read_text()
        equality = (work / "ExtractedEquality.ml").read_text()
        if ("Obj.magic" not in dependent or "Obj.magic" not in equality or
                not re.search(r"^\s*\|\s*Held\s*$", proof, re.MULTILINE)):
            raise RuntimeError("extraction output differs from the observed Rocq 9.3.1 behavior")
        print("Rocq OCaml extraction uses Obj.magic for the dependent result and equality transport; proof field is erased")

        (work / "native.cpp").write_text(CPP)
        run([CXX, "-std=c++23", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "native.cpp",
             "-o", "native"], work)
        run([work / "native"], work)
        print("Handwritten C++: invalid enum and vector index rejected")


if __name__ == "__main__":
    main()
