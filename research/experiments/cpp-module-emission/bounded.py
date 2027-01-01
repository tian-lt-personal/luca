#!/usr/bin/env python3
"""Compare bounded Rocq integers, handwritten C++, and a Python oracle."""

import itertools
import os
import random
import subprocess
import tempfile
from pathlib import Path


HERE = Path(__file__).resolve().parent
CXX = os.environ.get("CXX", "g++")
OPS = ("checked_add", "checked_sub", "checked_mul", "checked_div", "checked_rem",
       "wrap_add", "wrap_sub", "wrap_mul")


def run(args, cwd, **kwargs):
    result = subprocess.run([str(arg) for arg in args], cwd=cwd, text=True, capture_output=True, **kwargs)
    if result.returncode:
        raise RuntimeError(f"failed ({result.returncode}): {args}\n{result.stdout}\n{result.stderr}")
    return result


def expected(width, op, a, b):
    half = 1 << (width - 1)
    minimum, maximum = -half, half - 1
    if op.endswith("add"):
        value = a + b
    elif op.endswith("sub"):
        value = a - b
    elif op.endswith("mul"):
        value = a * b
    else:
        if b == 0 or (a == minimum and b == -1):
            return None
        quotient = abs(a) // abs(b)
        if (a < 0) != (b < 0):
            quotient = -quotient
        value = quotient if op == "checked_div" else a - b * quotient
    if op.startswith("wrap_"):
        return (value + half) % (2 * half) - half
    return value if minimum <= value <= maximum else None


def boundaries(width):
    half = 1 << (width - 1)
    values = [-half, -half + 1, -3, -2, -1, 0, 1, 2, 3, half - 2, half - 1]
    return list(itertools.product(values, repeat=2))


def random_pairs(width, count):
    randomizer = random.Random(34256 + width)
    half = 1 << (width - 1)
    return [(randomizer.randrange(-half, half), randomizer.randrange(-half, half)) for _ in range(count)]


def observations():
    for width in (8, 32, 64):
        pairs = boundaries(width) + random_pairs(width, 20)
        for a, b in pairs:
            for op in OPS:
                yield width, op, a, b, expected(width, op, a, b)


def main():
    with tempfile.TemporaryDirectory(prefix="luca-bounded-integers-") as directory:
        work = Path(directory)
        (work / "Bounded.v").write_text((HERE / "Bounded.v").read_text())
        assumptions = run(["rocq", "compile", "-q", "Bounded.v"], work).stdout
        if "Closed under the global context" not in assumptions:
            raise RuntimeError(f"unexpected wrap lemma assumptions: {assumptions}")
        run(["rocq", "check", "-silent", "Bounded"], work)

        goals = ["From Stdlib Require Import ZArith.\nRequire Import Bounded.\nOpen Scope Z_scope.\n"]
        rocq_count = 0
        for width, op, a, b, value in observations():
            result = "None" if value is None else f"Some ({value})"
            goals.append(f"Goal observe half{width} half{width}_positive {op} ({a}) ({b}) = {result}.\n"
                         "Proof. vm_compute. reflexivity. Qed.\n")
            rocq_count += 1
        for width in (8, 32, 64):
            half = 1 << (width - 1)
            goals.append(f"Goal option_map (@proj1_sig Z _) (try_signed half{width} ({half})) = None. "
                         "Proof. vm_compute. reflexivity. Qed.\n")
            goals.append(f"Goal option_map (@proj1_sig Z _) (try_signed half{width} ({-half - 1})) = None. "
                         "Proof. vm_compute. reflexivity. Qed.\n")
        (work / "Observations.v").write_text("".join(goals))
        run(["rocq", "compile", "-q", "Observations.v"], work)
        run(["rocq", "check", "-silent", "Observations"], work)

        (work / "Extract.v").write_text(
            'From Stdlib Require Extraction.\nRequire Import Bounded.\nExtraction Language OCaml.\n'
            'Extraction "ExtractedBounded.ml" guarded_add.\n')
        run(["rocq", "compile", "-q", "Extract.v"], work)
        extracted = (work / "ExtractedBounded.ml").read_text()
        if "type signed = z" not in extracted or "let guarded_add _ =\n  Z.add" not in extracted:
            raise RuntimeError("Rocq extraction differs from the observed Rocq 9.3.1 output")

        run([CXX, "-std=c++23", "-O1", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
             "-fsanitize=undefined", "-fsanitize-undefined-trap-on-error", "-fno-sanitize-recover=all",
             HERE / "bounded.cpp", "-o", work / "bounded"], work)
        input_lines, expected_lines = [], []

        def append(width, a, b):
            for op in OPS:
                input_lines.append(f"{width} {op} {a} {b}\n")
                value = expected(width, op, a, b)
                expected_lines.append("none" if value is None else str(value))

        for a in range(-128, 128):
            for b in range(-128, 128):
                append(8, a, b)
        for width in (32, 64):
            for a, b in boundaries(width) + random_pairs(width, 512):
                append(width, a, b)
        actual = run([work / "bounded"], work, input="".join(input_lines)).stdout.splitlines()
        if len(actual) != len(expected_lines):
            raise RuntimeError(f"native observation count: expected {len(expected_lines)}, got {len(actual)}")
        for index, (got, want) in enumerate(zip(actual, expected_lines)):
            if got != want:
                raise RuntimeError(f"native mismatch: {input_lines[index].strip()}: expected {want}, got {got}")

        print(f"Rocq: {rocq_count} checked/wrapping observations and 6 out-of-range rejections; wrap bound has no assumptions")
        print("Extraction: bounded values remain Rocq Z values in OCaml; the proof precondition is erased")
        print(f"C++: {len(actual)} observations agree with Python, including all 8-bit operand pairs; GCC undefined-behavior traps enabled")


if __name__ == "__main__":
    main()
