#!/usr/bin/env python3
"""Research prototype: production AST -> resolved candidate -> Rocq/C++.

This is intentionally not a type checker or a production compiler. The C++
backend is limited to the data and term forms exercised by vector.luca.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path


class Rejected(Exception):
    pass


def need(condition, message):
    if not condition:
        raise Rejected(message)


class Resolver:
    def __init__(self):
        self.names = {name: {"tag": "builtin", "id": rocq} for name, rocq in
                      (("Eq", "eq"), ("refl", "eq_refl"), ("cong", "f_equal"))}
        self.global_count = 0
        self.local_count = 0
        self.decls = []
        self.by_id = {}

    def global_(self, name, kind):
        need(name not in self.names, f"duplicate global: {name}")
        item = {"tag": kind, "id": f"g{self.global_count}", "name": name}
        self.global_count += 1
        self.names[name] = item
        self.by_id[item["id"]] = item
        return item

    def local(self, name):
        item = {"id": f"v{self.local_count}", "name": name}
        self.local_count += 1
        return item

    def binders(self, nodes, env):
        env = dict(env)
        bindings = []
        seen = set()
        for node in nodes:
            need(node["name"] not in seen, f"duplicate binder: {node['name']}")
            seen.add(node["name"])
            ty = self.term(node["type"], env)
            v = self.local(node["name"])
            bindings.append({**v, "type": ty})
            env[node["name"]] = v["id"]
        return bindings, env

    def term(self, node, env):
        k = node["kind"]
        if k == "name":
            name = node["name"]
            if name in env:
                return {"tag": "local", "id": env[name]}
            need(name in self.names, f"unbound name: {name}")
            sym = self.names[name]
            return {"tag": "builtin" if sym["tag"] == "builtin" else "global", "id": sym["id"]}
        if k == "sort":
            return {"tag": "sort", "name": node["name"]}
        if k == "call":
            return {"tag": "app", "fn": self.term(node["callee"], env),
                    "args": [self.term(arg, env) for arg in node["args"]]}
        if k in ("pi", "lambda"):
            nodes = [node["binder"]] if k == "pi" else node["parameters"]
            params, nested = self.binders(nodes, env)
            return {"tag": k, "params": params, "body": self.term(node["body"], nested)}
        if k == "match":
            need(node["return"] is not None, "this prototype requires explicit match motives")
            need(node["branches"], "empty matches unsupported")
            family = None
            branches = []
            seen = set()
            for branch in node["branches"]:
                c = self.names.get(branch["ctor"])
                need(c is not None and c["tag"] == "ctor", f"unknown constructor: {branch['ctor']}")
                need(family is None or family == c["family"], "constructors from different families")
                family = c["family"]
                need(c["id"] not in seen, "duplicate branch")
                seen.add(c["id"])
                need(len(branch["parameters"]) == len(c["fields"]), "wrong branch field count")
                nested = dict(env)
                fields = []
                used = set()
                for name in branch["parameters"]:
                    need(name not in used, f"duplicate branch binder: {name}")
                    used.add(name)
                    v = self.local(name)
                    nested[name] = v["id"]
                    fields.append(v)
                branches.append({"ctor": c["id"], "fields": fields, "body": self.term(branch["body"], nested)})
            fam = self.by_id[family]
            need(seen == {c["id"] for c in fam["ctors"]}, "non-exhaustive match")
            motive_env = dict(env)
            subject = self.local(node["as"] or "motive_subject")
            if node["as"]:
                motive_env[node["as"]] = subject["id"]
            indices = []
            if node["in"]:
                need(node["in"]["family"] == fam["name"], "wrong family in match motive")
                need(len(node["in"]["indices"]) == fam["indices"], "wrong number of motive indices")
                used = {node["as"]} if node["as"] else set()
                for name in node["in"]["indices"]:
                    need(name not in used, f"duplicate motive binder: {name}")
                    used.add(name)
                    v = self.local(name)
                    indices.append(v)
                    motive_env[name] = v["id"]
            return {"tag": "match", "scrutinee": self.term(node["scrutinee"], env),
                    "family": family, "subject": subject, "indices": indices,
                    "has_in": node["in"] is not None,
                    "motive": self.term(node["return"], motive_env), "branches": branches}
        raise Rejected(f"unsupported expression: {k}")

    def add(self, node):
        k = node["kind"]
        if k == "inductive":
            d = self.global_(node["name"], "inductive")
            params, env = self.binders(node["parameters"], {})
            d["params"] = params
            d["type"] = self.term(node["type"], env)
            signature = d["type"]
            d["indices"] = 0
            while signature["tag"] == "pi":
                d["indices"] += len(signature["params"])
                signature = signature["body"]
            need(signature == {"tag": "sort", "name": "Type"}, "only explicit Type families supported")
            d["ctors"] = []
            for ctor in node["constructors"]:
                c = self.global_(ctor["name"], "ctor")
                c["family"] = d["id"]
                c["fields"], nested = self.binders(ctor["parameters"], env)
                if ctor["type"] is None:
                    need(d["indices"] == 0, "indexed constructor requires result")
                    c["result"] = {"tag": "app", "fn": {"tag": "global", "id": d["id"]},
                                   "args": [{"tag": "local", "id": p["id"]} for p in params]}
                else:
                    c["result"] = self.term(ctor["type"], nested)
                d["ctors"].append(c)
            self.decls.append(d)
        elif k in ("function", "theorem"):
            d = self.global_(node["name"], k)
            d["params"], env = self.binders(node["parameters"], {})
            d["type"] = self.term(node["type"], env)
            if k == "theorem":
                t = d["type"]
                need(t["tag"] == "app" and t["fn"] == {"tag": "builtin", "id": "eq"},
                     "theorem must have an explicit Eq proposition in this prototype")
            dec = node["decreases"]
            need(dec is None or dec in env, "decreases must name a parameter")
            d["decreases"] = env[dec] if dec is not None else None
            d["body"] = self.term(node["body"], env)
            self.decls.append(d)
        elif k == "test":
            d = self.global_(node["name"], "test")
            d["body"] = self.term(node["body"], {})
            self.decls.append(d)
        else:
            raise Rejected(f"unsupported declaration: {k}")


def rocq_bindings(params):
    return " ".join(f"({p['id']} : {rocq_term(p['type'])})" for p in params)


def rocq_term(t):
    k = t["tag"]
    if k == "local":
        return t["id"]
    if k in ("global", "builtin"):
        return "(@" + t["id"] + ")"
    if k == "sort":
        return t["name"]
    if k == "app":
        return "(" + " ".join([rocq_term(t["fn"])] + [rocq_term(a) for a in t["args"]]) + ")"
    if k in ("pi", "lambda"):
        quantifier = "forall" if k == "pi" else "fun"
        separator = "," if k == "pi" else " =>"
        return f"({quantifier} {rocq_bindings(t['params'])}{separator} {rocq_term(t['body'])})"
    if k == "match":
        fam = symbols[t["family"]]
        in_clause = ""
        if t["has_in"]:
            names = ["_"] * len(fam["params"]) + [x["id"] for x in t["indices"]]
            in_clause = " in " + " ".join([fam["id"]] + names)
        cases = []
        for b in t["branches"]:
            pats = ["_"] * len(fam["params"]) + [x["id"] for x in b["fields"]]
            cases.append("| " + " ".join([b["ctor"]] + pats) + " => " + rocq_term(b["body"]))
        return (f"(match {rocq_term(t['scrutinee'])} as {t['subject']['id']}{in_clause} "
                f"return {rocq_term(t['motive'])} with {' '.join(cases)} end)")
    raise Rejected(f"Rocq cannot print {k}")


def emit_rocq(resolver):
    lines = ["Set Universe Polymorphism."]
    for d in resolver.decls:
        k = d["tag"]
        if k == "inductive":
            lines.append(f"Inductive {d['id']} {rocq_bindings(d['params'])} : {rocq_term(d['type'])} :=")
            for i, c in enumerate(d["ctors"]):
                end = "." if i == len(d["ctors"]) - 1 else ""
                lines.append(f"| {c['id']} {rocq_bindings(c['fields'])} : {rocq_term(c['result'])}{end}")
        elif k in ("function", "theorem"):
            prefix = "Fixpoint" if d["decreases"] else "Definition"
            struct = f" {{struct {d['decreases']}}}" if d["decreases"] else ""
            lines.append(f"{prefix} {d['id']} {rocq_bindings(d['params'])}{struct} : "
                         f"{rocq_term(d['type'])} := {rocq_term(d['body'])}.")
        elif k == "test":
            lines.append(f"Definition {d['id']} : @{resolver.names['Bit']['id']} := {rocq_term(d['body'])}.")
    for d in resolver.decls:
        if d["tag"] in ("function", "theorem", "test"):
            lines.append(f"Print Assumptions {d['id']}.")
    return "\n".join(lines) + "\n"


class Cpp:
    def __init__(self, resolver, fault=False):
        self.r = resolver
        self.fault = fault
        self.current = None
        self.tags = {c["id"]: i for i, c in enumerate(
            c for d in resolver.decls if d["tag"] == "inductive" for c in d["ctors"])}
        # No general type/relevance analysis exists here. Keep this backend slice explicit.
        families = [(d["name"], len(d["params"]), d["indices"],
                     [(c["name"], len(c["fields"])) for c in d["ctors"]])
                    for d in resolver.decls if d["tag"] == "inductive"]
        need(families == [("N", 0, 0, [("Z", 0), ("S", 1)]),
                          ("Bit", 0, 0, [("Off", 0), ("On", 0)]),
                          ("Vec", 1, 1, [("Nil", 0), ("Cons", 3)])],
             "C++ backend supports only the experiment's N/Bit/Vec declarations")

    def call(self, sym, args, level):
        item = self.r.by_id[sym]
        if item["tag"] == "ctor":
            n = len(self.r.by_id[item["family"]]["params"])
            need(len(args) == n + len(item["fields"]), f"wrong constructor arity: {item['name']}")
            return f"Value{{{self.tags[sym]}, {{{', '.join(self.term(x, level) for x in args[n:])}}}}}"
        need(item["tag"] == "function", f"unsupported executable global: {item['name']}")
        need(len(args) == len(item["params"]), f"wrong function arity: {item['name']}")
        return f"{sym}({', '.join(self.term(x, level) for x in args)})"

    def term(self, t, level):
        k = t["tag"]
        if k == "local":
            return t["id"]
        if k == "global":
            return self.call(t["id"], [], level)
        if k == "app":
            need(t["fn"]["tag"] == "global", "only direct runtime calls supported")
            return self.call(t["fn"]["id"], t["args"], level)
        if k == "match":
            indent = "  " * level
            inside = indent + "  "
            case_indent = inside + "  "
            body_indent = case_indent + "  "
            lines = ["([&]() -> Value {",
                     f"{inside}const Value matched = {self.term(t['scrutinee'], level + 1)};",
                     f"{inside}switch (matched.tag) {{"]
            for b in t["branches"]:
                lines.append(f"{case_indent}case {self.tags[b['ctor']]}: {{")
                for i, field in enumerate(b["fields"]):
                    lines.append(f"{body_indent}[[maybe_unused]] const Value {field['id']} = matched.fields.at({i});")
                if self.fault and self.current == "negate" and self.r.by_id[b["ctor"]]["name"] == "Off":
                    body = f"Value{{{self.tags[b['ctor']]}, {{}}}}"
                else:
                    body = self.term(b["body"], level + 3)
                lines.extend([f"{body_indent}return {body};", f"{case_indent}}}"])
            lines.extend([f"{inside}}}", f'{inside}throw std::runtime_error("bad tag");', f"{indent}}}())"])
            return "\n".join(lines)
        raise Rejected(f"unsupported executable term: {k}")

    def emit(self):
        tags = ", ".join(f"{value}={self.r.by_id[key]['name']}" for key, value in self.tags.items())
        lines = ["#include <stdexcept>", "#include <vector>", "#include <iostream>", "",
                 f"// Constructor tags: {tags}",
                 "struct Value {", "  int tag;", "  std::vector<Value> fields;", "};"]
        for d in self.r.decls:
            if d["tag"] in ("function", "test"):
                self.current = d["name"]
                params = ", ".join(f"[[maybe_unused]] Value {p['id']}" for p in d.get("params", []))
                lines.extend(["", f"// LUCA: {d['name']}", f"Value {d['id']}({params}) {{",
                              f"  return {self.term(d['body'], 1)};", "}"])
        return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("parser", type=Path)
    ap.add_argument("source", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--fault-cpp", action="store_true")
    args = ap.parse_args()
    parsed = subprocess.run([str(args.parser), str(args.source)], check=True, text=True, capture_output=True)
    resolver = Resolver()
    for declaration in json.loads(parsed.stdout):
        resolver.add(declaration)
    global symbols
    symbols = resolver.by_id
    rocq = emit_rocq(resolver)
    cpp = Cpp(resolver, args.fault_cpp)
    native = cpp.emit()
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / "candidate.json").write_text(json.dumps(resolver.decls, indent=2) + "\n")
    (args.out / "Generated.v").write_text(rocq)
    (args.out / "generated.cpp").write_text(native)
    (args.out / "metadata.json").write_text(json.dumps({
        "names": {key: value["id"] for key, value in resolver.names.items()},
        "tags": {resolver.by_id[key]["name"]: value for key, value in cpp.tags.items()},
        "roots": sum(d["tag"] in ("function", "theorem", "test") for d in resolver.decls),
        "tests": [d["id"] for d in resolver.decls if d["tag"] == "test"],
    }, indent=2) + "\n")


if __name__ == "__main__":
    try:
        main()
    except (Rejected, OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"rejected: {error}", file=sys.stderr)
        if isinstance(error, subprocess.CalledProcessError):
            print(error.stderr, file=sys.stderr)
        sys.exit(1)
