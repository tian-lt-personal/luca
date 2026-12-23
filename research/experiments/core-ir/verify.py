#!/usr/bin/env python3
"""Execute positive and negative controls for the research core-IR probe."""
import json
import os
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PARSER = Path(sys.argv[1]).resolve()
SCRATCH = Path(sys.argv[2]).resolve()
CXX = os.environ.get("CXX", "c++")
SOURCE = (HERE / "vector.luca").read_text()


def run(cmd, cwd=None, ok=True):
    result = subprocess.run(cmd, cwd=cwd, text=True, capture_output=True)
    if (result.returncode == 0) != ok:
        raise RuntimeError(f"unexpected exit {result.returncode}: {cmd}\n{result.stdout}\n{result.stderr}")
    return result


def translate(source, dest, fault=False, ok=True):
    cmd = [sys.executable, str(HERE / "compile.py"), str(PARSER), str(source), str(dest)]
    if fault:
        cmd.append("--fault-cpp")
    return run(cmd, ok=ok)


def check_rocq(target):
    meta = json.loads((target / "metadata.json").read_text())
    result = run(["rocq", "compile", "-q", "Generated.v"], cwd=target)
    if result.stdout.splitlines() != ["Closed under the global context"] * meta["roots"]:
        raise RuntimeError(f"unexpected assumptions output: {result.stdout!r}")
    run(["rocq", "check", "-silent", "Generated"], cwd=target)
    return meta


def nat(n, names):
    result = f"(@{names['Z']})"
    for _ in range(n):
        result = f"(@{names['S']} {result})"
    return result


def vector(length, mask, names):
    result = f"(@{names['Nil']} (@{names['Bit']}))"
    for i in range(length):
        bit = names["On" if mask & (1 << i) else "Off"]
        result = f"(@{names['Cons']} (@{names['Bit']}) {nat(i, names)} (@{bit}) {result})"
    return result


def build_observations(target, meta):
    n = meta["names"]
    lines = [f"""Require Import Generated.
Fixpoint decode_n (x : @{n['N']}) : nat :=
  match x with {n['Z']} => 0 | {n['S']} p => S (decode_n p) end.
Fixpoint encode (k : @{n['N']}) (xs : @{n['Vec']} (@{n['Bit']}) k) {{struct xs}} : nat :=
  match xs in {n['Vec']} _ z return nat with
  | {n['Nil']} _ => 1
  | {n['Cons']} _ m b tail =>
      (2 * encode m tail + match b with {n['Off']} => 0 | {n['On']} => 1 end)%nat
  end.
"""]
    for test in meta["tests"]:
        lines.append(f"Example {test}_passes : {test} = @{n['On']} := eq_refl.")
    for length in range(7):
        for mask in range(1 << length):
            idx, xs = nat(length, n), vector(length, mask, n)
            lines.append(f"Eval compute in (encode {idx} (@{n['flip']} {idx} {xs}), "
                         f"decode_n (@{n['exposed_index']} {idx} {xs})).")
    (target / "Observe.v").write_text("\n".join(lines) + "\n")


def build_native(target, meta):
    n, t = meta["names"], meta["tags"]
    tests = "\n".join(f'  if ({test}().tag != {t["On"]}) {{ std::cerr << "test failed: {test}\\n"; tests_ok = false; }}'
                      for test in meta["tests"])
    harness = f"""
Value make_nat(unsigned n) {{
  Value v{{{t['Z']}, {{}}}};
  while (n--) v = Value{{{t['S']}, {{v}}}};
  return v;
}}
unsigned decode_nat(const Value& n) {{
  if (n.tag == {t['Z']}) return 0;
  if (n.tag != {t['S']} || n.fields.size() != 1) throw std::runtime_error("bad Nat");
  return 1 + decode_nat(n.fields.at(0));
}}
Value make_vec(unsigned len, unsigned mask) {{
  Value v{{{t['Nil']}, {{}}}};
  for (unsigned i = 0; i < len; ++i)
    v = Value{{{t['Cons']}, {{make_nat(i), Value{{(mask & (1u << i)) ? {t['On']} : {t['Off']}, {{}}}}, v}}}};
  return v;
}}
unsigned encode(const Value& v) {{
  if (v.tag == {t['Nil']}) {{
    if (!v.fields.empty()) throw std::runtime_error("bad Nil");
    return 1;
  }}
  if (v.tag != {t['Cons']} || v.fields.size() != 3) throw std::runtime_error("bad Vec");
  const auto& b = v.fields.at(1);
  if ((b.tag != {t['On']} && b.tag != {t['Off']}) || !b.fields.empty()) throw std::runtime_error("bad Bit");
  return 2 * encode(v.fields.at(2)) + (b.tag == {t['On']});
}}
unsigned validate_vec(const Value& v) {{
  if (v.tag == {t['Nil']}) {{
    if (!v.fields.empty()) throw std::runtime_error("bad Nil");
    return 0;
  }}
  if (v.tag != {t['Cons']} || v.fields.size() != 3) throw std::runtime_error("bad Vec");
  unsigned length = validate_vec(v.fields.at(2));
  if (decode_nat(v.fields.at(0)) != length) throw std::runtime_error("bad index field");
  return 1 + length;
}}
int main() {{
  bool tests_ok = true;
{tests}
  for (unsigned len = 0; len <= 6; ++len) {{
    for (unsigned mask = 0; mask < (1u << len); ++mask) {{
      auto xs = make_vec(len, mask);
      if (validate_vec(xs) != len) throw std::runtime_error("bad constructed input");
      auto flipped = {n['flip']}(make_nat(len), xs);
      if (validate_vec(flipped) != len) throw std::runtime_error("bad output index");
      std::cout << len << ' ' << mask << ' ' << encode(flipped) << ' '
                << decode_nat({n['exposed_index']}(make_nat(len), xs)) << '\\n';
    }}
  }}
  // This native pair violates the dependent Vec index relation.
  auto invalid = make_vec(0, 0);
  if (decode_nat({n['exposed_index']}(make_nat(1), invalid)) != 1 || validate_vec(invalid) != 0)
    throw std::runtime_error("invalid-boundary control failed");
  return tests_ok ? 0 : 1;
}}
"""
    (target / "harness.cpp").write_text((target / "generated.cpp").read_text() + harness)
    run([CXX, "-std=c++23", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-O2",
         str(target / "harness.cpp"), "-o", str(target / "native")])


def observations(target, meta, allow_mismatch=False):
    build_observations(target, meta)
    rocq = run(["rocq", "compile", "-q", "Observe.v"], cwd=target)
    values = [(int(a), int(b)) for a, b in re.findall(
        r"=\s*\(\s*(\d+)\s*,\s*(\d+)\s*\)\s*:\s*nat\s*\*\s*nat", rocq.stdout)]
    run(["rocq", "check", "-silent", "Observe"], cwd=target)
    build_native(target, meta)
    native = run([str(target / "native")], ok=not allow_mismatch)
    if allow_mismatch and "test failed:" not in native.stderr:
        raise RuntimeError(f"fault did not fail a named test: {native.stderr}")
    rows = [tuple(map(int, row.split())) for row in native.stdout.splitlines()]
    if len(values) != 127 or len(rows) != 127:
        raise RuntimeError(f"expected 127 observations, got {len(values)} Rocq and {len(rows)} C++")
    mismatches = []
    for (length, mask, cpp_value, cpp_index), (rocq_value, rocq_index) in zip(rows, values, strict=True):
        expected = 1
        for i in range(length):
            expected = 2 * expected + (not bool(mask & (1 << i)))
        if (rocq_value, rocq_index) != (expected, length):
            raise RuntimeError(f"Rocq disagreed with independent oracle: {(length, mask, rocq_value, rocq_index, expected)}")
        if (cpp_value, cpp_index) != (expected, length):
            mismatches.append((length, mask, cpp_value, expected))
    if mismatches and not allow_mismatch:
        raise RuntimeError(f"C++ disagreed: {mismatches[:3]}")
    return mismatches


def mutate(old, new):
    if SOURCE.count(old) != 1:
        raise RuntimeError(f"mutation target appears {SOURCE.count(old)} times: {old!r}")
    return SOURCE.replace(old, new, 1)


def rejected_rocq(name, old, new, error_text):
    path, target = SCRATCH / f"{name}.luca", SCRATCH / name
    path.write_text(mutate(old, new))
    translate(path, target)
    result = run(["rocq", "compile", "-q", "Generated.v"], cwd=target, ok=False)
    if "Error:" not in result.stderr or error_text not in result.stderr:
        raise RuntimeError(f"wrong failure for {name}: {result.stderr}")
    print(f"Rocq rejected {name}")


def rejected_resolver(name, old, new, error_text):
    path, target = SCRATCH / f"{name}.luca", SCRATCH / name
    path.write_text(mutate(old, new))
    result = translate(path, target, ok=False)
    if error_text not in result.stderr:
        raise RuntimeError(f"wrong failure for {name}: {result.stderr}")
    print(f"resolver rejected {name}")


def main():
    probe = SCRATCH / "semantics.v"
    probe.write_text((HERE / "semantics.v").read_text())
    out = run(["rocq", "compile", "-q", probe.name], cwd=SCRATCH).stdout
    if out.splitlines() != ["Closed under the global context"] * 2:
        raise RuntimeError(f"unexpected semantics probe assumptions: {out!r}")
    run(["rocq", "check", "-silent", "semantics"], cwd=SCRATCH)
    print("separate Rocq probes: theorem/data, opacity, equality transport, Prop elimination and universes")

    target = SCRATCH / "good"
    translate(HERE / "vector.luca", target)
    if (target / "generated.cpp").read_bytes() != (HERE / "generated.cpp").read_bytes():
        raise RuntimeError("generated.cpp differs from the retained output; regenerate it from vector.luca")
    print("retained generated.cpp matches the current generator output")
    meta = check_rocq(target)
    inspect = target / "Inspect.v"
    inspect.write_text("Require Import Generated.\nSet Printing Universes.\nPrint " + meta["names"]["Vec"] + ".\n")
    printed = run(["rocq", "compile", "-q", inspect.name], cwd=target).stdout
    if "Type@{" not in printed or "max(Set," not in printed:
        raise RuntimeError(f"universe information was not shown as expected: {printed}")
    print("Rocq elaborated the candidate's unannotated Type into explicit universe information")
    observations(target, meta)
    print("parsed indexed source: 3 proofs and all 9 executable/proof/test roots closed; kernel recheck passed")
    print("127 vectors of length 0..6: Rocq, C++, and independent oracle agree; 2 tests pass")
    print("native boundary control: mismatched index/vector pair is constructible and observable")

    rejected_rocq("bad_proof", "refl(Vec(Bit, Z), Nil(Bit)).",
                  "refl(Vec(Bit, S(Z)), Cons(Bit, Z, Off, Nil(Bit))).", "eq_refl")
    if (target / "generated.cpp").read_bytes() != (SCRATCH / "bad_proof" / "generated.cpp").read_bytes():
        raise RuntimeError("proof-only mutation changed the generated C++")
    print("bad proof still emitted identical C++ before checking: the prototype is not a verification gate")
    rejected_rocq("bad_shared_function", "Off => On; On => Off;", "Off => Off; On => Off;", "f_equal")
    rejected_rocq("bad_index", "exposed_index(S(Z), Cons(Bit, Z, On, Nil(Bit)))",
                  "exposed_index(S(Z), Nil(Bit))", "expected to have type")
    rejected_rocq("bad_decreases", "Vec(Bit, n) decreases xs =", "Vec(Bit, n) decreases n =", "Recursive definition")
    rejected_rocq("bad_motive", "in Vec(k) return Vec(Bit, k)", "in Vec(k) return Vec(Bit, n)", "expected to have type")
    rejected_resolver("motive_scope", "Nil => Nil(Bit);", "Nil => ys;", "unbound name: ys")

    fault = SCRATCH / "bad_cpp"
    translate(HERE / "vector.luca", fault, fault=True)
    for artifact in ("candidate.json", "Generated.v", "metadata.json"):
        if (target / artifact).read_bytes() != (fault / artifact).read_bytes():
            raise RuntimeError(f"backend-only mutation changed {artifact}")
    check_rocq(fault)
    mismatches = observations(fault, meta, allow_mismatch=True)
    if not mismatches:
        raise RuntimeError("C++-only fault escaped differential comparison")
    print(f"C++-only fault: candidate/Rocq unchanged and Rocq accepted; a test failed and {len(mismatches)} observations differ")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
