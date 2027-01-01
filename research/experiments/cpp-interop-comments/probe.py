#!/usr/bin/env python3
"""Inspect C++ ASTs and check handwritten native/Rocq boundary models."""

import json
from pathlib import Path
import re
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
LUCA = ROOT / "src/b_/dev/cli/luca"
RE2C = ROOT / "tools/linux/x86_64/re2c"


def run(*args, expected=0, cwd=None):
    result = subprocess.run(args, cwd=cwd, text=True, capture_output=True)
    if result.returncode != expected:
        raise AssertionError(f"{args!r}: exit {result.returncode}\n{result.stdout}\n{result.stderr}")
    return result


def write(path, contents):
    path.write_text(contents, encoding="utf-8")


def walk(node):
    yield node
    for child in node.get("inner", []):
        yield from walk(child)


def ast(path, expected=0):
    result = run("clang++", "-std=c++23", "-fsyntax-only", "-Xclang", "-ast-dump=json", str(path), expected=expected)
    return json.loads(result.stdout), result.stderr


def main():
    if not LUCA.exists():
        raise SystemExit(f"build Luca first: {LUCA}")
    print(run("g++", "--version").stdout.splitlines()[0])
    print(run("clang++", "--version").stdout.splitlines()[0] + " (AST inspection only)")

    with tempfile.TemporaryDirectory(prefix="luca-cpp-interop-") as directory:
        root = Path(directory)
        block = """/*!luca Policy
  foreign cpp record Flag = ::app::Flag.
  foreign cpp function enabled(f: Flag) -> Bool = ::app::enabled.
  inductive Decision : Type { Deny; Allow; }.
  function decide(f: Flag) -> Decision =
    match enabled(f) { False => Deny; True => Allow; }.
*/
#error translate this file with Luca first"""
        source = """namespace app {
struct Flag { bool on; };
bool enabled(const Flag& f) noexcept {
#ifdef IMPURE_ENABLED
  static bool state = false;
  state = !state;
  return state;
#else
  return f.on;
#endif
}
bool enabled(bool b) noexcept { return b; }
BLOCK
bool agrees(const Flag& f) {
  return (Policy::decide(f) == Policy::Decision::Allow) == enabled(f);
}
}
int main() {
  return app::agrees({false}) && app::agrees({true}) ? 0 : 1;
}
""".replace("BLOCK", block)

        mixed = root / "mixed.cpp"
        write(mixed, source)
        direct = run("g++", "-std=c++23", "-fsyntax-only", str(mixed), expected=1)
        assert "translate this file with Luca first" in direct.stderr
        print("PASS: the untranslated file fails with an explicit translation guard")

        # The C++ frontend cannot parse the later use of Luca exports when the
        # marked comment is merely removed. Error recovery yields partial ASTs,
        # which this experiment deliberately does not treat as a valid interface.
        missing = root / "missing.cpp"
        write(missing, source.replace(block, ""))
        _, missing_error = ast(missing, expected=1)
        assert "Policy" in missing_error
        print("PASS: C++ semantic analysis fails when later Luca exports have no declarations")

        # Handwritten interface skeleton, not emitted by Luca.
        skeleton = """namespace Policy {
enum class Decision : unsigned char { Deny, Allow };
Decision decide(const Flag& f);
}"""
        staged = root / "staged.cpp"
        write(staged, source.replace(block, skeleton))
        tree, _ = ast(staged)
        nodes = list(walk(tree))
        flag = next(n for n in nodes if n.get("kind") == "CXXRecordDecl"
                    and n.get("name") == "Flag" and n.get("completeDefinition"))
        fields = [(n.get("name"), n.get("type", {}).get("qualType"))
                  for n in flag.get("inner", []) if n.get("kind") == "FieldDecl"]
        functions = [n.get("type", {}).get("qualType") for n in nodes
                     if n.get("kind") == "FunctionDecl" and n.get("name") == "enabled"]
        assert fields == [("on", "bool")]
        assert sorted(functions) == ["bool (bool) noexcept", "bool (const Flag &) noexcept"]
        assert any(n.get("kind") == "EnumDecl" and n.get("name") == "Decision" for n in nodes)
        print("PASS: Clang AST sees the record, field, two overloads and staged Luca enum")

        # GCC's raw tree dump is an internal, version-specific format. This
        # narrow graph walk checks only this fixture, not a general importer.
        run("g++", "-std=c++23", "-fsyntax-only", "-fdump-lang-raw", str(staged), cwd=root)
        dumps = list(root.glob("*.raw"))
        assert len(dumps) == 1
        raw_nodes = {
            int(match.group(1)): (match.group(2), match.group(3))
            for match in re.finditer(r"(?ms)^@(\d+)\s+(\w+)\s+(.*?)(?=^@\d+\s|\Z)", dumps[0].read_text())
        }

        def ref(body, key):
            match = re.search(rf"\b{key}\s*:\s*@(\d+)", body)
            return int(match.group(1)) if match else None

        def named_id(spelling):
            return next(number for number, (kind, body) in raw_nodes.items()
                        if kind == "identifier_node" and re.search(rf"\bstrg:\s+{spelling}(?:\s|$)", body))

        app_id = named_id("app")
        flag_id = named_id("Flag")
        on_id = named_id("on")
        enabled_id = named_id("enabled")
        app_namespace = next(number for number, (kind, body) in raw_nodes.items()
                             if kind == "namespace_decl" and ref(body, "name") == app_id)
        flag_decl = next(body for kind, body in raw_nodes.values()
                         if kind == "type_decl" and ref(body, "name") == flag_id
                         and ref(body, "scpe") == app_namespace)
        flag_type = ref(flag_decl, "type")
        assert raw_nodes[flag_type][0] == "record_type"
        on_field = next(body for kind, body in raw_nodes.values()
                        if kind == "field_decl" and ref(body, "name") == on_id
                        and ref(body, "scpe") == flag_type)
        assert raw_nodes[ref(on_field, "type")][0] == "boolean_type"
        gcc_functions = [body for kind, body in raw_nodes.values()
                         if kind == "function_decl" and ref(body, "name") == enabled_id
                         and ref(body, "scpe") == app_namespace]
        assert len(gcc_functions) == 2
        print("PASS: GCC raw tree identifies the same record, bool field and two function declarations")

        # An explicit foreign schema can be checked by the actual compiler
        # without using an AST API. These checks are deliberately partial.
        schema = """#include <type_traits>
namespace app {
struct Flag { FIELDS };
bool enabled(const Flag&) noexcept;
bool enabled(bool) noexcept;
}
static_assert(std::is_same_v<decltype(&::app::Flag::on), bool ::app::Flag::*>);
using enabled_type = bool (*)(const ::app::Flag&) noexcept;
constexpr enabled_type target = static_cast<enabled_type>(&::app::enabled);
"""
        schema_file = root / "schema.cpp"
        write(schema_file, schema.replace("FIELDS", "bool on;"))
        run("g++", "-std=c++23", "-fsyntax-only", str(schema_file))
        write(schema_file, schema.replace("FIELDS", "static bool on;"))
        run("g++", "-std=c++23", "-fsyntax-only", str(schema_file), expected=1)
        write(schema_file, schema.replace("FIELDS", "bool on; int hidden;"))
        run("g++", "-std=c++23", "-fsyntax-only", str(schema_file))
        print("PASS: target-compiler schema probes validate member/signature but do not detect extra fields")

        # The emitted fragment below is handwritten; the signature cast pins
        # one particular C++ overload. GCC compiles and runs the resulting file.
        implementation = """namespace Policy {
enum class Decision : unsigned char { Deny, Allow };
Decision decide(const Flag& f) {
  auto fn = static_cast<bool (*)(const ::app::Flag&) noexcept>(&::app::enabled);
  return fn(f) ? Decision::Allow : Decision::Deny;
}
}"""
        translated = root / "translated.cpp"
        write(translated, source.replace(block, implementation))
        run("g++", "-std=c++23", str(translated), "-o", str(root / "pure"))
        run(str(root / "pure"))
        run("g++", "-std=c++23", "-DIMPURE_ENABLED", str(translated), "-o", str(root / "impure"))
        run(str(root / "impure"), expected=1)
        print("PASS: handwritten two-way C++ bridge works for a pure function and fails for a stateful one")

        model = """Inductive Decision := Deny | Allow.
Record Flag := mkFlag { flag_on : bool }.
FOREIGN
Definition decide (f : Flag) : Decision := if enabled f then Allow else Deny.
Theorem agrees : forall f : Flag,
  (match decide f with Allow => enabled f | Deny => negb (enabled f) end) = true.
Proof. intros f. unfold decide. destruct (enabled f); reflexivity. Qed.
Print Assumptions agrees.
"""
        foreign = root / "Foreign.v"
        write(foreign, model.replace("FOREIGN", "Parameter enabled : Flag -> bool."))
        assumptions = run("rocq", "compile", "-q", "-color", "no", "-noglob", str(foreign), cwd=root).stdout
        assert "Axioms:" in assumptions and "enabled : Flag -> bool" in assumptions
        modeled = root / "Modeled.v"
        write(modeled, model.replace("FOREIGN", "Definition enabled (f : Flag) : bool := flag_on f."))
        closed = run("rocq", "compile", "-q", "-color", "no", "-noglob", str(modeled), cwd=root).stdout
        assert "Closed under the global context" in closed
        print("PASS: Rocq reports an uninterpreted native function as an assumption; a concrete model is closed")

        # Different predefined macros make the Clang frontend see a different
        # record from the one GCC compiles, even with the same source and -std.
        mismatch = root / "mismatch.cpp"
        mismatch_source = """#if defined(__clang__)
struct Device { int field; };
#else
struct Device { bool field; };
#endif
int main() {}
"""
        write(mismatch, mismatch_source)
        mismatch_tree, _ = ast(mismatch)
        device = next(n for n in walk(mismatch_tree) if n.get("kind") == "CXXRecordDecl"
                      and n.get("name") == "Device" and n.get("completeDefinition"))
        field = next(n for n in device["inner"] if n.get("kind") == "FieldDecl")
        assert field["type"]["qualType"] == "int"
        gcc_view = root / "gcc-view.cpp"
        write(gcc_view, mismatch_source + "\nstatic_assert(__is_same(decltype(Device::field), bool));\n")
        run("g++", "-std=c++23", str(gcc_view), "-o", str(root / "gcc-view"))
        print("PASS: Clang AST sees an int field where GCC sees bool under compiler-specific preprocessing")

        # Ordinary C++ compilation silently ignores a theorem in a comment.
        bad_proof = "theorem false_is_true() : Eq(Bool, False, True) = refl(Bool, False).\n"
        write(root / "bad.luca", bad_proof)
        run(str(LUCA), "compile", str(root / "bad.luca"), "-o", str(root / "bad.v"), expected=1)
        write(root / "ignored.cpp", f"/*!luca\n{bad_proof}*/\nint main() {{}}\n")
        run("g++", "-std=c++23", str(root / "ignored.cpp"), "-o", str(root / "ignored"))
        print("PASS: GCC ignores a commented theorem that Luca/Rocq rejects")

        # A delimiter is active for C++ even inside a Luca line comment.
        delimiter = "function identity(b: Bool) -> Bool = b. // */\ntest good = True.\n"
        write(root / "delimiter.luca", delimiter)
        run(str(LUCA), "dump", "ast", str(root / "delimiter.luca"))
        write(root / "delimiter.cpp", f"/*!luca\n{delimiter}*/\nint main() {{}}\n")
        run("g++", "-std=c++23", "-fsyntax-only", str(root / "delimiter.cpp"), expected=1)
        print("PASS: valid Luca can close the containing C++ comment from a Luca line comment")

        spliced = "function half(z: Z) -> Z = z // *\\\n/ 2.\n"
        assert "*/" not in spliced
        write(root / "spliced.luca", spliced)
        run(str(LUCA), "dump", "ast", str(root / "spliced.luca"))
        write(root / "spliced.cpp", f"/*!luca\n{spliced}*/\nint main() {{}}\n")
        run("g++", "-std=c++23", "-fsyntax-only", str(root / "spliced.cpp"), expected=1)
        print("PASS: C++ line splicing can create a comment terminator absent from valid Luca source bytes")

        # re2c itself recognizes this marker as text inside a C++ raw string.
        re2c_input = root / "marker.re"
        write(re2c_input, 'const char* s = R"x(/*!re2c not valid */)x";\n')
        marker_error = run(str(RE2C), "--no-generation-date", "-o", str(root / "marker.cpp"), str(re2c_input), expected=1)
        assert "undefined symbol" in marker_error.stderr
        print("PASS: bundled re2c recognizes its marker inside a host raw string")


if __name__ == "__main__":
    main()
