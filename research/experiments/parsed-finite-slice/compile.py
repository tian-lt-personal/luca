#!/usr/bin/env python3
"""Research-only finite subset: parsed AST -> resolved IR -> Rocq and C++."""
import argparse
import copy
import itertools
import json
import subprocess
import sys
from pathlib import Path


class Rejected(Exception):
    pass


def require(condition, message):
    if not condition:
        raise Rejected(message)


def name(node):
    require(node["kind"] == "name", "expected a name")
    return node["name"]


class Compiler:
    def __init__(self):
        self.symbols = {}
        self.claimed = {"Eq", "refl"}
        self.types = []
        self.functions = []
        self.theorems = []
        self.tests = []
        self.var_id = 0
        boolean = self.new_type("Bool", ["BFalse", "BTrue"], builtin=True)
        self.boolean = boolean

    def claim(self, source):
        require(source not in self.claimed, f"duplicate or reserved name: {source}")
        self.claimed.add(source)

    def fresh_var(self):
        result = f"v{self.var_id}"
        self.var_id += 1
        return result

    def new_type(self, source, constructors, builtin=False):
        self.claim(source)
        typ = {"kind": "type", "source": source, "cpp": f"T{len(self.types)}",
               "rocq": "bool" if builtin else f"T{len(self.types)}", "ctors": []}
        self.symbols[source] = typ
        self.types.append(typ)
        for index, ctor in enumerate(constructors):
            self.claim(ctor)
            c = {"kind": "ctor", "source": ctor, "type": typ, "index": index,
                 "cpp": f"K{index}",
                 "rocq": ("false" if index == 0 else "true") if builtin else f"C{len(self.types)-1}_{index}"}
            typ["ctors"].append(c)
            self.symbols[ctor] = c
        return typ

    def type_of(self, node):
        source = name(node)
        result = self.symbols.get(source)
        require(result is not None and result["kind"] == "type", f"unknown finite type: {source}")
        return result

    def parameters(self, items):
        env, params = {}, []
        for item in items:
            source = item["name"]
            require(source not in env, f"duplicate parameter: {source}")
            require(source not in self.claimed, f"global name shadowing is unsupported: {source}")
            var = {"kind": "var", "source": source, "type": self.type_of(item["type"]), "id": self.fresh_var()}
            env[source] = var
            params.append(var)
        return env, params

    def resolve(self, source, env):
        result = env.get(source, self.symbols.get(source))
        require(result is not None, f"unbound name: {source}")
        return result

    def term(self, node, env):
        kind = node["kind"]
        if kind == "name":
            value = self.resolve(node["name"], env)
            if value["kind"] in ("var", "ctor"):
                return {"kind": value["kind"], "symbol": value, "type": value["type"]}
            if value["kind"] == "function" and not value["params"]:
                return {"kind": "call", "function": value, "args": [], "type": value["type"]}
            raise Rejected(f"not a value: {node['name']}")
        if kind == "call":
            callee = self.resolve(name(node["callee"]), env)
            require(callee["kind"] == "function", "callee is not a function")
            args = [self.term(a, env) for a in node["args"]]
            require(len(args) == len(callee["params"]), "wrong argument count")
            for arg, param in zip(args, callee["params"], strict=True):
                require(arg["type"] is param["type"], "argument type mismatch")
            return {"kind": "call", "function": callee, "args": args, "type": callee["type"]}
        if kind == "match":
            result_type = self.type_of(node["return"]) if node["return"] is not None else None
            scrutinee, binder, cases = self.cases(node, env, self.term)
            if result_type is None:
                # The finite fragment has nonempty types and exhaustive matches.
                result_type = cases[0][1]["type"]
            for _, body in cases:
                require(body["type"] is result_type, "match branch type mismatch")
            return {"kind": "match", "scrutinee": scrutinee, "binder": binder, "cases": cases, "type": result_type}
        raise Rejected(f"unsupported executable expression: {kind}")

    def cases(self, node, env, translate):
        scrutinee = self.term(node["scrutinee"], env)
        typ = scrutinee["type"]
        require(node["as"] is None or node["as"] not in self.claimed,
                "global name shadowing in a match motive is unsupported")
        binder = {"kind": "var", "type": typ, "id": self.fresh_var()}
        branches, seen = [], set()
        for case in node["branches"]:
            ctor = self.symbols.get(case["ctor"])
            require(ctor is not None and ctor["kind"] == "ctor" and ctor["type"] is typ,
                    f"wrong constructor in match: {case['ctor']}")
            require(not case["parameters"], "constructor fields are unsupported")
            require(ctor["source"] not in seen, "duplicate match branch")
            seen.add(ctor["source"])
            branches.append((ctor, translate(case["body"], env)))
        require(len(seen) == len(typ["ctors"]), "non-exhaustive match")
        return scrutinee, binder, branches

    def proposition(self, node, env):
        require(node["kind"] == "call" and name(node["callee"]) == "Eq" and len(node["args"]) == 3,
                "only Eq propositions are supported")
        typ = self.type_of(node["args"][0])
        lhs = self.term(node["args"][1], env)
        rhs = self.term(node["args"][2], env)
        require(lhs["type"] is typ and rhs["type"] is typ, "Eq operand type mismatch")
        return {"type": typ, "lhs": lhs, "rhs": rhs}

    def proof(self, node, env):
        if node["kind"] == "call" and name(node["callee"]) == "refl":
            require(len(node["args"]) == 2, "refl requires two arguments")
            typ = self.type_of(node["args"][0])
            value = self.term(node["args"][1], env)
            require(value["type"] is typ, "refl operand type mismatch")
            return {"kind": "refl", "type": typ, "value": value}
        require(node["kind"] == "match", "only refl and proof matches are supported")
        require(node["return"] is not None, "proof matches require an explicit motive in this experiment")
        scrutinee, binder, cases = self.cases(node, env, self.proof)
        motive_env = dict(env)
        if node["as"] is not None:
            motive_env[node["as"]] = binder
        motive = self.proposition(node["return"], motive_env)
        return {"kind": "proof_match", "scrutinee": scrutinee, "binder": binder, "cases": cases, "motive": motive}

    def add(self, d):
        kind = d["kind"]
        if kind == "inductive":
            require(not d["parameters"] and d["type"] == {"kind": "sort", "name": "Type"},
                    "only unparameterized finite Type inductives are supported")
            require(d["constructors"], "empty inductives are unsupported")
            for c in d["constructors"]:
                require(not c["parameters"] and (c["type"] is None or name(c["type"]) == d["name"]),
                        "only nullary constructors are supported")
            self.new_type(d["name"], [c["name"] for c in d["constructors"]])
        elif kind == "function":
            self.claim(d["name"])
            env, params = self.parameters(d["parameters"])
            typ = self.type_of(d["type"])
            body = self.term(d["body"], env)
            require(body["type"] is typ, "function result type mismatch")
            fn = {"kind": "function", "source": d["name"], "id": f"F{len(self.functions)}",
                  "params": params, "type": typ, "body": body}
            self.functions.append(fn)
            self.symbols[d["name"]] = fn
        elif kind == "theorem":
            self.claim(d["name"])
            env, params = self.parameters(d["parameters"])
            proposition = self.proposition(d["type"], env)
            body = self.proof(d["body"], env)
            self.theorems.append({"source": d["name"], "id": f"TH{len(self.theorems)}", "params": params,
                                  "proposition": proposition, "body": body})
        elif kind == "test":
            self.claim(d["name"])
            body = self.term(d["body"], {})
            require(body["type"] is self.boolean, "test must return Bool")
            self.tests.append({"source": d["name"], "id": f"TEST{len(self.tests)}", "body": body})
        else:
            raise Rejected(f"unsupported declaration: {kind}")


def rocq_term(node):
    k = node["kind"]
    if k == "var":
        return node["symbol"]["id"]
    if k == "ctor":
        return node["symbol"]["rocq"]
    if k == "call":
        return "(" + " ".join([node["function"]["id"]] + [rocq_term(a) for a in node["args"]]) + ")"
    if k == "match":
        branches = " ".join(f"| {c['rocq']} => {rocq_term(b)}" for c, b in node["cases"])
        return f"(match {rocq_term(node['scrutinee'])} return {node['type']['rocq']} with {branches} end)"
    raise Rejected(f"cannot emit Rocq term: {k}")


def rocq_prop(p):
    return f"(@eq {p['type']['rocq']} {rocq_term(p['lhs'])} {rocq_term(p['rhs'])})"


def rocq_proof(p):
    if p["kind"] == "refl":
        return f"(@eq_refl {p['type']['rocq']} {rocq_term(p['value'])})"
    branches = " ".join(f"| {c['rocq']} => {rocq_proof(b)}" for c, b in p["cases"])
    return (f"(match {rocq_term(p['scrutinee'])} as {p['binder']['id']} return {rocq_prop(p['motive'])} "
            f"with {branches} end)")


def cpp_term(node):
    k = node["kind"]
    if k == "var":
        return node["symbol"]["id"]
    if k == "ctor":
        s = node["symbol"]
        return f"{s['type']['cpp']}::{s['cpp']}"
    if k == "call":
        return f"{node['function']['id']}({', '.join(cpp_term(a) for a in node['args'])})"
    if k == "match":
        branches = " ".join(f"case {c['type']['cpp']}::{c['cpp']}: return {cpp_term(b)};" for c, b in node["cases"])
        return (f"([&]() -> {node['type']['cpp']} {{ switch ({cpp_term(node['scrutinee'])}) {{ {branches} }} "
                f"throw std::logic_error(\"invalid enum value\"); }}())")
    raise Rejected(f"cannot emit C++ term: {k}")


def emit(compiler, output, fault_cpp):
    output.mkdir(parents=True, exist_ok=True)
    rocq, cpp = [], ['#include <iostream>', '#include <stdexcept>']
    for t in compiler.types:
        cpp.append(f"enum class {t['cpp']} {{ " + ", ".join(c["cpp"] for c in t["ctors"]) + " };")
        if t is not compiler.boolean:
            rocq.append(f"Inductive {t['rocq']} : Type := " + " | ".join(c["rocq"] for c in t["ctors"]) + ".")
    for f in compiler.functions:
        r_params = " ".join(f"({p['id']} : {p['type']['rocq']})" for p in f["params"])
        c_params = ", ".join(f"{p['type']['cpp']} {p['id']}" for p in f["params"])
        rocq.append(f"Definition {f['id']} {r_params} : {f['type']['rocq']} := {rocq_term(f['body'])}.")
        rocq.append(f"Print Assumptions {f['id']}.")
        body = f["body"]
        if fault_cpp and f["source"] == "advance":
            body = copy.deepcopy(body)
            case = next(b for c, b in body["cases"] if c["source"] == "RunningB")
            stale = next(b for c, b in case["cases"] if c["source"] == "FinishA")
            require(stale["kind"] == "ctor" and stale["symbol"]["source"] == "RunningB", "fault target changed")
            # Change the target symbol but keep the Rocq output and all other cases unchanged.
            stale["symbol"] = compiler.symbols["Installed"]
        cpp.append(f"{f['type']['cpp']} {f['id']}({c_params}) {{ return {cpp_term(body)}; }}")
    for t in compiler.theorems:
        params = " ".join(f"({p['id']} : {p['type']['rocq']})" for p in t["params"])
        rocq.append(f"Definition {t['id']} {params} : {rocq_prop(t['proposition'])} := {rocq_proof(t['body'])}.")
        rocq.append(f"Print Assumptions {t['id']}.")
    for t in compiler.tests:
        rocq.append(f"Definition {t['id']} : bool := {rocq_term(t['body'])}.")
        rocq.append(f"Print Assumptions {t['id']}.")
    observation = ['Require Import Generated.', 'Set Printing Width 1000.']
    for t in compiler.types:
        cases = " ".join(f"| {c['rocq']} => {c['index']}" for c in t["ctors"])
        observation.append(f"Definition observe_{t['cpp']} (v : {t['rocq']}) : nat := match v with {cases} end.")
    cpp.append('int main() {')
    cases = []
    for f in compiler.functions:
        combinations = itertools.product(*(p["type"]["ctors"] for p in f["params"]))
        for args in combinations:
            require(len(cases) < 10000, "observation limit exceeded")
            r_call = "(" + " ".join([f["id"]] + [a["rocq"] for a in args]) + ")"
            c_call = f"{f['id']}({', '.join(a['type']['cpp'] + '::' + a['cpp'] for a in args)})"
            observation.append(f"Eval cbv in (observe_{f['type']['cpp']} {r_call}).")
            cpp.append(f"  std::cout << static_cast<unsigned>({c_call}) << '\\n';")
            cases.append({"function": f["source"], "args": [a["source"] for a in args],
                          "results": [c["source"] for c in f["type"]["ctors"]]})
    for t in compiler.tests:
        cpp.append(f"  if ({cpp_term(t['body'])} != T0::K1) {{ std::cerr << \"test {t['id']} failed\\n\"; return 1; }}")
    cpp.append('}')
    (output / "Generated.v").write_text("\n".join(rocq) + "\n")
    (output / "Observe.v").write_text("\n".join(observation) + "\n")
    (output / "generated.cpp").write_text("\n".join(cpp) + "\n")
    (output / "cases.json").write_text(json.dumps(cases, indent=2) + "\n")
    (output / "info.json").write_text(json.dumps({"theorems": len(compiler.theorems), "tests": len(compiler.tests),
                                                  "functions": len(compiler.functions), "cases": len(cases)}) + "\n")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("parser")
    parser.add_argument("source")
    parser.add_argument("output", type=Path)
    parser.add_argument("--fault-cpp", action="store_true")
    args = parser.parse_args()
    result = subprocess.run([args.parser, args.source], capture_output=True, text=True)
    require(result.returncode == 0, f"parser/adapter failed: {result.stderr.strip()}")
    data = json.loads(result.stdout)
    compiler = Compiler()
    for declaration in data:
        compiler.add(declaration)
    emit(compiler, args.output, args.fault_cpp)


if __name__ == "__main__":
    try:
        main()
    except (Rejected, OSError, ValueError) as error:
        print(f"rejected: {error}", file=sys.stderr)
        sys.exit(1)
