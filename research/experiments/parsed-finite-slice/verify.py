#!/usr/bin/env python3
"""Reproduce the two finite-slice experiments and adversarial checks."""
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PARSER = Path(sys.argv[1]).resolve()
SCRATCH = Path(sys.argv[2]).resolve()
CXX = os.environ.get("CXX", "c++")


def run(command, *, cwd=None, success=True):
    result = subprocess.run(command, cwd=cwd, text=True, capture_output=True)
    if (result.returncode == 0) != success:
        raise RuntimeError(f"unexpected exit {result.returncode}: {command}\n{result.stdout}\n{result.stderr}")
    return result


def translate(source, target, fault=False, success=True):
    command = [sys.executable, str(HERE / "compile.py"), str(PARSER), str(source), str(target)]
    if fault:
        command.append("--fault-cpp")
    return run(command, success=success)


def check_rocq(target):
    info = json.loads((target / "info.json").read_text())
    out = run(["rocq", "compile", "-q", "Generated.v"], cwd=target).stdout
    expected = ["Closed under the global context"] * (info["theorems"] + info["functions"] + info["tests"])
    if out.splitlines() != expected:
        raise RuntimeError(f"unexpected assumptions output: {out!r}")
    run(["rocq", "check", "-silent", "Generated"], cwd=target)
    return info


def build_native(target):
    run([CXX, "-std=c++23", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-O2",
         str(target / "generated.cpp"), "-o", str(target / "native")])


def expected(case):
    fn, args = case["function"], case["args"]
    if fn == "advance":
        # Independently specified rows, ordered as the event list below.
        rows = {
            "Idle":       ["RunningA", "Idle",      "Idle",   "Idle",     "Idle"],
            "RunningA":   ["RunningA", "Installed", "Failed", "RunningA", "RunningA"],
            "Failed":     ["Failed",   "Failed",    "Failed", "RunningB", "Failed"],
            "RunningB":   ["RunningB", "RunningB",  "RunningB", "RunningB", "Installed"],
            "Installed":  ["Installed", "Installed", "Installed", "Installed", "Installed"],
        }
        return rows[args[0]][["StartA", "FinishA", "FailA", "StartB", "FinishB"].index(args[1])]
    if fn == "is_installed":
        return "BTrue" if args[0] == "Installed" else "BFalse"
    if fn == "is_running_b":
        return "BTrue" if args[0] == "RunningB" else "BFalse"
    if fn == "is_finish_b":
        return "BTrue" if args[0] == "FinishB" else "BFalse"
    if fn == "permitted":
        role, action = args
        allowed = action == "Read" or (action == "Edit" and role in ("Member", "Admin")) or (action == "Delete" and role == "Admin")
        return "BTrue" if allowed else "BFalse"
    if fn == "is_admin":
        return "BTrue" if args[0] == "Admin" else "BFalse"
    if fn == "is_read":
        return "BTrue" if args[0] == "Read" else "BFalse"
    raise RuntimeError(f"missing independent oracle for {fn}")


def observe(target, native_success=True):
    cases = json.loads((target / "cases.json").read_text())
    out = run(["rocq", "compile", "-q", "Observe.v"], cwd=target).stdout
    rocq_values = [int(x) for x in re.findall(r"=\s*(\d+)\s*:\s*nat\b", out)]
    native = run([str(target / "native")], success=native_success)
    native_values = [int(x) for x in native.stdout.splitlines()]
    if len(rocq_values) != len(cases) or len(native_values) != len(cases):
        raise RuntimeError(f"observation count mismatch: {len(cases)} cases, {len(rocq_values)} Rocq, {len(native_values)} native")
    mismatches = []
    for case, r, n in zip(cases, rocq_values, native_values, strict=True):
        results = case["results"]
        if not (0 <= r < len(results) and 0 <= n < len(results)):
            raise RuntimeError(f"out of range result: {case} {r} {n}")
        want = expected(case)
        if results[r] != want or results[n] != want or r != n:
            mismatches.append((case, results[r], results[n], want))
    return mismatches, len(cases), native.stderr


def mutate(text, old, new):
    if text.count(old) != 1:
        raise RuntimeError(f"mutation target appears {text.count(old)} times: {old!r}")
    return text.replace(old, new, 1)


def reject_frontend(source_text, target_name, old, new, expected_error):
    path = SCRATCH / f"{target_name}.luca"
    path.write_text(mutate(source_text, old, new))
    result = translate(path, SCRATCH / target_name, success=False)
    if expected_error not in result.stderr:
        raise RuntimeError(f"wrong failure for {target_name}: {result.stderr}")
    print(f"frontend rejected {target_name}: {expected_error}")


def reject_rocq(source_text, target_name, old, new):
    path = SCRATCH / f"{target_name}.luca"
    target = SCRATCH / target_name
    path.write_text(mutate(source_text, old, new))
    translate(path, target)
    result = run(["rocq", "compile", "-q", "Generated.v"], cwd=target, success=False)
    if "Error:" not in result.stderr or "eq_refl" not in result.stderr or "has type" not in result.stderr:
        raise RuntimeError(f"Rocq failed unexpectedly: {result.stderr}")
    print(f"Rocq rejected {target_name}")


def main():
    dependent = SCRATCH / "dependent"
    dependent.mkdir(parents=True)
    shutil.copyfile(HERE / "dependent_probe.v", dependent / "dependent_probe.v")
    out = run(["rocq", "compile", "-q", "dependent_probe.v"], cwd=dependent).stdout
    if out.splitlines() != ["Closed under the global context"] * 5:
        raise RuntimeError(f"unexpected dependent probe assumptions: {out!r}")
    run(["rocq", "check", "-silent", "dependent_probe"], cwd=dependent)
    print("dependent probe: index, transport and motive inference checked; expected invalid cases rejected")

    for stem in ("install", "access"):
        target = SCRATCH / stem
        translate(HERE / f"{stem}.luca", target)
        info = check_rocq(target)
        build_native(target)
        mismatches, count, _ = observe(target)
        if mismatches:
            raise RuntimeError(f"{stem}: {mismatches[:3]}")
        print(f"{stem}: {info['theorems']} closed proofs, {info['tests']} native tests, {count} exhaustive observations agree with independent oracle")

    install = (HERE / "install.luca").read_text()
    access = (HERE / "access.luca").read_text()
    reject_rocq(install, "bad_proof", "FinishA => refl(Bool, BFalse);", "FinishA => refl(Bool, BTrue);")
    reject_rocq(install, "bad_shared", "StartA => RunningB; FinishA => RunningB; FailA => RunningB;",
                "StartA => RunningB; FinishA => Installed; FailA => RunningB;")
    reject_frontend(install, "unbound", "FinishA => RunningB; FailA => RunningB;", "FinishA => Missing; FailA => RunningB;", "unbound name")
    reject_frontend(install, "type_mismatch", "FinishA => RunningB; FailA => RunningB;", "FinishA => BTrue; FailA => RunningB;", "match branch type mismatch")
    reject_frontend(access, "missing_branch", "Delete => BFalse; };\n    Member", "};\n    Member", "non-exhaustive match")
    reject_frontend(access, "duplicate_branch", "Edit => BFalse; Delete => BFalse; };\n    Member",
                    "Read => BFalse; Delete => BFalse; };\n    Member", "duplicate match branch")
    reject_frontend(access, "theorem_is_data", ": Eq(Bool, permitted(r, Delete), is_admin(r)) =", ": Bool =", "only Eq propositions")
    reject_frontend(access, "inferred_branch_type_mismatch", "Read => BTrue; Edit => BFalse; Delete => BFalse; };\n    Member",
                    "Read => BTrue; Edit => Visitor; Delete => BFalse; };\n    Member", "match branch type mismatch")
    reject_frontend(access, "unannotated_proof_match", "match r as x return Eq(Bool, permitted(x, Delete), is_admin(x))",
                    "match r as x", "proof matches require an explicit motive in this experiment")
    reject_frontend(access, "unsupported_arithmetic", "test admin_can_delete = permitted(Admin, Delete).",
                    "test admin_can_delete = 1 + 2.", "outside this experiment")
    reject_frontend(access, "shadow_type", "function is_admin(role: Role)", "function is_admin(Role: Role)", "global name shadowing")

    false_test = SCRATCH / "false_test.luca"
    false_test.write_text(mutate(install, "test retry_ignores_old_completion =\n  is_running_b(",
                                 "test retry_ignores_old_completion =\n  is_installed("))
    target = SCRATCH / "false_test"
    translate(false_test, target)
    check_rocq(target)
    build_native(target)
    result = run([str(target / "native")], success=False)
    if "test TEST0 failed" not in result.stderr:
        raise RuntimeError(f"false test failed unexpectedly: {result.stderr}")
    print("false runtime test failed despite successful Rocq proof checking")

    target = SCRATCH / "bad_cpp"
    translate(HERE / "install.luca", target, fault=True)
    good = SCRATCH / "install"
    for artifact in ("Generated.v", "Observe.v", "cases.json"):
        if (target / artifact).read_bytes() != (good / artifact).read_bytes():
            raise RuntimeError(f"C++-only mutation changed {artifact}")
    if (target / "generated.cpp").read_bytes() == (good / "generated.cpp").read_bytes():
        raise RuntimeError("C++ mutation did not apply")
    check_rocq(target)
    build_native(target)
    mismatches, _, stderr = observe(target, native_success=False)
    if not any(m[0]["function"] == "advance" and m[0]["args"] == ["RunningB", "FinishA"] for m in mismatches):
        raise RuntimeError(f"C++ mutation was not detected: {mismatches}")
    if "test TEST0 failed" not in stderr:
        raise RuntimeError(f"C++ mutation did not fail the named runtime test: {stderr}")
    print(f"C++-only mutation: Rocq output unchanged; runtime test failed and {len(mismatches)} observations differed")

    hygiene = SCRATCH / "hygiene.luca"
    hygiene.write_text("""function class(_: Bool) -> Bool = _.\n
theorem safe(b: Bool) : Eq(Bool, class(b), b) =
  match b as _ return Eq(Bool, class(_), _) {
    BFalse => refl(Bool, BFalse); BTrue => refl(Bool, BTrue);
  }.\n
test works = class(BTrue).\n""")
    target = SCRATCH / "hygiene"
    translate(hygiene, target)
    check_rocq(target)
    build_native(target)
    run([str(target / "native")])
    print("identifier hygiene: C++ keyword and ordinary LUCA underscore passed")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
