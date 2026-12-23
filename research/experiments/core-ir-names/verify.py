#!/usr/bin/env python3
"""Compare named and ID-only output on the same parsed candidate."""
import importlib.util
import json
import os
import re
import shlex
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
BASE = HERE.parent / "core-ir"
PARSER = Path(sys.argv[1]).resolve()
SCRATCH = Path(sys.argv[2]).resolve()
CXX = os.environ.get("CXX", "c++")
spec = importlib.util.spec_from_file_location("core_ir_verify", BASE / "verify.py")
base = importlib.util.module_from_spec(spec)
spec.loader.exec_module(base)


def run(cmd, cwd=None, env=None):
    result = subprocess.run(cmd, cwd=cwd, env=env, text=True, capture_output=True)
    if result.returncode != 0:
        raise RuntimeError(f"exit {result.returncode}: {cmd}\n{result.stdout}\n{result.stderr}")
    return result


def check_rocq(target, roots):
    output = run(["rocq", "compile", "-q", "Generated.v"], cwd=target).stdout
    if output.splitlines() != ["Closed under the global context"] * roots:
        raise RuntimeError(f"unexpected assumptions: {output!r}")
    run(["rocq", "check", "-silent", "Generated"], cwd=target)


def without_synthetic(x):
    if isinstance(x, list):
        return [without_synthetic(y) for y in x]
    if isinstance(x, dict):
        return {k: without_synthetic(v) for k, v in x.items() if k != "synthetic"}
    return x


def emitted_cpp_ids(candidate):
    ids = set()
    def walk(t):
        if t["tag"] == "app":
            walk(t["fn"])
            for arg in t["args"]:
                walk(arg)
        elif t["tag"] == "match":
            walk(t["scrutinee"])
            for b in t["branches"]:
                ids.update(f["id"] for f in b["fields"])
                walk(b["body"])
    for d in candidate:
        if d["tag"] == "inductive":
            ids.add(d["id"])
            for c in d["ctors"]:
                ids.add(c["id"])
                ids.update(p["id"] for p in c["fields"])
        elif d["tag"] in ("function", "test"):
            ids.add(d["id"])
            ids.update(p["id"] for p in d.get("params", []))
            walk(d["body"])
    return ids


def mapping_checks(candidate, rows, meta):
    by_id = {r["id"]: r for r in rows}
    by_source = {(r["source"], r["role"]): r for r in rows if r["role"] != "binder"}
    for source in ("flip", "negate", "class_luca", "fix_luca", "eq", "eq_refl", "f_equal", "Corelib"):
        r = by_source[(source, "function")]
        if r["rocq"] != source:
            raise RuntimeError(f"Rocq failed to preserve usable global {source}: {r}")
    if by_source[("class", "function")]["cpp"] == "class":
        raise RuntimeError("C++ keyword class was not renamed")
    if by_source[("class_luca", "function")]["cpp"] != "class_luca":
        raise RuntimeError("fallback stole the valid user global class_luca")
    if by_source[("fix", "function")]["rocq"] == "fix" or by_source[("fix", "function")]["cpp"] != "fix":
        raise RuntimeError("target-specific fix spelling is wrong")
    for source in ("two__under", "bool"):
        if by_source[(source, "function")]["cpp"] == source:
            raise RuntimeError(f"C++ reserved global was not renamed: {source}")
    for source in ("Value", "main", "_entry", "std", "import", "final"):
        if by_source[(source, "function")]["cpp"] != source:
            raise RuntimeError(f"C++ namespace failed to preserve usable name: {source}")
    if "EOF" in meta["macro_conflicts"] and by_source[("EOF", "function")]["cpp"] == "EOF":
        raise RuntimeError("a visible EOF macro was not avoided")
    underscores = [r for r in rows if r["source"] == "_" and not r["synthetic"]]
    if not underscores or any(r["rocq"] == "_" or r["cpp"] != "_" for r in underscores):
        raise RuntimeError("underscore was not handled separately for each target")
    if not any(r["source"] == "_arg" and r["cpp"] == "_arg" for r in rows):
        raise RuntimeError("valid local _arg was not preserved")
    if not any(r["source"] == "_Var" and r["cpp"] != "_Var" for r in rows):
        raise RuntimeError("reserved local _Var was not renamed")
    call = next(d for d in candidate if d["name"] == "call_class")
    param = by_id[call["params"][0]["id"]]
    if param["cpp"] != by_source[("class", "function")]["cpp"]:
        raise RuntimeError("qualified global should allow preserving the local spelling")
    cofix = next(d for d in candidate if d["name"] == "cofix")
    recursive_param = by_id[cofix["params"][0]["id"]]
    recursive_global = by_source[("cofix", "function")]
    if recursive_param["rocq"] == recursive_global["rocq"] or recursive_param["cpp"] != "cofix_luca_1":
        raise RuntimeError("unqualified Rocq recursion was not protected from capture")
    shadow = next(d for d in candidate if d["name"] == "shadowed")
    outer = by_id[shadow["params"][0]["id"]]
    branch = next(b for b in shadow["body"]["branches"] if len(b["fields"]) == 3)
    inner = by_id[branch["fields"][1]["id"]]
    if outer["cpp"] != "outer" or inner["cpp"] != "outer":
        raise RuntimeError("safe nested shadowing was needlessly renamed")
    if meta["cpp_helper"] in {r["cpp"] for r in rows}:
        raise RuntimeError("generated match helper captured a user spelling")
    executable = emitted_cpp_ids(candidate)
    rocq_rows = [r for r in rows if not r["synthetic"]]
    cpp_rows = [r for r in rows if r["id"] in executable]
    return (sum(r["source"] == r["rocq"] for r in rocq_rows), len(rocq_rows),
            sum(r["source"] == r["cpp"] for r in cpp_rows), len(cpp_rows))


def observe_rocq(target, names, tests):
    n = names
    lines = [f"""Require Import Generated.
Fixpoint decode_n (x : @{n['N']}) : Corelib.Init.Datatypes.nat :=
  match x with {n['Z']} => 0 | {n['S']} p => Corelib.Init.Datatypes.S (decode_n p) end.
Fixpoint encode (k : @{n['N']}) (xs : @{n['Vec']} (@{n['Bit']}) k) {{struct xs}}
    : Corelib.Init.Datatypes.nat :=
  match xs in {n['Vec']} _ z return Corelib.Init.Datatypes.nat with
  | {n['Nil']} _ => 1
  | {n['Cons']} _ m b tail =>
      (2 * encode m tail + match b with {n['Off']} => 0 | {n['On']} => 1 end)%nat
  end.
"""]
    for i, test in enumerate(tests):
        lines.append(f"Example test_{i}_passes : @Corelib.Init.Logic.eq (@{n['Bit']}) (@{test}) (@{n['On']}) "
                     f":= @Corelib.Init.Logic.eq_refl (@{n['Bit']}) (@{n['On']}).")
    for length in range(7):
        for mask in range(1 << length):
            idx, xs = base.nat(length, n), base.vector(length, mask, n)
            lines.append(f"Eval compute in (encode {idx} (@{n['flip']} {idx} {xs}), "
                         f"decode_n (@{n['exposed_index']} {idx} {xs})).")
    for length in range(4):
        for mask in range(1 << length):
            for outer in (0, 1):
                idx, xs = base.nat(length, n), base.vector(length, mask, n)
                bit = n["On" if outer else "Off"]
                lines.append(f"Eval compute in (match (@{n['shadowed']} (@{bit}) {idx} {xs}) "
                             f"with {n['Off']} => 0 | {n['On']} => 1 end).")
    (target / "Observe.v").write_text("\n".join(lines) + "\n")
    output = run(["rocq", "compile", "-q", "Observe.v"], cwd=target).stdout
    run(["rocq", "check", "-silent", "Observe"], cwd=target)
    nat = r"(?:[A-Za-z_][A-Za-z_0-9]*\.)*nat"
    pairs = [(int(a), int(b)) for a, b in re.findall(
        rf"=\s*\(\s*(\d+)\s*,\s*(\d+)\s*\)\s*:\s*{nat}\s*\*\s*{nat}", output)]
    shadow = [int(x) for x in re.findall(rf"=\s*(\d+)\s*:\s*{nat}\b", output)]
    if len(pairs) != 127 or len(shadow) != 30:
        raise RuntimeError(f"unexpected Rocq observation counts: {len(pairs)}, {len(shadow)}\n{output}")
    return pairs, shadow


def observe_native(target, names, tags, tests, value_type):
    t, n = tags, names
    checks = "\n".join(f'  if ({test}().tag != {t["On"]}) return 1;' for test in tests)
    harness = f"""
#include "generated.cpp"
namespace luca_verify {{
using V = {value_type};
V make_n(unsigned n) {{
  V result{{{t['Z']}, {{}}}};
  while (n--) result = V{{{t['S']}, {{result}}}};
  return result;
}}
unsigned decode_n(const V& n) {{
  if (n.tag == {t['Z']} && n.fields.empty()) return 0;
  if (n.tag != {t['S']} || n.fields.size() != 1) throw ::std::runtime_error("bad N");
  return 1 + decode_n(n.fields.at(0));
}}
V make_xs(unsigned length, unsigned mask) {{
  V result{{{t['Nil']}, {{}}}};
  for (unsigned i = 0; i < length; ++i)
    result = V{{{t['Cons']}, {{make_n(i), V{{mask & (1u << i) ? {t['On']} : {t['Off']}, {{}}}}, result}}}};
  return result;
}}
unsigned encode(const V& v) {{
  if (v.tag == {t['Nil']} && v.fields.empty()) return 1;
  if (v.tag != {t['Cons']} || v.fields.size() != 3) throw ::std::runtime_error("bad Vec");
  const auto& b = v.fields.at(1);
  if ((b.tag != {t['Off']} && b.tag != {t['On']}) || !b.fields.empty()) throw ::std::runtime_error("bad Bit");
  return 2 * encode(v.fields.at(2)) + (b.tag == {t['On']});
}}
unsigned validate(const V& v) {{
  if (v.tag == {t['Nil']} && v.fields.empty()) return 0;
  if (v.tag != {t['Cons']} || v.fields.size() != 3) throw ::std::runtime_error("bad Vec");
  unsigned length = validate(v.fields.at(2));
  if (decode_n(v.fields.at(0)) != length) throw ::std::runtime_error("bad index");
  return length + 1;
}}
}}
int main() {{
  using luca_verify::V;
{checks}
  for (unsigned length = 0; length < 7; ++length) {{
    for (unsigned mask = 0; mask < (1u << length); ++mask) {{
      V xs = luca_verify::make_xs(length, mask);
      if (luca_verify::validate(xs) != length) return 2;
      V result = {n['flip']}(luca_verify::make_n(length), xs);
      if (luca_verify::validate(result) != length) return 3;
      ::std::cout << "V " << length << ' ' << mask << ' ' << luca_verify::encode(result) << ' '
                  << luca_verify::decode_n({n['exposed_index']}(luca_verify::make_n(length), xs)) << '\\n';
    }}
  }}
  for (unsigned length = 0; length < 4; ++length) {{
    for (unsigned mask = 0; mask < (1u << length); ++mask) {{
      for (unsigned outer = 0; outer < 2; ++outer) {{
        V result = {n['shadowed']}(V{{outer ? {t['On']} : {t['Off']}, {{}}}},
                                  luca_verify::make_n(length), luca_verify::make_xs(length, mask));
        if ((result.tag != {t['On']} && result.tag != {t['Off']}) || !result.fields.empty()) return 4;
        ::std::cout << "S " << length << ' ' << mask << ' ' << outer << ' ' << (result.tag == {t['On']}) << '\\n';
      }}
    }}
  }}
}}
"""
    (target / "harness.cpp").write_text(harness)
    run([CXX, "-std=c++23", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-O2",
         str(target / "harness.cpp"), "-o", str(target / "native")])
    result = run([str(target / "native")]).stdout.splitlines()
    rows = [tuple(map(int, line.split()[1:])) for line in result if line.startswith("V ")]
    shadow = [tuple(map(int, line.split()[1:])) for line in result if line.startswith("S ")]
    if len(rows) != 127 or len(shadow) != 30 or len(result) != 157:
        raise RuntimeError(f"unexpected native observation counts: {len(rows)}, {len(shadow)}")
    return rows, shadow


def compare(target, rocq_names, cpp_names, tags, rocq_tests, cpp_tests, value_type):
    rocq_values, rocq_shadow = observe_rocq(target, rocq_names, rocq_tests)
    cpp_rows, cpp_shadow = observe_native(target, cpp_names, tags, cpp_tests, value_type)
    for (length, mask, value, index), (rv, ri) in zip(cpp_rows, rocq_values, strict=True):
        expected = 1
        for i in range(length):
            expected = 2 * expected + (not bool(mask & (1 << i)))
        if (value, index) != (expected, length) or (rv, ri) != (expected, length):
            raise RuntimeError(f"flip disagreement: {(length, mask, value, index, rv, ri, expected)}")
    for (length, mask, outer, value), rv in zip(cpp_shadow, rocq_shadow, strict=True):
        expected = outer if length == 0 else (mask >> (length - 1)) & 1
        if value != expected or rv != expected:
            raise RuntimeError(f"shadow disagreement: {(length, mask, outer, value, rv, expected)}")
    return rocq_values, rocq_shadow, cpp_rows, cpp_shadow


def main():
    probe = SCRATCH / "qualification.v"
    probe.write_text((HERE / "qualification.v").read_text())
    if run(["rocq", "compile", "-q", probe.name], cwd=SCRATCH).stdout.splitlines() != ["Closed under the global context"]:
        raise RuntimeError("unexpected qualification probe assumptions")
    run(["rocq", "check", "-silent", "qualification"], cwd=SCRATCH)
    src = HERE / "names.luca"
    baseline, named = SCRATCH / "baseline", SCRATCH / "named"
    run([sys.executable, str(BASE / "compile.py"), str(PARSER), str(src), str(baseline)])
    run([sys.executable, str(HERE / "compile.py"), str(PARSER), str(src), str(named)])
    old_candidate = json.loads((baseline / "candidate.json").read_text())
    new_candidate = json.loads((named / "candidate.json").read_text())
    if old_candidate != without_synthetic(new_candidate):
        raise RuntimeError("baseline and named emitters did not use the same resolved candidate")
    old = json.loads((baseline / "metadata.json").read_text())
    meta = json.loads((named / "metadata.json").read_text())
    rows = json.loads((named / "names.json").read_text())
    counts = mapping_checks(new_candidate, rows, meta)
    if "Corelib.Init.Logic.eq_refl" not in (named / "Generated.v").read_text():
        raise RuntimeError("Rocq builtin was not qualified")
    for target, roots in ((baseline, old["roots"]), (named, meta["roots"])):
        check_rocq(target, roots)
    baseline_results = compare(baseline, old["names"], old["names"], old["tags"], old["tests"], old["tests"], "Value")
    named_results = compare(named, meta["rocq_names"], meta["cpp_names"], meta["tags"],
                            meta["rocq_tests"], meta["cpp_tests"], meta["cpp_value_type"])
    if baseline_results != named_results:
        raise RuntimeError("named and ID-only outputs produced different observations")
    print(f"same candidate; {meta['roots']} roots closed and both Rocq artifacts rechecked")
    print(f"preserved user spellings: Rocq {counts[0]}/{counts[1]}; emitted C++ {counts[2]}/{counts[3]}")
    print("ID-only and named outputs agree with the oracle: 127 vectors and 30 shadowing cases")
    print(f"target collisions handled; macro conflicts: {meta['macro_conflicts']}; match helper: {meta['cpp_helper']}")
    wrapper = SCRATCH / "compiler_with_flip_macro"
    wrapper.write_text("#!/bin/sh\nexec " + shlex.quote(CXX) + ' -Dflip=luca_macro_flip "$@"\n')
    wrapper.chmod(0o755)
    macro = SCRATCH / "named_macro"
    run([sys.executable, str(HERE / "compile.py"), str(PARSER), str(src), str(macro)],
        env={**os.environ, "CXX": str(wrapper)})
    macro_meta = json.loads((macro / "metadata.json").read_text())
    if "flip" not in macro_meta["macro_conflicts"] or macro_meta["cpp_names"]["flip"].endswith("::flip"):
        raise RuntimeError("an injected flip macro was not avoided")
    if (macro / "Generated.v").read_bytes() != (named / "Generated.v").read_bytes():
        raise RuntimeError("a C++ macro changed Rocq output")
    (macro / "macro_test.cpp").write_text(
        '#include "generated.cpp"\nint main() { return ' + macro_meta["cpp_names"]["flip_on"] +
        '().tag == ' + str(macro_meta["tags"]["On"]) + ' ? 0 : 1; }\n')
    run([str(wrapper), "-std=c++23", "-O2", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
         str(macro / "macro_test.cpp"), "-o", str(macro / "macro_test")])
    run([str(macro / "macro_test")])
    print("injected flip macro: C++ renamed flip, Rocq output unchanged, native test passed")
    snapshot = HERE / "snapshot-metadata.json"
    if snapshot.exists():
        recorded = json.loads(snapshot.read_text())
        keys = ("rocq_version", "cpp_macro_hash")
        if all(meta[k] == recorded[k] for k in keys):
            for file in ("Generated.v", "generated.cpp", "names.json"):
                if (named / file).read_bytes() != (HERE / file).read_bytes():
                    raise RuntimeError(f"retained {file} differs from regenerated output")
            print("retained Rocq, C++, and name map match this toolchain")
        else:
            print("retained output is from a different Rocq or macro environment; generated outputs were checked")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
