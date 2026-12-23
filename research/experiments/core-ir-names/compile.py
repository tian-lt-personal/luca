#!/usr/bin/env python3
"""Research-only target-aware names for the core-ir prototype."""
import argparse
import copy
import hashlib
import importlib.util
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
BASE = HERE.parent / "core-ir"
spec = importlib.util.spec_from_file_location("core_ir_experiment", BASE / "compile.py")
core = importlib.util.module_from_spec(spec)
spec.loader.exec_module(core)

CPP_KEYWORDS = set("""alignas alignof and and_eq asm auto bitand bitor bool break case catch char char8_t
char16_t char32_t class compl concept const consteval constexpr constinit const_cast continue co_await
co_return co_yield decltype default delete do double dynamic_cast else enum explicit export extern false
float for friend goto if inline int long mutable namespace new noexcept not not_eq nullptr operator or or_eq
private protected public register reinterpret_cast requires return short signed sizeof static static_assert
static_cast struct switch template this thread_local throw true try typedef typeid typename union unsigned
using virtual void volatile wchar_t while xor xor_eq""".split())
IDENTIFIER = re.compile(r"^[A-Za-z_][A-Za-z_0-9]*$")
BUILTINS = {"eq": "Corelib.Init.Logic.eq", "eq_refl": "Corelib.Init.Logic.eq_refl",
            "f_equal": "Corelib.Init.Logic.f_equal"}


class Resolver(core.Resolver):
    def term(self, node, env):
        result = super().term(node, env)
        if node["kind"] == "match":
            result["subject"]["synthetic"] = node["as"] is None
        return result


class RocqNames:
    def __init__(self, scratch):
        self.scratch = scratch
        self.cache = {}

    def valid(self, name, global_):
        key = (name, global_)
        if key in self.cache:
            return self.cache[key]
        if not IDENTIFIER.fullmatch(name) or name == "_":
            self.cache[key] = False
            return False
        ty = "Corelib.Init.Datatypes.bool"
        true = "Corelib.Init.Datatypes.true"
        if global_:
            source = f"Definition {name} : {ty} := {true}.\n"
        else:
            source = f"Definition luca_name_probe ({name} : {ty}) : {ty} := {name}.\n"
        path = self.scratch / "Probe.v"
        path.write_text(source)
        proc = subprocess.run(["rocq", "compile", "-q", path.name], cwd=self.scratch,
                              text=True, capture_output=True)
        self.cache[key] = proc.returncode == 0
        return self.cache[key]


class CppNames:
    def __init__(self, compiler):
        command = shlex.split(compiler)
        core.need(command, "CXX must name a compiler")
        probe = subprocess.run(command + ["-std=c++23", "-O2", "-dM", "-E", "-x", "c++", "-"],
                               input="#include <stdexcept>\n#include <vector>\n#include <iostream>\n",
                               text=True, capture_output=True, check=True)
        self.macros = set(re.findall(r"^#define\s+([A-Za-z_][A-Za-z_0-9]*)", probe.stdout, re.M))
        self.compiler = subprocess.run(command + ["--version"], capture_output=True,
                                       text=True, check=True).stdout.splitlines()[0]
        self.macro_hash = hashlib.sha256("\n".join(sorted(probe.stdout.splitlines())).encode()).hexdigest()

    def valid(self, name, global_):
        if not IDENTIFIER.fullmatch(name) or name in CPP_KEYWORDS or name in self.macros:
            return False
        # All source globals are emitted inside a user namespace, not at global scope.
        if "__" in name or re.match(r"^_[A-Z]", name):
            return False
        return True


def globals_in_order(resolver):
    for d in resolver.decls:
        yield d
        if d["tag"] == "inductive":
            yield from d["ctors"]


def references(nodes):
    refs = set()
    def walk(x):
        if isinstance(x, list):
            for y in x:
                walk(y)
        elif isinstance(x, dict):
            if x.get("tag") in ("local", "global"):
                refs.add(x["id"])
            if x.get("tag") == "match":
                refs.add(x["family"])
                refs.update(b["ctor"] for b in x["branches"])
            for y in x.values():
                walk(y)
    walk(nodes)
    return refs


def binder_names(nodes):
    names = set()
    def walk(x):
        if isinstance(x, list):
            for y in x:
                walk(y)
        elif isinstance(x, dict):
            if str(x.get("id", "")).startswith("v") and "name" in x:
                names.add(x["name"])
            for y in x.values():
                walk(y)
    walk(nodes)
    return names


def fallback(original, valid, unavailable, global_):
    if original == "_":
        base = "luca_underscore"
    elif original.startswith("_") or "__" in original:
        base = "luca_" + re.sub(r"_+", "_", original).strip("_")
    else:
        base = original + "_luca"
    index = 0
    while True:
        candidate = base if index == 0 else f"{base}_{index}"
        if candidate not in unavailable and valid(candidate, global_):
            return candidate
        index += 1


class Allocator:
    def __init__(self, resolver, rules):
        self.r = resolver
        self.rules = rules
        self.mapping = {}
        self.original = {}
        self.roles = {}
        self.synthetic = set()
        self.unqualified = set()
        entries = list(globals_in_order(resolver))
        safe = {e["name"] for e in entries if rules.valid(e["name"], True)}
        used = set()
        # Reserve every usable original first, so a fallback cannot steal it.
        for e in entries:
            if rules.valid(e["name"], True):
                name = e["name"]
            else:
                name = fallback(e["name"], rules.valid, used | safe, True)
            core.need(name not in used, "global allocator produced a collision")
            used.add(name)
            self.mapping[e["id"]] = name
            self.original[e["id"]] = e["name"]
            self.roles[e["id"]] = e["tag"]
        for d in resolver.decls:
            self.unqualified = {d["id"]} if isinstance(rules, RocqNames) else set()
            if d["tag"] == "inductive":
                if isinstance(rules, RocqNames):
                    self.unqualified.update(c["id"] for c in d["ctors"])
                tails = [d["type"]] + [{"tag": "global", "id": c["id"]} for c in d["ctors"]]
                tails += [item for c in d["ctors"] for item in ([x["type"] for x in c["fields"]] + [c["result"]])]
                env = self.bind(d["params"], {}, tails)
                self.term(d["type"], env)
                for c in d["ctors"]:
                    fields = self.bind(c["fields"], env, [c["result"]])
                    self.term(c["result"], fields)
            elif d["tag"] in ("function", "theorem"):
                tails = [d["type"], d["body"]]
                if d["decreases"]:
                    tails.append({"tag": "local", "id": d["decreases"]})
                env = self.bind(d["params"], {}, tails)
                self.term(d["type"], env)
                self.term(d["body"], env)
            elif d["tag"] == "test":
                self.term(d["body"], {})

    def bind(self, bindings, outer, tails):
        env = dict(outer)
        group = set()
        for index, b in enumerate(bindings):
            if "type" in b:
                self.term(b["type"], env)
            remaining = [x["type"] for x in bindings[index + 1:] if "type" in x] + tails
            refs = references(remaining)
            unavailable = group | {env[x] for x in refs if x in env}
            unavailable |= {self.mapping[x] for x in refs if x in self.unqualified}
            requested = b["name"]
            if self.rules.valid(requested, False) and requested not in unavailable:
                target = requested
            else:
                protected = binder_names(remaining) | {x["name"] for x in bindings[index + 1:]}
                target = fallback(requested, self.rules.valid, unavailable | protected, False)
            self.mapping[b["id"]] = target
            self.original[b["id"]] = requested
            self.roles[b["id"]] = "binder"
            if b.get("synthetic"):
                self.synthetic.add(b["id"])
            group.add(target)
            env[b["id"]] = target
        return env

    def term(self, t, env):
        k = t["tag"]
        if k in ("local", "global", "builtin", "sort"):
            return
        if k == "app":
            self.term(t["fn"], env)
            for arg in t["args"]:
                self.term(arg, env)
            return
        if k in ("pi", "lambda"):
            nested = self.bind(t["params"], env, [t["body"]])
            self.term(t["body"], nested)
            return
        if k == "match":
            self.term(t["scrutinee"], env)
            motive_env = self.bind([t["subject"]] + t["indices"], env, [t["motive"]])
            self.term(t["motive"], motive_env)
            for branch in t["branches"]:
                branch_env = self.bind(branch["fields"], env, [branch["body"]])
                self.term(branch["body"], branch_env)
            return
        raise core.Rejected(f"unsupported term for name allocation: {k}")


def rename(x, mapping, rocq=False):
    if isinstance(x, list):
        for y in x:
            rename(y, mapping, rocq)
    elif isinstance(x, dict):
        tag = x.get("tag")
        for key, value in list(x.items()):
            if key == "id" and tag == "builtin" and rocq:
                x[key] = BUILTINS[value]
            elif key in ("id", "family", "ctor", "decreases") and isinstance(value, str):
                x[key] = mapping.get(value, value)
            else:
                rename(value, mapping, rocq)


def target_resolver(original, mapping, rocq=False):
    result = copy.deepcopy(original)
    rename(result.decls, mapping, rocq)
    result.by_id = {item["id"]: item for item in globals_in_order(result)}
    for name, item in result.names.items():
        if item["tag"] != "builtin":
            result.names[name] = result.by_id[item["id"]]
    return result


class NamedRocq:
    def __init__(self, resolver, module):
        self.r = resolver
        self.module = module
        self.current = None

    def global_name(self, ident):
        # Rocq has not yet installed the inductive or fixpoint being defined.
        return ident if ident == self.current else f"{self.module}.{ident}"

    def bindings(self, params):
        return " ".join(f"({p['id']} : {self.term(p['type'])})" for p in params)

    def term(self, t):
        k = t["tag"]
        if k == "local":
            return t["id"]
        if k == "global":
            return f"(@{self.global_name(t['id'])})"
        if k == "builtin":
            return f"(@{t['id']})"
        if k == "sort":
            return t["name"]
        if k == "app":
            return "(" + " ".join([self.term(t["fn"])] + [self.term(a) for a in t["args"]]) + ")"
        if k in ("pi", "lambda"):
            quantifier = "forall" if k == "pi" else "fun"
            separator = "," if k == "pi" else " =>"
            return f"({quantifier} {self.bindings(t['params'])}{separator} {self.term(t['body'])})"
        if k == "match":
            fam = self.r.by_id[t["family"]]
            in_clause = ""
            if t["has_in"]:
                names = ["_"] * len(fam["params"]) + [x["id"] for x in t["indices"]]
                in_clause = " in " + " ".join([self.global_name(fam["id"])] + names)
            cases = []
            for b in t["branches"]:
                pats = ["_"] * len(fam["params"]) + [x["id"] for x in b["fields"]]
                cases.append("| " + " ".join([self.global_name(b["ctor"])] + pats) + " => " + self.term(b["body"]))
            return (f"(match {self.term(t['scrutinee'])} as {t['subject']['id']}{in_clause} "
                    f"return {self.term(t['motive'])} with {' '.join(cases)} end)")
        raise core.Rejected(f"Rocq cannot print {k}")

    def emit(self):
        lines = ["Set Universe Polymorphism.", f"Module {self.module}."]
        for d in self.r.decls:
            self.current = d["id"]
            k = d["tag"]
            if k == "inductive":
                lines.append(f"Inductive {d['id']} {self.bindings(d['params'])} : {self.term(d['type'])} :=")
                for i, c in enumerate(d["ctors"]):
                    end = "." if i == len(d["ctors"]) - 1 else ""
                    lines.append(f"| {c['id']} {self.bindings(c['fields'])} : {self.term(c['result'])}{end}")
            elif k in ("function", "theorem"):
                prefix = "Fixpoint" if d["decreases"] else "Definition"
                struct = f" {{struct {d['decreases']}}}" if d["decreases"] else ""
                lines.append(f"{prefix} {d['id']} {self.bindings(d['params'])}{struct} : "
                             f"{self.term(d['type'])} := {self.term(d['body'])}.")
            elif k == "test":
                bit = self.global_name(self.r.names["Bit"]["id"])
                lines.append(f"Definition {d['id']} : @{bit} := {self.term(d['body'])}.")
        self.current = None
        for d in self.r.decls:
            if d["tag"] in ("function", "theorem", "test"):
                lines.append(f"Print Assumptions {self.global_name(d['id'])}.")
        lines.append(f"End {self.module}.")
        return "\n".join(lines) + "\n"


class NamedCpp(core.Cpp):
    def __init__(self, resolver, namespace, value_type, helper):
        super().__init__(resolver)
        self.namespace = namespace
        self.value_type = value_type
        self.helper = helper

    def call(self, sym, args, level):
        item = self.r.by_id[sym]
        if item["tag"] == "ctor":
            n = len(self.r.by_id[item["family"]]["params"])
            core.need(len(args) == n + len(item["fields"]), f"wrong constructor arity: {item['name']}")
            fields = ", ".join(self.term(x, level) for x in args[n:])
            return f"::{self.namespace}::{sym}({fields})"
        core.need(item["tag"] == "function", f"unsupported executable global: {item['name']}")
        core.need(len(args) == len(item["params"]), f"wrong function arity: {item['name']}")
        return f"::{self.namespace}::{sym}({', '.join(self.term(x, level) for x in args)})"

    def term(self, t, level):
        if t["tag"] != "match":
            return super().term(t, level)
        indent = "  " * level
        inside = indent + "  "
        case_indent = inside + "  "
        body_indent = case_indent + "  "
        temp = self.helper
        ty = self.value_type
        lines = [f"([&]() -> {ty} {{",
                 f"{inside}const {ty} {temp} = {self.term(t['scrutinee'], level + 1)};",
                 f"{inside}switch ({temp}.tag) {{"]
        for branch in t["branches"]:
            lines.append(f"{case_indent}case {self.tags[branch['ctor']]}: {{")
            for i, field in enumerate(branch["fields"]):
                lines.append(f"{body_indent}[[maybe_unused]] const {ty} {field['id']} = {temp}.fields.at({i});")
            lines.extend([f"{body_indent}return {self.term(branch['body'], level + 3)};", f"{case_indent}}}"])
        lines.extend([f"{inside}}}", f'{inside}throw ::std::runtime_error("bad tag");', f"{indent}}}())"])
        return "\n".join(lines)

    def emit(self):
        tags = ", ".join(f"{value}={self.r.by_id[key]['name']}" for key, value in self.tags.items())
        ty = self.value_type
        lines = ["#include <stdexcept>", "#include <vector>", "#include <iostream>", "",
                 f"namespace {self.namespace} {{", "", f"// Constructor tags: {tags}",
                 f"struct {ty} {{", "  int tag;", f"  ::std::vector<{ty}> fields;", "};"]
        for d in self.r.decls:
            if d["tag"] == "inductive":
                lines.extend(["", f"// LUCA: {d['name']}", f"using {d['id']} = {ty};"])
                for c in d["ctors"]:
                    params = ", ".join(f"{ty} {p['id']}" for p in c["fields"])
                    fields = ", ".join(p["id"] for p in c["fields"])
                    lines.extend(["", f"{ty} {c['id']}({params}) {{",
                                  f"  return {ty}{{{self.tags[c['id']]}, {{{fields}}}}};", "}"])
            elif d["tag"] in ("function", "test"):
                self.current = d["name"]
                params = ", ".join(f"[[maybe_unused]] {ty} {p['id']}" for p in d.get("params", []))
                lines.extend(["", f"// LUCA: {d['name']}", f"{ty} {d['id']}({params}) {{",
                              f"  return {self.term(d['body'], 1)};", "}"])
        lines.extend(["", f"}}  // namespace {self.namespace}"])
        return "\n".join(lines) + "\n"


def fresh(preferred, rules, unavailable, global_):
    candidate = preferred
    index = 0
    while candidate in unavailable or not rules.valid(candidate, global_):
        index += 1
        candidate = f"{preferred}_{index}"
    return candidate


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("parser", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    parsed = subprocess.run([str(args.parser), str(args.source)], check=True, text=True, capture_output=True)
    resolver = Resolver()
    for declaration in json.loads(parsed.stdout):
        resolver.add(declaration)
    with tempfile.TemporaryDirectory(prefix="luca-rocq-names-") as scratch:
        rocq_rules = RocqNames(Path(scratch))
        rocq = Allocator(resolver, rocq_rules)
        rocq_module = fresh("LucaGenerated", rocq_rules, set(rocq.mapping.values()), True)
    cpp_rules = CppNames(os.environ.get("CXX", "c++"))
    fixed_tokens = {"std", "vector", "runtime_error", "tag", "fields", "at"}
    core.need(not (fixed_tokens & cpp_rules.macros),
              f"runtime identifiers hidden by macros: {sorted(fixed_tokens & cpp_rules.macros)}")
    cpp = Allocator(resolver, cpp_rules)
    used = set(cpp.mapping.values())
    namespace = fresh("luca_program", cpp_rules, used, True)
    value_type = fresh("luca_value", cpp_rules, used | {namespace}, False)
    helper = fresh("luca_match", cpp_rules, used | {namespace, value_type}, False)
    rocq_resolver = target_resolver(resolver, rocq.mapping, rocq=True)
    cpp_resolver = target_resolver(resolver, cpp.mapping)
    rocq_output = NamedRocq(rocq_resolver, rocq_module).emit()
    backend = NamedCpp(cpp_resolver, namespace, value_type, helper)
    native = backend.emit()
    rows = [{"id": ident, "role": rocq.roles[ident], "source": source,
             "rocq": rocq.mapping[ident], "cpp": cpp.mapping[ident],
             "synthetic": ident in rocq.synthetic}
            for ident, source in rocq.original.items()]
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / "candidate.json").write_text(json.dumps(resolver.decls, indent=2) + "\n")
    (args.out / "Generated.v").write_text(rocq_output)
    (args.out / "generated.cpp").write_text(native)
    (args.out / "names.json").write_text(json.dumps(rows, indent=2) + "\n")
    (args.out / "metadata.json").write_text(json.dumps({
        "rocq_names": {key: f"{rocq_module}.{item['id']}" if item["tag"] != "builtin" else item["id"]
                       for key, item in rocq_resolver.names.items()},
        "cpp_names": {key: f"::{namespace}::{item['id']}" for key, item in cpp_resolver.names.items()
                      if item["tag"] in ("inductive", "ctor", "function", "test")},
        "tags": {cpp_resolver.by_id[key]["name"]: value for key, value in backend.tags.items()},
        "rocq_tests": [f"{rocq_module}.{d['id']}" for d in rocq_resolver.decls if d["tag"] == "test"],
        "cpp_tests": [f"::{namespace}::{d['id']}" for d in cpp_resolver.decls if d["tag"] == "test"],
        "roots": sum(d["tag"] in ("function", "theorem", "test") for d in resolver.decls),
        "rocq_version": subprocess.run(["rocq", "--version"], capture_output=True,
                                        text=True, check=True).stdout.splitlines()[0],
        "cpp_compiler": cpp_rules.compiler, "cpp_macro_hash": cpp_rules.macro_hash,
        "macro_conflicts": sorted({item["name"] for item in globals_in_order(resolver)
                                   if item["name"] in cpp_rules.macros}),
        "rocq_module": rocq_module, "cpp_namespace": namespace,
        "cpp_value_type": f"::{namespace}::{value_type}", "cpp_helper": helper,
    }, indent=2) + "\n")


if __name__ == "__main__":
    try:
        main()
    except (core.Rejected, OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"rejected: {error}", file=sys.stderr)
        if isinstance(error, subprocess.CalledProcessError):
            print(error.stderr, file=sys.stderr)
        sys.exit(1)
