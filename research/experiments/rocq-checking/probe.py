#!/usr/bin/env python3
"""Probe Rocq checking and source mapping with the current Luca emitter."""

import os
import pathlib
import re
import subprocess
import tempfile


ROOT = pathlib.Path(__file__).resolve().parents[3]
BUILD = pathlib.Path(os.environ.get("LUCA_BUILD_DIR", ROOT / "src/b_/dev"))


def replace_once(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new, 1)


def instrument_emitter():
    text = (ROOT / "src/luca/emit_v.cpp").read_text()
    text = '#include <cstdlib>\n' + text
    text = replace_once(text, 'class v_emitter {', r'''
std::string mark(source_range loc, std::string text) {
  return "\1" + std::to_string(loc.begin) + "," + std::to_string(loc.end) + ";" + text + "\2";
}

class v_emitter {''')
    text = replace_once(text, '      out += text;\n', r'''      auto loc = std::visit([](const auto& x) { return x.loc; }, declaration);
      out += mark(loc, std::move(text));
      if (std::getenv("LUCA_EXPERIMENT_TESTS")) {
        const auto* def = std::get_if<ir::definition>(&declaration);
        if (def && def->role == ir::definition_role::test) {
          auto obligation = "Goal (@Corelib.Init.Logic.eq Corelib.Init.Datatypes.bool " +
            names_.global(def->id) + " Corelib.Init.Datatypes.true).\n" +
            "Proof. exact (@Corelib.Init.Logic.eq_refl Corelib.Init.Datatypes.bool " +
            "Corelib.Init.Datatypes.true). Qed.\n";
          out += mark(mod_.get(def->body).loc, std::move(obligation));
        }
      }
''')
    start = text.index('  std::string term(ir::term_id id) {')
    end = text.index('\n  std::string inductive(', start)
    part = text[start:end]
    part = replace_once(part, '    return std::visit(\n', '    auto result = std::visit(\n')
    part = replace_once(part, '        node.value);\n', '        node.value);\n    return mark(node.loc, std::move(result));\n')
    return text[:start] + part + text[end:]


def unmark(tagged):
    out = bytearray()
    stack = []
    spans = []
    i = 0
    while i < len(tagged):
        if tagged[i] == 1:
            end = tagged.index(b';', i)
            a, b = (int(x) for x in tagged[i + 1:end].split(b','))
            stack.append((len(out), a, b, len(stack)))
            i = end + 1
        elif tagged[i] == 2:
            begin, a, b, depth = stack.pop()
            spans.append((begin, len(out), a, b, depth))
            i += 1
        else:
            out.append(tagged[i])
            i += 1
    assert not stack
    return bytes(out), spans


def map_interval(spans, begin, end):
    candidates = [s for s in spans if s[0] <= begin and end <= s[1]]
    if not candidates:
        return None
    chosen = min(candidates, key=lambda s: (s[1] - s[0], -s[4]))
    return chosen[2], chosen[3]


def map_location(text, spans, diagnostic):
    match = re.search(rb'File "([^"\n]+)", line (\d+), characters (\d+)-(\d+):\r?\nError:', diagnostic)
    if not match:
        return None
    line, first, last = map(int, match.groups()[1:])
    lines = text.splitlines(keepends=True)
    start = sum(map(len, lines[:line - 1]))
    begin, end = start + first, start + last
    # Only enclosing spans. A full containing term is a more defensible fallback
    # than selecting an unrelated overlapping subexpression.
    return begin, end, map_interval(spans, begin, end)


CASES = {
    "valid": "theorem ok() : Eq(Bool, True, True) = refl(Bool, True).\ntest yes = True.\n",
    "wrong_proof": "theorem wrong() : Eq(Bool, True, False) = refl(Bool, True).\n",
    "type_mismatch": "function mismatch() -> Bool = Zero.\n",
    "recursion": "function loop(n: Nat) -> Nat decreases n = loop(n).\n",
    "positivity": "inductive Bad : Type { MkBad(f: Bad -> Bool); }.\n",
    "test_false": "test nope = False.\n",
    "renamed_test": "test fix = False.\n",
    "duplicate": "function id(x: Bool) -> Bool = x.\ntheorem wrong() : Eq(Bool, id(True), id(False)) = refl(Bool, id(True)).\n",
    "unicode_comment": "// 中文🙂\ntheorem wrong() : Eq(Bool, True, False) = refl(Bool, True).\n",
    "non_proposition": "theorem wrong() : Bool = True.\n",
    "computed_test": "function negate(b: Bool) -> Bool = match b { False => True; True => False; }.\ntest nope = negate(True).\n",
    "current_program": (ROOT / "research/experiments/current-ir-backends/example.luca").read_text(),
}

EXPECTED = {
    "wrong_proof": "refl(Bool, True)",
    "type_mismatch": "Zero",
    "recursion": "function loop(n: Nat) -> Nat decreases n = loop(n).",
    "positivity": "inductive Bad : Type { MkBad(f: Bad -> Bool); }.",
    "test_false": "False",
    "renamed_test": "False",
    "duplicate": "refl(Bool, id(True))",
    "unicode_comment": "refl(Bool, True)",
    "non_proposition": "Bool",
    "computed_test": "negate(True)",
}


HARNESS = r'''#include <iostream>
#include <iterator>
#include <string>
#include "luca/emit.hpp"
#include "luca/ir.hpp"
#include "luca/parser.hpp"
int main(int argc, char** argv) {
  try {
    std::string source(std::istreambuf_iterator<char>{std::cin}, {});
    if (argc == 3) {
      auto begin = std::stoull(argv[1]);
      auto end = std::stoull(argv[2]);
      luca::diagnostic diagnostic{{begin, end}, "Rocq could not check this proof"};
      std::cout << luca::render(diagnostic, source, "example.luca");
      return 0;
    }
    auto ast = luca::parse(source);
    auto mod = luca::ir::lower(ast);
    std::cout << luca::emit_v(mod);
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
'''


def build_probe(work):
    (work / "emit_v.cpp").write_text(instrument_emitter())
    (work / "harness.cpp").write_text(HARNESS)
    binary = work / "emit"
    subprocess.run(["g++", "-std=c++23", "-I", str(ROOT / "src"),
                    str(work / "harness.cpp"), str(work / "emit_v.cpp"),
                    str(BUILD / "luca/libluca.a"), "-o", str(binary)], check=True)
    return binary


def run():
    with tempfile.TemporaryDirectory(prefix="luca-rocq-probe-") as tmp:
        work = pathlib.Path(tmp)
        binary = build_probe(work)
        for name, source in CASES.items():
            data = source.encode()
            cli = subprocess.run([str(BUILD / "cli/luca"), "compile", "-"], input=data, capture_output=True, check=True)
            tagged = subprocess.run([str(binary)], input=data, capture_output=True, check=True).stdout
            generated, _ = unmark(tagged)
            assert generated == cli.stdout, f"instrumentation changed generated code: {name}"
            if name in {"test_false", "renamed_test"}:
                (work / "Generated.v").write_bytes(generated)
                baseline = subprocess.run(["rocq", "compile", "-q", "-color", "no", str(work / "Generated.v")],
                                          cwd=work, capture_output=True)
                print(f"\n{name} without obligation: exit={baseline.returncode}")
                assert baseline.returncode == 0
            env = dict(os.environ, LUCA_EXPERIMENT_TESTS="1")
            tagged = subprocess.run([str(binary)], input=data, capture_output=True, env=env, check=True).stdout
            generated, spans = unmark(tagged)
            file = work / "Generated.v"
            file.write_bytes(generated)
            result = subprocess.run(["rocq", "compile", "-q", "-color", "no", str(file)],
                                    cwd=work, capture_output=True)
            diagnostic = result.stdout + result.stderr
            location = map_location(generated, spans, diagnostic)
            print(f"\n{name}: exit={result.returncode}")
            if diagnostic:
                print(diagnostic.decode(errors="replace").strip())
            if location:
                begin, end, mapped = location
                print("generated range:", repr(generated[begin:end].decode()))
                print("mapped source:", None if mapped is None else repr(data[mapped[0]:mapped[1]].decode()))
            if name in {"valid", "current_program"}:
                assert result.returncode == 0
            else:
                assert result.returncode != 0
            if name in EXPECTED:
                assert location and location[2]
                a, b = location[2]
                assert data[a:b].decode() == EXPECTED[name]
                if name == "wrong_proof":
                    rendered = subprocess.run([str(binary), str(a), str(b)], input=data,
                                              capture_output=True, check=True).stdout.decode()
                    assert "example.luca:1:43: error:" in rendered
                    print("\nLuca diagnostic:\n" + rendered, end="")
                    message = diagnostic.split(b"Error:", 1)[1].strip().decode()
                    print("  Rocq: " + message.replace("\n", "\n  "))


if __name__ == "__main__":
    run()
