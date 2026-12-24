#!/usr/bin/env python3
"""Check actual IR output against Rocq and an independent finite oracle."""
import itertools
import json
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
from generate import CPP_FLAGS, Environment

HERE = Path(__file__).resolve().parent
EMIT, OUT = map(Path, sys.argv[1:3])
SOURCE = (HERE / "example.luca").read_text()
NAME_SOURCE = (HERE / "names.luca").read_text()
ENV = Environment(EMIT, OUT / "name-probes")


def run(command, cwd=OUT, ok=True):
    result = subprocess.run([str(x) for x in command], cwd=cwd, text=True, capture_output=True)
    if (result.returncode == 0) != ok:
        raise RuntimeError(f"unexpected status {result.returncode}: {command}\n{result.stdout}\n{result.stderr}")
    return result


def emit(source, directory, ok=True, environment=ENV):
    directory.mkdir(parents=True, exist_ok=True)
    src = directory / "input.luca"
    src.write_text(source)
    result = environment.generate(src, directory)
    if (result.returncode == 0) != ok:
        raise RuntimeError(f"unexpected emit status {result.returncode}: {directory}\n{result.stdout}\n{result.stderr}")
    return result


def read_names(directory):
    meta, globals_, locals_ = {}, {}, []
    for line in (directory / "names.txt").read_text().splitlines():
        parts = line.split()
        if parts[0] == "meta":
            meta[parts[1]] = parts[2]
        else:
            kind, ident, source, rocq, cpp = parts
            row = {"id": ident, "source": source, "rocq": rocq, "cpp": cpp}
            if kind == "global":
                globals_[source] = row
            else:
                locals_.append(row)
    return meta, globals_, locals_


def compile_rocq(directory, ok=True):
    return run(["rocq", "compile", "-q", "Generated.v"], cwd=directory, ok=ok)


emit(SOURCE, OUT)
meta, names, local_names = read_names(OUT)
if (HERE / "environment.json").exists() and json.loads((HERE / "environment.json").read_text()) == ENV.metadata:
    for artifact in ("Generated.v", "generated.cpp", "names.txt"):
        if (OUT / artifact).read_text() != (HERE / artifact).read_text():
            raise RuntimeError(f"generated {artifact} differs from the retained snapshot")
else:
    print("Target environment differs from snapshot; verifying newly generated outputs")
roots = sum(line.startswith("Print Assumptions") for line in (OUT / "Generated.v").read_text().splitlines())
checked = compile_rocq(OUT)
if checked.stdout.splitlines() != ["Closed under the global context"] * roots:
    raise RuntimeError(f"unexpected assumptions report: {checked.stdout}")
run(["rocq", "check", "-silent", "Generated"])


def rcall(name, *args):
    return f"(@{meta['rocq_module']}.{names[name]['rocq']} {' '.join(args)})"


def cn(name, *args):
    return f"{names[name]['cpp']}({', '.join(args)})"


def rn(n):
    return f"({n}%nat)"


def rz(n):
    return f"(({n})%Z)"


def cv(n, kind):
    return f'{kind}("{n}")'


def rvec(n, mask):
    value = rcall("Nil", "bool")
    for i in range(n):
        value = rcall("Cons", "bool", rn(i), "true" if mask & (1 << i) else "false", value)
    return value


def quot(a, b):
    if not b:
        return 0
    return (abs(a) // abs(b)) * (-1 if (a < 0) != (b < 0) else 1)


# Each observation is separately asserted in Rocq and compared with Python in C++.
observations = []

def observe(rocq, expected_rocq, cpp, expected, kind):
    observations.append((rocq, expected_rocq, cpp, str(expected), kind))


for b in (False, True):
    observe(rcall("negate", str(b).lower()), str(not b).lower(), cn("negate", f"truth({str(b).lower()})"),
            int(not b), "bool")
    observe(rcall("identity", "bool", str(b).lower()), str(b).lower(), cn("identity", f"truth({str(b).lower()})"),
            int(b), "bool")

for n in range(21):
    observe(rcall("twice", rn(n)), rn(2 * n), cn("twice", cv(n, "nat")), 2 * n, "nat")

for length in range(7):
    for mask in range(1 << length):
        inverted = mask ^ ((1 << length) - 1)
        rocq_vector = rvec(length, mask)
        cpp_vector = f"vector({length}, {mask})"
        bits = ''.join('1' if inverted & (1 << i) else '0' for i in reversed(range(length)))
        observe(rcall("flip", rn(length), rocq_vector), rvec(length, inverted),
                cn("flip", cv(length, "nat"), cpp_vector), bits, "vec")
        observe(rcall("exposed_index", rn(length), rocq_vector), rn(length),
                cn("exposed_index", cv(length, "nat"), cpp_vector), length, "nat")

for a, b in itertools.product(range(6), repeat=2):
    for name, value in (("nat_calc", max(a - b, 0) + a * b),
                        ("nat_div", a // b if b else 0),
                        ("nat_rem", a % b if b else a)):
        observe(rcall(name, rn(a), rn(b)), rn(value), cn(name, cv(a, "nat"), cv(b, "nat")), value, "nat")

for a, b in itertools.product(range(-5, 6), range(-4, 5)):
    q = quot(a, b)
    for name, value in (("z_calc", -(a * b) + a - b), ("z_div", q), ("z_rem", a - b * q)):
        observe(rcall(name, rz(a), rz(b)), rz(value), cn(name, cv(a, "z"), cv(b, "z")), value, "z")

for a, b in ((10**80 + 12345, -7), (-(10**80 + 12345), 7), (-(10**80), 0)):
    q = quot(a, b)
    for name, value in (("z_calc", -(a * b) + a - b), ("z_div", q), ("z_rem", a - b * q)):
        observe(rcall(name, rz(a), rz(b)), rz(value), cn(name, cv(a, "z"), cv(b, "z")), value, "z")

for name in ("check_negate", "check_identity", "check_vector"):
    observe(f"{meta['rocq_module']}.{names[name]['rocq']}", "true", cn(name), 1, "bool")

rocq_lines = ["From Stdlib Require Import Arith Bool ZArith.", "Require Import Generated."]
for i, (actual, expected, _, _, _) in enumerate(observations):
    rocq_lines.append(f"Example observation_{i} : {actual} = {expected} := eq_refl.")
(OUT / "Observe.v").write_text('\n'.join(rocq_lines) + '\n')
run(["rocq", "compile", "-q", "Observe.v"])

harness = f'''#include "generated.cpp"
#include <iostream>
using namespace {meta['cpp_namespace']};
using namespace {meta['cpp_namespace']}::{meta['cpp_runtime']};
V nat(const char* s) {{ return number(nat_tag, std::string(s)); }}
V z(const char* s) {{ return number(z_tag, std::string(s)); }}
V vector(unsigned n, unsigned mask) {{
  V v = {cn("Nil")};
  for (unsigned i = 0; i < n; ++i)
    v = {cn("Cons", 'nat(std::to_string(i).c_str())', 'truth((mask & (1u << i)) != 0)', 'v')};
  return v;
}}
std::string bits(const V& v) {{
  if (v.tag == {int(names['Nil']['id'][1:])} && v.fields.empty()) return "";
  if (v.tag != {int(names['Cons']['id'][1:])} || v.fields.size() != 3 ||
      v.fields[0].tag != nat_tag || v.fields[1].tag != bool_tag ||
      (v.fields[1].n != 0 && v.fields[1].n != 1))
    throw std::runtime_error("invalid vector representation");
  auto rest = bits(v.fields[2]);
  if (v.fields[0].n != rest.size()) throw std::runtime_error("inconsistent vector index");
  return (v.fields[1].n == 1 ? "1" : "0") + rest;
}}
void show(const V& v, int tag) {{
  if (v.tag != tag) throw std::runtime_error("unexpected result type");
  std::cout << v.n << '\\n';
}}
int main() {{
'''
for _, _, cpp, _, kind in observations:
    if kind == "vec":
        harness += f"  std::cout << bits({cpp}) << '\\n';\n"
    else:
        tag = {"nat": "nat_tag", "z": "z_tag", "bool": "bool_tag"}[kind]
        harness += f"  show({cpp}, {tag});\n"
harness += "}\n"
(OUT / "harness.cpp").write_text(harness)
run(["g++", "-std=c++23", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "harness.cpp", "-lgmpxx", "-lgmp", "-o", "native"])
result = run([OUT / "native"])
expected = [o[3] for o in observations]
if result.stdout.splitlines() != expected:
    for i, (got, want) in enumerate(itertools.zip_longest(result.stdout.splitlines(), expected)):
        if got != want:
            raise RuntimeError(f"native observation {i}: got {got!r}, expected {want!r}")

# Negative controls separate IR lowering, Rocq checking, source tests and native agreement.
for name, before, after, diagnostic in (
    ("bad-proof", "False => refl(Bool, False);", "False => refl(Bool, True);", "eq_refl"),
    ("bad-recursion", "Succ(Succ(twice(p)))", "Succ(Succ(twice(n)))", "Recursive call"),
    ("bad-type", "function negate(b: Bool) -> Bool =", "function negate(b: Bool) -> Nat =", "has type"),
):
    if SOURCE.count(before) != 1:
        raise RuntimeError(f"bad negative-control substitution: {name}")
    directory = OUT / name
    emit(SOURCE.replace(before, after), directory)
    if diagnostic not in compile_rocq(directory, ok=False).stderr:
        raise RuntimeError(f"wrong Rocq failure for {name}")

bad_test = OUT / "bad-test"
emit(SOURCE.replace("test check_negate = negate(False).", "test check_negate = negate(True)."), bad_test)
compile_rocq(bad_test)
(bad_test / "Observe.v").write_text((OUT / "Observe.v").read_text())
run(["rocq", "compile", "-q", "Observe.v"], cwd=bad_test, ok=False)

for name, source, diagnostic in (
    ("higher-order", "function apply(f: Bool -> Bool, x: Bool) -> Bool = f(x).", "higher-order application"),
    ("unresolved-number", "test unresolved = 1 + 2.", "unresolved numeric type"),
):
    if diagnostic not in emit(source, OUT / name, ok=False).stderr:
        raise RuntimeError(f"wrong emitter failure for {name}")

mutant = OUT / "native-mutant"
mutant.mkdir(exist_ok=True)
cpp = (OUT / "generated.cpp").read_text()
before = "return {bool_tag, b ? 1 : 0, {}};"
after = "return {bool_tag, b ? 0 : 1, {}};"
if cpp.count(before) != 1:
    raise RuntimeError("bad native fault injection")
(mutant / "generated.cpp").write_text(cpp.replace(before, after))
(mutant / "harness.cpp").write_text(harness)
run(["g++", "-std=c++23", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "harness.cpp", "-lgmpxx", "-lgmp", "-o", "native"], cwd=mutant)
mutated = subprocess.run([str(mutant / "native")], text=True, capture_output=True)
if mutated.returncode == 0 and mutated.stdout.splitlines() == expected:
    raise RuntimeError("native-only mutation was not detected")


# The dynamic native ABI does not enforce the dependent index. Demonstrate the gap.
invalid_vector = rvec(1, 1)
(OUT / "BadIndex.v").write_text(
    f"From Stdlib Require Import Arith Bool.\nRequire Import Generated.\n"
    f"Definition bad := {rcall('flip', rn(2), invalid_vector)}.\n")
if "expected to have type" not in run(["rocq", "compile", "-q", "BadIndex.v"], ok=False).stderr:
    raise RuntimeError("bad-index failure did not report a type mismatch")
index_harness = f'''#include "generated.cpp"
using namespace {meta['cpp_namespace']};
using namespace {meta['cpp_namespace']}::{meta['cpp_runtime']};
int main() {{
  V one = {cn("Cons", 'number(nat_tag, std::string("0"))', 'truth(true)', cn("Nil"))};
  V result = {cn("flip", 'number(nat_tag, std::string("2"))', 'one')};
  return result.tag == {int(names["Cons"]["id"][1:])} ? 0 : 1;
}}
'''
(OUT / "bad_index.cpp").write_text(index_harness)
run(["g++", "-std=c++23", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "bad_index.cpp", "-lgmpxx", "-lgmp", "-o", "bad_index"])
run([OUT / "bad_index"])
print("Boundary probe: Rocq rejects an inconsistent index that the native ABI accepts")

print(f"Rocq rechecked {roots} source definitions and checked {len(observations)} observations; {roots} roots have closed assumptions")
print(f"GCC/C++ agreed with the oracle on {len(observations)} observations, including 127 indexed vectors")
print("Negative controls: bad proof, recursion, type, test, unsupported forms and native-only mutation detected")

# Exercise name allocation against the real IR, in both generated languages.
collision_dir = OUT / "name-collisions"
emit(NAME_SOURCE, collision_dir)
if (HERE / "environment.json").exists() and json.loads((HERE / "environment.json").read_text()) == ENV.metadata:
    for artifact in ("Generated.v", "generated.cpp", "names.txt"):
        if (collision_dir / artifact).read_text() != (HERE / "collisions" / artifact).read_text():
            raise RuntimeError(f"name-collision {artifact} differs from the retained snapshot")
nmeta, nglobals, nlocals = read_names(collision_dir)
for name in ("class_luca", "fix_luca", "V", "number", "truth", "Luca", "Generated", "luca_runtime",
             "luca_match", "std", "Corelib", "eq", "import", "_entry"):
    if nglobals[name]["rocq"] != name or nglobals[name]["cpp"] != name:
        raise RuntimeError(f"usable source global was not preserved: {name}: {nglobals[name]}")
if nglobals["class"]["rocq"] != "class" or nglobals["class"]["cpp"] != "class_luca_1":
    raise RuntimeError("C++ keyword fallback stole a valid global")
if nglobals["fix"]["rocq"] != "fix_luca_1" or nglobals["fix"]["cpp"] != "fix":
    raise RuntimeError("Rocq keyword fallback or source-global reservation failed")
if nglobals["cofix"]["rocq"] != "cofix_luca_1" or not any(
        r["source"] == "cofix_luca_1" and r["rocq"] != nglobals["cofix"]["rocq"] for r in nlocals):
    raise RuntimeError("unqualified Rocq inductive self-reference was captured")
if "EOF" in ENV.macros and nglobals["EOF"]["cpp"] == "EOF":
    raise RuntimeError("C++ header macro was not avoided")
if nglobals["bool"]["rocq"] != "bool" or nglobals["bool"]["cpp"] == "bool":
    raise RuntimeError("target keyword should be handled independently")
if nglobals["two__under"]["cpp"] == "two__under":
    raise RuntimeError("C++ reserved double underscore was not avoided")
if not any(r["source"] == "_" and r["rocq"] != "_" and r["cpp"] == "_" for r in nlocals):
    raise RuntimeError("underscore was not handled separately for each target")
if not any(r["source"] == "_Var" and r["cpp"] != "_Var" for r in nlocals):
    raise RuntimeError("reserved local spelling was not avoided")
if not any(r["source"] == "fix_luca_1" and r["rocq"] != nglobals["fix"]["rocq"] and r["cpp"] == "fix_luca_1" for r in nlocals):
    raise RuntimeError("unqualified Rocq recursion was captured")
if not any(r["source"] == "class_luca_1" and r["cpp"] == nglobals["class"]["cpp"] for r in nlocals):
    raise RuntimeError("qualified C++ global did not preserve the local spelling")
xs = [r for r in nlocals if r["source"] == "x"]
if not any(r["rocq"] == "x" and r["cpp"] != "x" for r in xs):
    raise RuntimeError("C++ let initializer would capture its own binder")
if sum(r["source"] == "b" and r["rocq"] == "b" and r["cpp"] == "b" for r in nlocals) < 2:
    raise RuntimeError("safe nested shadowing was needlessly renamed")
if nmeta["rocq_module"] == "Luca" or nmeta["cpp_namespace"] == "Generated" or nmeta["cpp_runtime"] == "luca_runtime":
    raise RuntimeError("generated namespaces stole source globals")
if nmeta["cpp_match"] in {r["cpp"] for r in nlocals} | {r["cpp"] for r in nglobals.values()}:
    raise RuntimeError("match helper can capture a user spelling")

name_checked = compile_rocq(collision_dir)
name_roots = sum(line.startswith("Print Assumptions") for line in (collision_dir / "Generated.v").read_text().splitlines())
if name_checked.stdout.splitlines() != ["Closed under the global context"] * name_roots:
    raise RuntimeError("unexpected assumptions in name-collision program")
run(["rocq", "check", "-silent", "Generated"], cwd=collision_dir)
name_tests = ["class_check", "inductive_check", "module_capture_check", "recursion_check", "macro_check", "helpers_check", "modules_check",
              "keywords_check", "false_check", "underscore_check", "let_check", "branch_zero_check", "branch_succ_check"]
rocq_name_lines = ["From Stdlib Require Import Arith Bool ZArith.", "Require Import Generated."]
for i, name in enumerate(name_tests):
    rocq_name_lines.append(f"Example n{i} : {nmeta['rocq_module']}.{nglobals[name]['rocq']} = true := eq_refl.")
rocq_name_lines += [
    f"Example let_false : (@{nmeta['rocq_module']}.{nglobals['shadow_let']['rocq']} false) = false := eq_refl.",
    f"Example branch_false : (@{nmeta['rocq_module']}.{nglobals['shadow_branch']['rocq']} false 0%nat) = false := eq_refl.",
    f"Example branch_succ : (@{nmeta['rocq_module']}.{nglobals['shadow_branch']['rocq']} false 1%nat) = true := eq_refl.",
    f"Example nat_after_shadow : (@{nmeta['rocq_module']}.{nglobals['nat_collision']['rocq']} 2%nat) = 3%nat := eq_refl.",
    f"Example z_after_shadow : (@{nmeta['rocq_module']}.{nglobals['z_collision']['rocq']} (-3)%Z) = 7%Z := eq_refl.",
]
(collision_dir / "ObserveNames.v").write_text("\n".join(rocq_name_lines) + "\n")
run(["rocq", "compile", "-q", "ObserveNames.v"], cwd=collision_dir)
namespace = nmeta["cpp_namespace"]
runtime = nmeta["cpp_runtime"]
name_harness = f'''#include "generated.cpp"
namespace R = ::{namespace}::{runtime};
bool is_bool(const R::V& x, int expected) {{ return x.tag == R::bool_tag && x.n == expected; }}
int main() {{
'''
for name in name_tests:
    name_harness += f"  if (!is_bool(::{namespace}::{nglobals[name]['cpp']}(), 1)) return 1;\n"
name_harness += f'''  if (!is_bool(::{namespace}::{nglobals['shadow_let']['cpp']}(R::truth(false)), 0)) return 2;
  if (!is_bool(::{namespace}::{nglobals['shadow_branch']['cpp']}(R::truth(false), R::number(R::nat_tag, std::string("0"))), 0)) return 3;
  if (!is_bool(::{namespace}::{nglobals['shadow_branch']['cpp']}(R::truth(false), R::number(R::nat_tag, std::string("1"))), 1)) return 4;
  auto n = ::{namespace}::{nglobals['nat_collision']['cpp']}(R::number(R::nat_tag, std::string("2")));
  auto z = ::{namespace}::{nglobals['z_collision']['cpp']}(R::number(R::z_tag, std::string("-3")));
  if (n.tag != R::nat_tag || n.n != 3 || z.tag != R::z_tag || z.n != 7) return 5;
  return 0;
}}
'''
(collision_dir / "name_harness.cpp").write_text(name_harness)
run(["g++", *CPP_FLAGS, "name_harness.cpp", "-lgmpxx", "-lgmp", "-o", "name_native"], cwd=collision_dir)
run([collision_dir / "name_native"])

macro_dir = OUT / "injected-macro"
macro_env = Environment(EMIT, OUT / "macro-name-probes", ["-Dflip=luca_macro_flip"], ENV.rocq_cache)
emit(SOURCE, macro_dir, environment=macro_env)
macro_meta, macro_globals, _ = read_names(macro_dir)
if macro_globals["flip"]["cpp"] == "flip" or macro_globals["flip"]["rocq"] != "flip":
    raise RuntimeError("injected macro was not isolated to C++ names")
if (macro_dir / "Generated.v").read_bytes() != (OUT / "Generated.v").read_bytes():
    raise RuntimeError("C++ macro changed the Rocq translation")
macro_harness = f'''#include "generated.cpp"
int main() {{
  auto r = ::{macro_meta['cpp_namespace']}::{macro_globals['check_vector']['cpp']}();
  return r.tag == ::{macro_meta['cpp_namespace']}::{macro_meta['cpp_runtime']}::bool_tag && r.n == 1 ? 0 : 1;
}}
'''
(macro_dir / "macro_harness.cpp").write_text(macro_harness)
run(["g++", *CPP_FLAGS, *macro_env.cpp_flags, "macro_harness.cpp", "-lgmpxx", "-lgmp", "-o", "macro_native"], cwd=macro_dir)
run([macro_dir / "macro_native"])
print(f"Name probe: {name_roots} Rocq definitions checked; 18 collision/shadowing observations agree with C++")
print("Names: safe user spellings preserved; keywords, recursive capture, let shadowing and target macros handled")
