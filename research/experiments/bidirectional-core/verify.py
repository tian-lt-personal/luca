#!/usr/bin/env python3
"""Compare the local elaborator and Rocq on positive and negative source cases."""
import importlib.util
import json
import math
import re
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
PARSER = Path(sys.argv[1]).resolve()
SCRATCH = Path(sys.argv[2]).resolve()
spec = importlib.util.spec_from_file_location("bidirectional_experiment", HERE / "elaborate.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


def run(command, *, cwd=None, success=True):
    result = subprocess.run(command, cwd=cwd, text=True, capture_output=True)
    if (result.returncode == 0) != success:
        raise RuntimeError(f"unexpected exit {result.returncode}: {command}\n{result.stdout}\n{result.stderr}")
    return result


def parse(path):
    return module.unpack(json.loads(run([str(PARSER), str(path)]).stdout))


def generate(path, output, success=True):
    return run([sys.executable, str(HERE / "elaborate.py"), str(PARSER), str(path), str(output)], success=success)


def raw_rocq(path, target, success):
    resolver = module.Resolver()
    for declaration in parse(path):
        resolver.add(declaration)
    target.mkdir(parents=True, exist_ok=True)
    (target / "Unchecked.v").write_text(module.rocq_emitter(resolver))
    return run(["rocq", "compile", "-q", "Unchecked.v"], cwd=target, success=success)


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


def observations(target, meta):
    n = meta["names"]
    lines = [f"""From Stdlib Require Import ZArith.
Require Import Generated.
Fixpoint encode (k : @{n['N']}) (xs : @{n['Vec']} (@{n['Bit']}) k) {{struct xs}} : nat :=
  match xs in {n['Vec']} _ z return nat with
  | {n['Nil']} _ => 1
  | {n['Cons']} _ m b tail =>
      (2 * encode m tail + match b with {n['Off']} => 0 | {n['On']} => 1 end)%nat
  end.
"""]
    for i, test in enumerate(meta["tests"]):
        lines.append(f"Example test_{i} : @{test} = @{n['On']} := eq_refl.")
    for i in range(11):
        lines.append(f"Example increment_{i} : @{n['nat_increment']} {i}%nat = {i + 1}%nat := eq_refl.")
    lines.extend([f"Example precedence : @{n['nat_precedence']} = 14%nat := eq_refl.",
                  f"Example quotient : @{n['int_quotient']} = (-2)%Z := eq_refl.",
                  f"Example saturation : @{n['nat_saturating']} = 0%nat := eq_refl."])
    cases = []
    for length in range(7):
        for mask in range(1 << length):
            idx, xs = nat(length, n), vector(length, mask, n)
            lines.append(f"Eval compute in (encode {idx} (@{n['flip']} {idx} {xs})).")
            cases.append((length, mask))
    (target / "Observe.v").write_text("\n".join(lines) + "\n")
    result = run(["rocq", "compile", "-q", "Observe.v"], cwd=target)
    values = [int(x) for x in re.findall(r"=\s*(\d+)\s*:\s*nat\b", result.stdout)]
    if len(values) != len(cases) or len(cases) != 127:
        raise RuntimeError(f"expected 127 vector observations, got {len(values)}: {result.stdout}")
    for (length, mask), actual in zip(cases, values, strict=True):
        expected = 1
        for i in range(length):
            expected = 2 * expected + (not bool(mask & (1 << i)))
        if actual != expected:
            raise RuntimeError(f"vector mismatch: {(length, mask, actual, expected)}")
    # Rechecking Observe also rechecks its Generated dependency and imported libraries.
    run(["rocq", "check", "-silent", "Observe"], cwd=target)


def candidate_checks(target, source, check_snapshot=True):
    candidate = json.loads((target / "candidate.json").read_text())
    inferred = json.loads((target / "types.json").read_text())
    meta = json.loads((target / "metadata.json").read_text())
    if meta["inferred_motives"] != 6 or len(meta["tests"]) != 5:
        raise RuntimeError(f"unexpected inferred motives/tests: {meta}")
    for artifact in (candidate, inferred):
        for value in module.walk(artifact):
            if isinstance(value, dict) and value.get("tag") in ("integer", "arithmetic", "numeric_meta"):
                raise RuntimeError(f"unresolved numeric node: {value}")
    for entry in inferred.values():
        if entry["span"] is not None:
            begin, end = entry["span"]
            if not 0 <= begin <= end <= len(source):
                raise RuntimeError(f"invalid source span: {entry['span']}")
    by_name = {d["name"]: d for d in candidate}
    flip = by_name["flip"]["body"]
    index = flip["indices"][0]["id"]
    if not (flip["inferred_motive"] and flip["has_in"] and
            flip["motive"]["tag"] == "app" and module.shape(flip["motive"]["args"][1]) == {"tag": "local", "id": index}):
        raise RuntimeError(f"flip did not obtain the expected dependent motive: {flip['motive']}")
    cons = next(b for b in flip["branches"] if len(b["fields"]) == 3)
    tail = cons["fields"][2]["type"]
    if tail["tag"] != "app" or module.shape(tail["args"][1]) != {"tag": "local", "id": cons["fields"][0]["id"]}:
        raise RuntimeError(f"constructor field type was not instantiated: {tail}")
    for name, expected in (("nat_increment", "Nat.add"), ("nat_precedence", "Nat.add"),
                           ("int_quotient", "Z.quot"), ("nat_saturating", "Nat.sub")):
        term = by_name[name]["body"]
        if term["tag"] != "app" or term["fn"] != {"tag": "builtin", "id": expected}:
            raise RuntimeError(f"wrong numeric elaboration for {name}: {term}")
    dependent_proof = by_name["negate_twice"]["body"]
    subject = dependent_proof["subject"]["id"]
    if not (dependent_proof["inferred_motive"] and
            module.shape(dependent_proof["motive"]["args"][2]) == {"tag": "local", "id": subject}):
        raise RuntimeError("proof match did not generalize the scrutinee in its motive")
    nested_match = by_name["lambda_inferred_match"]["body"]["args"][0]["body"]
    if not (nested_match["tag"] == "match" and nested_match["inferred_motive"]):
        raise RuntimeError("lambda's expected result did not flow into its match")
    selected = [d for d in candidate if d["name"] in
                ("flip", "negate_twice", "nat_increment", "int_quotient", "lambda_inferred_match")]
    term_ids = {item["term_id"] for item in module.walk(selected)
                if isinstance(item, dict) and "term_id" in item}
    excerpt = {"universe_levels": meta["universe_levels"], "globals": meta["names"],
               "declarations": selected,
               "inferred_types": {key: value for key, value in inferred.items() if key in term_ids}}
    (target / "candidate-excerpt.json").write_text(json.dumps(excerpt, indent=2) + "\n")
    for filename in ("Generated.v", "candidate-excerpt.json"):
        retained = HERE / filename
        if check_snapshot and retained.exists() and (target / filename).read_bytes() != retained.read_bytes():
            raise RuntimeError(f"retained {filename} differs from newly elaborated output")
    return meta


def local_failure(name, source, category, message, fragment=None):
    path, target = SCRATCH / f"{name}.luca", SCRATCH / name
    path.write_text(source)
    result = generate(path, target, success=False)
    if f"{category}" not in result.stderr or message not in result.stderr:
        raise RuntimeError(f"unexpected local diagnostic for {name}: {result.stderr}")
    if fragment is not None:
        match = re.search(r"at bytes (\d+)\.\.(\d+)", result.stderr)
        if not match or source[int(match[1]):int(match[2])] != fragment:
            raise RuntimeError(f"wrong diagnostic range for {name}: {result.stderr}")
    return path


def unchecked_rejects(path, name, expected):
    result = raw_rocq(path, SCRATCH / f"{name}_rocq", False)
    if "Error:" not in result.stderr or expected not in result.stderr:
        raise RuntimeError(f"wrong Rocq rejection for {name}: {result.stderr}")


def partially_elaborated_rocq(path, target):
    resolver = module.Resolver()
    for declaration in parse(path):
        resolver.add(declaration)
    checker = module.Elaborator(resolver)
    try:
        checker.elaborate()
    except module.Diagnostic as error:
        if error.category != "unsupported" or "unsupported conversion" not in error.message:
            raise
    else:
        raise RuntimeError("expected the subset checker to leave conversion unsupported")
    checker.numbers.require_solved(0)
    for declaration in resolver.decls:
        checker.freeze(declaration)
    target.mkdir(parents=True, exist_ok=True)
    (target / "Unchecked.v").write_text(module.rocq_emitter(resolver))
    result = run(["rocq", "compile", "-q", "Unchecked.v"], cwd=target)
    if result.stdout.splitlines() != ["Closed under the global context"]:
        raise RuntimeError(f"unexpected assumptions for conversion case: {result.stdout}")


def need_ambiguous_context():
    path = SCRATCH / "context.luca"
    path.write_text("function context() -> Nat = 1 + 2.\n")
    resolver = module.Resolver()
    for declaration in parse(path):
        resolver.add(declaration)
    checker = module.Elaborator(resolver)
    body = resolver.decls[0]["body"]
    checker.synth(body, {})
    try:
        checker.numbers.require_solved(0)
    except module.Diagnostic as error:
        if error.category != "unsupported" or "ambiguous numeric type" not in error.message:
            raise
    else:
        raise RuntimeError("numeric synthesis unexpectedly chose a default type")
    checker.check(body, module.ref("nat", True), {})
    checker.numbers.require_solved(0)
    checker.freeze(body)
    if body["tag"] != "app" or body["fn"] != {"tag": "builtin", "id": "Nat.add"}:
        raise RuntimeError(f"expected Nat context did not resolve addition: {body}")


def need_match_context():
    path = SCRATCH / "match_context.luca"
    path.write_text("inductive Bit : Type { Off; On; }. function identity(b: Bit) -> Bit = match b { Off => Off; On => On; }.")
    declarations = parse(path)
    resolver = module.Resolver()
    resolver.add(declarations[0])
    checker = module.Elaborator(resolver)
    checker.elaborate()
    resolver.add(declarations[1])
    declaration = resolver.decls[-1]
    env = checker.bindings(declaration["params"], {})
    body = declaration["body"]
    try:
        checker.synth(body, env)
    except module.Diagnostic as error:
        if error.category != "unsupported" or "without an expected type" not in error.message:
            raise
    else:
        raise RuntimeError("an omitted match motive was synthesized without context")
    checker.check(body, declaration["type"], env)
    if body["motive"] is None or not body["inferred_motive"]:
        raise RuntimeError("an expected type did not infer the match motive")


def arithmetic_grid():
    declarations = []
    for numeric, values in (("Nat", range(6)), ("Int", range(-4, 5))):
        for left in values:
            for right in values:
                for op in ("+", "-", "*", "/", "%"):
                    if op == "+":
                        expected = left + right
                    elif op == "-":
                        expected = max(0, left - right) if numeric == "Nat" else left - right
                    elif op == "*":
                        expected = left * right
                    elif op == "/":
                        expected = math.trunc(left / right) if right else 0
                    else:
                        expected = left - math.trunc(left / right) * right if right else left
                    declarations.append(f"theorem arithmetic_{len(declarations)}() : "
                                        f"Eq({numeric}, {left} {op} {right}, {expected}) = "
                                        f"refl({numeric}, {expected}).")
    for numeric in ("Nat", "Int"):
        declarations.append(f"theorem arithmetic_{len(declarations)}() : "
                            f"Eq({numeric}, +3, 3) = refl({numeric}, 3).")
    path, target = SCRATCH / "arithmetic_grid.luca", SCRATCH / "arithmetic_grid"
    path.write_text("\n".join(declarations) + "\n")
    generate(path, target)
    meta = json.loads((target / "metadata.json").read_text())
    if meta["roots"] != 587:
        raise RuntimeError(f"unexpected arithmetic case count: {meta['roots']}")
    output = run(["rocq", "compile", "-q", "Generated.v"], cwd=target).stdout
    if output.splitlines() != ["Closed under the global context"] * meta["roots"]:
        raise RuntimeError(f"unexpected arithmetic assumptions: {output[:500]}")
    return meta["roots"]


def main():
    source = (HERE / "example.luca").read_text()
    good = SCRATCH / "good"
    generate(HERE / "example.luca", good)
    meta = candidate_checks(good, source)
    result = run(["rocq", "compile", "-q", "Generated.v"], cwd=good)
    if result.stdout.splitlines() != ["Closed under the global context"] * meta["roots"]:
        raise RuntimeError(f"unexpected Rocq assumptions: {result.stdout!r}")
    observations(good, meta)
    print(f"positive source: {meta['inferred_motives']} inferred motives, {meta['numeric_metavariables']} numeric metavariables, "
          f"{meta['roots']} closed roots and 127 vector observations checked")
    count = arithmetic_grid()
    print(f"{count} Nat/Int arithmetic proofs agree with an independent oracle, including zero divisors")

    bit = "inductive Bit : Type { Off; On; }. "
    nat = "inductive N : Type { Z; S(pred: N); }. "
    vec = ("inductive Vec(A: Type) : (n: N) -> Type { Nil : Vec(A, Z); "
           "Cons(n: N, head: A, tail: Vec(A, n)) : Vec(A, S(n)); }. ")
    data = local_failure("data_theorem", bit + "theorem wrong() : Bit = On.",
                         "error", "theorem result must have sort Prop", "Bit")
    raw = raw_rocq(data, SCRATCH / "data_theorem_rocq", True)
    if raw.stdout.splitlines() != ["Closed under the global context"]:
        raise RuntimeError(f"unexpected assumptions for data theorem: {raw.stdout}")
    wrong_proof = local_failure("wrong_proof", bit + "theorem wrong() : Eq(Bit, On, Off) = refl(Bit, On).",
                                "error", "type mismatch", "refl(Bit, On)")
    unchecked_rejects(wrong_proof, "wrong_proof", "eq_refl")
    bad_index = local_failure("bad_index", nat + bit + vec +
                              "function wrong() -> Vec(Bit, S(Z)) = Nil(Bit).",
                              "error", "type mismatch", "Nil(Bit)")
    unchecked_rejects(bad_index, "bad_index", "expected to have type")
    nonuniform = local_failure("nonuniform", "inductive Bad(A: Type) : Type { Wrong : Bad(Nat); }.",
                               "error", "constructor parameter must be uniform", "Bad(Nat)")
    unchecked_rejects(nonuniform, "nonuniform", "Unable to unify")
    local_failure("bad_numeric", "function wrong(n: Nat) -> Int = n + 1.",
                  "error", "type mismatch", "n + 1")
    local_failure("bad_unary", bit + "function wrong(b: Bit) -> Bit = +b.",
                  "error", "numeric expression requires Nat or Int", "+b")
    local_failure("bad_lambda", bit + "function use(f: Bit -> Bit) -> Bit = f(On). "
                  "test wrong = use(function (x: Nat) => x).",
                  "error", "lambda parameter type", "Nat")
    local_failure("unbound", bit + "function wrong() -> Bit = missing.",
                  "error", "unbound name: missing", "missing")
    local_failure("missing_branch", bit + "function wrong(b: Bit) -> Bit = match b { Off => On; }.",
                  "unsupported", "non-exhaustive match", "match b { Off => On; }")
    universe = local_failure("universe", "function valid() -> Type = Type.",
                             "unsupported", "universe-level comparison", "Type")
    raw_rocq(universe, SCRATCH / "universe_rocq", True)
    local_failure("right_zero", "theorem right(n: Nat) : Eq(Nat, n + 0, n) = refl(Nat, n).",
                  "unsupported", "type mismatch or unsupported conversion", "refl(Nat, n)")
    one_left = local_failure("one_left", "theorem valid(n: Nat) : Eq(Nat, 1 + n, Succ(n)) = refl(Nat, Succ(n)).",
                             "unsupported", "type mismatch or unsupported conversion", "refl(Nat, Succ(n))")
    partially_elaborated_rocq(one_left, SCRATCH / "one_left_rocq")
    need_ambiguous_context()
    need_match_context()
    print("local checks rejected wrong proof, index, numeric type, unary operator, uniformity and unbound names with source ranges")
    print("context resolves numeric ambiguity and omitted motives; incomplete conversion and universes report unsupported")
    print("Rocq rejected the wrong proof/index/uniformity, and accepted the data theorem, universe and unsupported conversion cases")

    for name, source_text, error in (
        ("guard", nat + "function loop(n: N) -> N decreases n = loop(n).", "Recursive definition"),
        ("positivity", nat + "inductive Bad : Type { BadC(f: Bad -> N); }.", "Non strictly positive"),
    ):
        path, target = SCRATCH / f"{name}.luca", SCRATCH / name
        path.write_text(source_text)
        generate(path, target)
        rejected = run(["rocq", "compile", "-q", "Generated.v"], cwd=target, success=False)
        if "Error:" not in rejected.stderr or error not in rejected.stderr:
            raise RuntimeError(f"wrong Rocq failure for {name}: {rejected.stderr}")
    print("local candidates with a bad recursion guard or positivity passed the subset checker and were rejected by Rocq")

    probe = SCRATCH / "conversion_probe.v"
    probe.write_text((HERE / "conversion_probe.v").read_text())
    output = run(["rocq", "compile", "-q", probe.name], cwd=SCRATCH).stdout
    if output.splitlines() != ["Closed under the global context"] * 3:
        raise RuntimeError(f"unexpected conversion probe assumptions: {output}")
    print("conversion probe: 0+n and 1+n reduce, n+0 needs a separate proof")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError, module.Diagnostic, module.core.Rejected) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
