#!/usr/bin/env python3
"""A restricted, non-trusted bidirectional elaborator over the real parser AST."""
import argparse
import importlib.util
import json
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
BASE = HERE.parent / "core-ir"
spec = importlib.util.spec_from_file_location("core_ir", BASE / "compile.py")
core = importlib.util.module_from_spec(spec)
spec.loader.exec_module(core)


class Diagnostic(Exception):
    def __init__(self, message, term=None, category="error"):
        self.message = message
        self.span = term.get("span") if isinstance(term, dict) else None
        self.category = category
        super().__init__(message)

    def __str__(self):
        loc = f" at bytes {self.span[0]}..{self.span[1]}" if self.span is not None else ""
        return f"{self.category}{loc}: {self.message}"


def need(condition, message, term=None, category="error"):
    if not condition:
        raise Diagnostic(message, term, category)


def unpack(node):
    if isinstance(node, list):
        return [unpack(x) for x in node]
    if isinstance(node, dict):
        if set(node) == {"span", "node"}:
            result = unpack(node["node"])
            result["span"] = node["span"]
            return result
        return {k: unpack(v) for k, v in node.items()}
    return node


def ref(ident, builtin=False):
    return {"tag": "builtin" if builtin else "local", "id": ident}


def glob(ident):
    return {"tag": "global", "id": ident}


def app(fn, *args):
    return {"tag": "app", "fn": fn, "args": list(args)} if args else fn


def sort(name):
    return {"tag": "sort", "name": name}


def pi(params, body):
    for binder in reversed(params):
        body = {"tag": "pi", "params": [binder], "body": body}
    return body


def binder(ident, ty, name=None):
    return {"id": ident, "name": name or ident, "type": ty}


def subst(term, mapping):
    if isinstance(term, list):
        return [subst(x, mapping) for x in term]
    if isinstance(term, dict):
        if term.get("tag") == "local" and term["id"] in mapping:
            return subst(mapping[term["id"]], {})
        return {k: subst(v, mapping) for k, v in term.items() if k != "term_id"}
    return term


def shape(term):
    if isinstance(term, list):
        return [shape(x) for x in term]
    if isinstance(term, dict):
        ignored = {"span", "term_id"}
        if "id" in term and "tag" not in term:
            ignored.add("name")
        return {k: shape(v) for k, v in term.items() if k not in ignored}
    return term


class Resolver(core.Resolver):
    def __init__(self):
        super().__init__()
        for source, target in (("Nat", "nat"), ("Int", "Z"), ("Zero", "O"), ("Succ", "S")):
            self.names[source] = {"tag": "builtin", "id": target}

    def term(self, node, env):
        k = node["kind"]
        try:
            if k == "integer":
                value = {"tag": "integer", "value": int(node["value"])}
            elif k == "binary":
                value = {"tag": "arithmetic", "op": node["op"],
                         "args": [self.term(node["left"], env), self.term(node["right"], env)]}
            elif k == "unary":
                value = {"tag": "arithmetic", "op": "unary" + node["op"],
                         "args": [self.term(node["operand"], env)]}
            elif k == "arrow":
                ident = self.local("anonymous")
                domain = self.term(node["domain"], env)
                value = {"tag": "pi", "params": [{**ident, "type": domain}],
                         "body": self.term(node["codomain"], env)}
            elif k == "let":
                source = node["binder"]
                ty = self.term(source["type"], env)
                bound = self.term(node["value"], env)
                ident = self.local(source["name"])
                nested = dict(env)
                nested[source["name"]] = ident["id"]
                value = {"tag": "let", "binder": {**ident, "type": ty},
                         "value": bound, "body": self.term(node["body"], nested)}
            elif k == "match":
                value = self.match(node, env)
            else:
                value = super().term(node, env)
        except core.Rejected as error:
            raise Diagnostic(str(error), node) from error
        value["span"] = node["span"]
        return value

    def match(self, node, env):
        need(node["branches"], "empty matches are unsupported", node, "unsupported")
        family = None
        branches = []
        seen = set()
        for branch in node["branches"]:
            ctor = self.names.get(branch["ctor"])
            need(ctor is not None and ctor["tag"] == "ctor", f"unknown constructor: {branch['ctor']}", node)
            need(family is None or family == ctor["family"], "constructors from different families", node)
            family = ctor["family"]
            need(ctor["id"] not in seen, "duplicate match branch", node)
            need(len(branch["parameters"]) == len(ctor["fields"]), "wrong branch field count", node)
            seen.add(ctor["id"])
            nested = dict(env)
            fields = []
            used = set()
            for name in branch["parameters"]:
                need(name not in used, f"duplicate branch binder: {name}", node)
                used.add(name)
                ident = self.local(name)
                fields.append(ident)
                nested[name] = ident["id"]
            branches.append({"ctor": ctor["id"], "fields": fields, "body": self.term(branch["body"], nested)})
        fam = self.by_id[family]
        need(seen == {c["id"] for c in fam["ctors"]}, "non-exhaustive match", node, "unsupported")
        motive_env = dict(env)
        subject = self.local(node["as"] or "motive_subject")
        if node["as"]:
            motive_env[node["as"]] = subject["id"]
        indices = []
        if node["in"]:
            need(node["in"]["family"] == fam["name"], "wrong family in match", node)
            need(len(node["in"]["indices"]) == fam["indices"], "wrong number of motive indices", node)
            used = {node["as"]} if node["as"] else set()
            for name in node["in"]["indices"]:
                need(name not in used, f"duplicate motive binder: {name}", node)
                used.add(name)
                ident = self.local(name)
                indices.append(ident)
                motive_env[name] = ident["id"]
        else:
            indices = [self.local("inferred_index") for _ in range(fam["indices"])]
        return {"tag": "match", "scrutinee": self.term(node["scrutinee"], env),
                "family": family, "subject": subject, "indices": indices,
                "has_in": bool(fam["indices"]),
                "motive": self.term(node["return"], motive_env) if node["return"] is not None else None,
                "inferred_motive": node["return"] is None, "branches": branches}

    def add(self, node):
        if node["kind"] == "inductive":
            d = self.global_(node["name"], "inductive")
            d["params"], env = self.binders(node["parameters"], {})
            d["type"] = self.term(node["type"], env)
            signature = d["type"]
            d["indices"] = 0
            while signature["tag"] == "pi":
                d["indices"] += len(signature["params"])
                signature = signature["body"]
            need(signature.get("tag") == "sort" and signature.get("name") == "Type",
                 "only explicit Type families are supported", signature, "unsupported")
            d["ctors"] = []
            for item in node["constructors"]:
                ctor = self.global_(item["name"], "ctor")
                ctor["family"] = d["id"]
                ctor["fields"], nested = self.binders(item["parameters"], env)
                if item["type"] is None:
                    need(d["indices"] == 0, "indexed constructor requires an explicit result")
                    ctor["result"] = app(glob(d["id"]), *(ref(p["id"]) for p in d["params"]))
                else:
                    ctor["result"] = self.term(item["type"], nested)
                d["ctors"].append(ctor)
            self.decls.append(d)
        elif node["kind"] == "theorem":
            # Defer the theorem-is-Prop rule to the type-directed checker.
            super().add({**node, "kind": "function"})
            self.decls[-1]["tag"] = "theorem"
        else:
            super().add(node)


class NumericConstraints:
    def __init__(self):
        self.parent = []
        self.bound = []

    def fresh(self):
        ident = len(self.parent)
        self.parent.append(ident)
        self.bound.append(None)
        return {"tag": "numeric_meta", "id": ident}

    def root(self, ident):
        if self.parent[ident] != ident:
            self.parent[ident] = self.root(self.parent[ident])
        return self.parent[ident]

    def resolve(self, ty):
        if ty.get("tag") != "numeric_meta":
            return ty
        root = self.root(ty["id"])
        return ref(self.bound[root], builtin=True) if self.bound[root] else {"tag": "numeric_meta", "id": root}

    def unify(self, left, right, where):
        left, right = self.resolve(left), self.resolve(right)
        a, b = left.get("tag"), right.get("tag")
        if a == "numeric_meta" and b == "numeric_meta":
            x, y = self.root(left["id"]), self.root(right["id"])
            if x != y:
                self.parent[y] = x
            return
        if a == "numeric_meta" or b == "numeric_meta":
            meta, concrete = (left, right) if a == "numeric_meta" else (right, left)
            need(concrete.get("tag") == "builtin" and concrete.get("id") in ("nat", "Z"),
                 "numeric expression requires Nat or Int", where)
            self.bound[self.root(meta["id"])] = concrete["id"]
            return
        need(shape(left) == shape(right) and a == "builtin" and left.get("id") in ("nat", "Z"),
             "numeric operands require the same Nat or Int type", where)

    def require_solved(self, start):
        for ident in range(start, len(self.parent)):
            need(self.bound[self.root(ident)] is not None, "ambiguous numeric type", category="unsupported")


class Elaborator:
    def __init__(self, resolver):
        self.r = resolver
        self.globals = {}
        self.definitions = {}
        self.numbers = NumericConstraints()
        self.types = {}
        self.next_term = 0
        self.fuel_limit = 10000
        self.install_prelude()

    def install_prelude(self):
        ty, prop = sort("Type"), sort("Prop")
        a, b, x, y, p, f, z = [f"prelude_{x}" for x in ("a", "b", "x", "y", "p", "f", "z")]
        av, bv, xv, yv, fv = map(ref, (a, b, x, y, f))
        eq = ref("eq", True)
        self.globals["nat"] = ty
        self.globals["Z"] = ty
        self.globals["O"] = ref("nat", True)
        self.globals["S"] = pi([binder("prelude_nat", ref("nat", True))], ref("nat", True))
        self.globals["eq"] = pi([binder(a, ty), binder(x, av), binder(y, av)], prop)
        self.globals["eq_refl"] = pi([binder(a, ty), binder(x, av)], app(eq, av, xv, xv))
        function_type = pi([binder(z, av)], bv)
        self.globals["f_equal"] = pi(
            [binder(a, ty), binder(b, ty), binder(f, function_type), binder(x, av),
             binder(y, av), binder(p, app(eq, av, xv, yv))],
            app(eq, bv, app(fv, xv), app(fv, yv)))

    def record(self, term, ty):
        if "term_id" not in term:
            term["term_id"] = f"t{self.next_term}"
            self.next_term += 1
        self.types[term["term_id"]] = {"type": shape(ty), "span": term.get("span")}
        return ty

    def ensure_type(self, term, env):
        ty = self.whnf(self.synth(term, env))
        need(ty.get("tag") in ("sort", "sort_upper"), "expected a type or proposition", term)
        return "Type" if ty["tag"] == "sort_upper" else ty["name"]

    def bindings(self, params, env):
        nested = dict(env)
        for param in params:
            self.ensure_type(param["type"], nested)
            nested[param["id"]] = param["type"]
        return nested

    def synth(self, t, env):
        k = t["tag"]
        if k == "local":
            need(t["id"] in env, "unbound local identity", t)
            ty = env[t["id"]]
        elif k in ("global", "builtin"):
            need(t["id"] in self.globals, f"unknown global type: {t['id']}", t)
            ty = self.globals[t["id"]]
        elif k == "sort":
            ty = sort("Type") if t["name"] == "Prop" else {"tag": "sort_upper"}
        elif k == "integer":
            if "numeric_type" not in t:
                t["numeric_type"] = self.numbers.fresh()
            ty = t["numeric_type"]
        elif k == "arithmetic":
            operands = [self.synth(a, env) for a in t["args"]]
            ty = operands[0]
            if len(operands) == 2:
                self.numbers.unify(ty, operands[1], t)
            elif t["op"] == "unary+":
                self.numbers.unify(ty, self.numbers.fresh(), t)
            if t["op"] == "unary-":
                self.numbers.unify(ty, ref("Z", True), t)
            t["numeric_type"] = ty
        elif k == "app":
            ty = self.synth(t["fn"], env)
            for arg in t["args"]:
                product = self.whnf(ty)
                need(product.get("tag") == "pi", "application requires a function", arg)
                param = product["params"][0]
                self.check(arg, param["type"], env)
                tail = pi(product["params"][1:], product["body"])
                ty = subst(tail, {param["id"]: arg})
        elif k == "pi":
            nested = self.bindings(t["params"], env)
            result_sort = self.ensure_type(t["body"], nested)
            ty = sort("Prop" if result_sort == "Prop" else "Type")
        elif k == "lambda":
            nested = self.bindings(t["params"], env)
            ty = pi(t["params"], self.synth(t["body"], nested))
        elif k == "let":
            self.ensure_type(t["binder"]["type"], env)
            self.check(t["value"], t["binder"]["type"], env)
            nested = {**env, t["binder"]["id"]: t["binder"]["type"]}
            ty = subst(self.synth(t["body"], nested), {t["binder"]["id"]: t["value"]})
        elif k == "match":
            ty = self.match(t, env, None)
        else:
            raise Diagnostic(f"unsupported expression: {k}", t, "unsupported")
        return self.record(t, ty)

    def check(self, t, expected, env):
        if t["tag"] == "lambda":
            nested = dict(env)
            remaining = expected
            for parameter in t["params"]:
                product = self.whnf(remaining)
                need(product.get("tag") == "pi", "lambda requires an expected function type", t, "unsupported")
                formal = product["params"][0]
                self.ensure_type(parameter["type"], nested)
                if not self.convert(parameter["type"], formal["type"]):
                    category = "error" if self.rigid_conflict(parameter["type"], formal["type"]) else "unsupported"
                    raise Diagnostic("lambda parameter type does not match its expected domain", parameter["type"], category)
                nested[parameter["id"]] = parameter["type"]
                tail = pi(product["params"][1:], product["body"])
                remaining = subst(tail, {formal["id"]: ref(parameter["id"])})
            self.check(t["body"], remaining, nested)
            self.record(t, expected)
            return
        if t["tag"] == "match":
            actual = self.match(t, env, expected)
            self.record(t, actual)
        else:
            actual = self.synth(t, env)
        if actual.get("tag") == "numeric_meta" or expected.get("tag") == "numeric_meta":
            self.numbers.unify(actual, expected, t)
            return
        if actual.get("tag") == "sort_upper" and expected.get("tag") == "sort":
            raise Diagnostic("universe-level comparison is not implemented", t, "unsupported")
        if not self.convert(actual, expected):
            category = "error" if self.rigid_conflict(actual, expected) else "unsupported"
            raise Diagnostic(f"type mismatch or unsupported conversion: {self.describe(actual)} vs {self.describe(expected)}",
                             t, category)

    def rigid_conflict(self, left, right):
        left, right = self.whnf(left), self.whnf(right)

        def head(term):
            if term.get("tag") == "app":
                return head(term["fn"])
            if term.get("tag") == "builtin" and term["id"] in ("nat", "Z", "eq"):
                return ("builtin", term["id"])
            if term.get("tag") == "global":
                item = self.r.by_id.get(term["id"])
                if item and item["tag"] in ("ctor", "inductive"):
                    return (item["tag"], term["id"])
            return None

        a, b = head(left), head(right)
        if a is not None and b is not None and a != b:
            return True
        if a is not None and a == b and left.get("tag") == right.get("tag") == "app":
            if len(left["args"]) == len(right["args"]):
                return any(self.rigid_conflict(x, y) for x, y in zip(left["args"], right["args"], strict=True))
        if left.get("tag") in ("integer", "number", "literal") and right.get("tag") in ("integer", "number", "literal"):
            return left["value"] != right["value"]
        return False

    def family(self, term):
        ty = self.whnf(term)
        if ty.get("tag") == "global":
            return self.r.by_id.get(ty["id"]), []
        if ty.get("tag") == "app" and ty["fn"].get("tag") == "global":
            return self.r.by_id.get(ty["fn"]["id"]), ty["args"]
        return None, []

    def match(self, t, env, expected):
        scrutinee_type = self.synth(t["scrutinee"], env)
        fam, arguments = self.family(scrutinee_type)
        need(fam is not None and fam.get("tag") == "inductive", "match requires an inductive value", t)
        need(fam["id"] == t["family"], "match constructor does not belong to scrutinee family", t)
        pcount = len(fam["params"])
        need(len(arguments) == pcount + fam["indices"], "unsaturated inductive family", t)
        parameters, indices = arguments[:pcount], arguments[pcount:]
        env_motive = dict(env)
        replacements = {p["id"]: a for p, a in zip(fam["params"], parameters, strict=True)}
        signature = fam["type"]
        for index in t["indices"]:
            signature = self.whnf(signature)
            need(signature.get("tag") == "pi", "unsupported inductive signature", t, "unsupported")
            formal = signature["params"][0]
            index["type"] = subst(formal["type"], replacements)
            env_motive[index["id"]] = index["type"]
            replacements[formal["id"]] = ref(index["id"])
            signature = pi(signature["params"][1:], signature["body"])
        t["subject"]["type"] = app(glob(fam["id"]), *parameters, *(ref(i["id"]) for i in t["indices"]))
        env_motive[t["subject"]["id"]] = t["subject"]["type"]
        if t["motive"] is None:
            need(expected is not None, "cannot infer match motive without an expected type", t, "unsupported")
            # This subset abstracts only distinct local indices and a local scrutinee.
            substitutions = {}
            local_indices = [i["id"] for i in indices if i.get("tag") == "local"]
            for actual, formal in zip(indices, t["indices"], strict=True):
                if actual.get("tag") == "local" and local_indices.count(actual["id"]) == 1:
                    substitutions[actual["id"]] = ref(formal["id"])
            if t["scrutinee"].get("tag") == "local" and t["scrutinee"]["id"] not in substitutions:
                substitutions[t["scrutinee"]["id"]] = ref(t["subject"]["id"])
            t["motive"] = subst(expected, substitutions)
        self.ensure_type(t["motive"], env_motive)
        for branch in t["branches"]:
            ctor = self.r.by_id[branch["ctor"]]
            replacements = {p["id"]: a for p, a in zip(fam["params"], parameters, strict=True)}
            branch_env = dict(env)
            for field, declared in zip(branch["fields"], ctor["fields"], strict=True):
                field["type"] = subst(declared["type"], replacements)
                branch_env[field["id"]] = field["type"]
                replacements[declared["id"]] = ref(field["id"])
            result = subst(ctor["result"], replacements)
            result_family, result_args = self.family(result)
            need(result_family is not None and result_family["id"] == fam["id"], "wrong constructor result family", t)
            need(len(result_args) == pcount + fam["indices"], "bad constructor result arity", t)
            for actual, uniform in zip(result_args[:pcount], parameters, strict=True):
                need(self.convert(actual, uniform), "non-uniform constructor parameter", t)
            constructor = app(glob(ctor["id"]), *parameters, *(ref(f["id"]) for f in branch["fields"]))
            instantiation = {b["id"]: value for b, value in zip(t["indices"], result_args[pcount:], strict=True)}
            instantiation[t["subject"]["id"]] = constructor
            self.check(branch["body"], subst(t["motive"], instantiation), branch_env)
        result = {b["id"]: value for b, value in zip(t["indices"], indices, strict=True)}
        result[t["subject"]["id"]] = t["scrutinee"]
        return subst(t["motive"], result)

    def constructor(self, t):
        if t.get("tag") == "global":
            item = self.r.by_id.get(t["id"])
            return (item, []) if item and item.get("tag") == "ctor" else (None, [])
        if t.get("tag") == "app" and t["fn"].get("tag") == "global":
            item = self.r.by_id.get(t["fn"]["id"])
            return (item, t["args"]) if item and item.get("tag") == "ctor" else (None, [])
        return None, []

    def whnf(self, t, fuel=None):
        if fuel is None:
            fuel = [self.fuel_limit]
        while True:
            fuel[0] -= 1
            need(fuel[0] >= 0, "conversion exceeded its reduction budget", t, "unsupported")
            k = t.get("tag")
            if k == "numeric_meta":
                return self.numbers.resolve(t)
            if k == "let":
                t = subst(t["body"], {t["binder"]["id"]: t["value"]})
                continue
            if k == "global" and t["id"] in self.definitions:
                d = self.definitions[t["id"]]
                if not d["params"] and not d["decreases"]:
                    t = d["body"]
                    continue
            if k == "app":
                fn = self.whnf(t["fn"], fuel)
                args = t["args"]
                if not args:
                    t = fn
                    continue
                primitive = {"Nat.add": ("+", "nat"), "Nat.sub": ("-", "nat"), "Nat.mul": ("*", "nat"),
                             "Nat.div": ("/", "nat"), "Nat.modulo": ("%", "nat"), "Z.add": ("+", "Z"),
                             "Z.sub": ("-", "Z"), "Z.mul": ("*", "Z"), "Z.quot": ("/", "Z"),
                             "Z.rem": ("%", "Z"), "Z.opp": ("unary-", "Z")}
                if fn.get("tag") == "builtin" and fn["id"] in primitive:
                    operator, numeric = primitive[fn["id"]]
                    t = {"tag": "arithmetic", "op": operator, "args": args, "numeric_type": ref(numeric, True)}
                    continue
                if fn.get("tag") == "lambda" and args:
                    param = fn["params"][0]
                    body = subst(fn["body"], {param["id"]: args[0]})
                    if len(fn["params"]) > 1:
                        body = {"tag": "lambda", "params": fn["params"][1:], "body": body}
                    t = app(body, *args[1:]) if len(args) > 1 else body
                    continue
                if fn.get("tag") == "global" and fn["id"] in self.definitions:
                    d = self.definitions[fn["id"]]
                    if len(args) >= len(d["params"]):
                        if d["decreases"]:
                            position = next(i for i, p in enumerate(d["params"]) if p["id"] == d["decreases"])
                            reduced = self.whnf(args[position], fuel)
                            ctor, _ = self.constructor(reduced)
                            if ctor is None:
                                return {**t, "fn": fn}
                        replacements = {p["id"]: a for p, a in zip(d["params"], args, strict=False)}
                        body = subst(d["body"], replacements)
                        t = app(body, *args[len(d["params"]):]) if len(args) > len(d["params"]) else body
                        continue
                return {**t, "fn": fn}
            if k == "match":
                value = self.whnf(t["scrutinee"], fuel)
                ctor, arguments = self.constructor(value)
                if ctor is None:
                    return {**t, "scrutinee": value}
                branch = next((b for b in t["branches"] if b["ctor"] == ctor["id"]), None)
                need(branch is not None, "missing constructor branch during conversion", t)
                fam = self.r.by_id[ctor["family"]]
                fields = arguments[len(fam["params"]):]
                need(len(fields) == len(branch["fields"]), "unsaturated constructor during conversion", t, "unsupported")
                t = subst(branch["body"], {f["id"]: a for f, a in zip(branch["fields"], fields, strict=True)})
                continue
            if k == "arithmetic":
                args = [self.whnf(a, fuel) for a in t["args"]]
                numty = self.numbers.resolve(t["numeric_type"])
                if numty.get("tag") != "builtin":
                    return {**t, "args": args}
                numeric = numty["id"]
                if t["op"] == "unary+":
                    t = args[0]
                    continue
                if t["op"] == "+" and numeric == "nat" and self.literal(args[0], numeric) == 0:
                    t = args[1]
                    continue
                values = [self.literal(a, numeric) for a in args]
                if all(v is not None for v in values):
                    t = {"tag": "number", "value": self.calculate(t["op"], numeric, values), "numeric_type": numty}
                    continue
                return {**t, "args": args}
            return t

    def literal(self, t, numeric):
        if t.get("tag") in ("integer", "number", "literal"):
            ty = ref(t["numeric"], True) if t["tag"] == "literal" else self.numbers.resolve(t["numeric_type"])
            if ty.get("tag") == "builtin" and ty["id"] == numeric:
                return t["value"]
        return None

    @staticmethod
    def calculate(op, numeric, values):
        if op == "unary-":
            return -values[0]
        a, b = values
        if op == "+": return a + b
        if op == "-": return max(0, a - b) if numeric == "nat" else a - b
        if op == "*": return a * b
        if op in ("/", "%"):
            q = 0 if b == 0 else (abs(a) // abs(b)) * (-1 if (a < 0) != (b < 0) else 1)
            return q if op == "/" else a - q * b
        raise Diagnostic(f"unsupported numeric operator: {op}", category="unsupported")

    def convert(self, left, right, fuel=None):
        if fuel is None:
            fuel = [self.fuel_limit]
        left, right = self.whnf(left, fuel), self.whnf(right, fuel)
        if shape(left) == shape(right):
            return True
        if left.get("tag") == "numeric_meta" or right.get("tag") == "numeric_meta":
            self.numbers.unify(left, right, left)
            return True
        a, b = left.get("tag"), right.get("tag")
        if a in ("integer", "number", "literal") and b in ("integer", "number", "literal"):
            lt = ref(left["numeric"], True) if a == "literal" else left["numeric_type"]
            rt = ref(right["numeric"], True) if b == "literal" else right["numeric_type"]
            return left["value"] == right["value"] and self.convert(lt, rt, fuel)
        if a != b:
            return False
        if a in ("local", "global", "builtin"):
            return left["id"] == right["id"]
        if a == "sort":
            return left["name"] == right["name"]
        if a == "sort_upper":
            return True
        if a == "app":
            return (len(left["args"]) == len(right["args"]) and self.convert(left["fn"], right["fn"], fuel)
                    and all(self.convert(x, y, fuel) for x, y in zip(left["args"], right["args"], strict=True)))
        if a in ("pi", "lambda"):
            if len(left["params"]) != len(right["params"]):
                # Canonicalize telescopes to one binder per node.
                return self.convert(pi(left["params"], left["body"]), pi(right["params"], right["body"]), fuel) if a == "pi" else False
            replacements = {}
            for p, q in zip(left["params"], right["params"], strict=True):
                if not self.convert(p["type"], subst(q["type"], replacements), fuel):
                    return False
                replacements[q["id"]] = ref(p["id"])
            return self.convert(left["body"], subst(right["body"], replacements), fuel)
        if a == "arithmetic":
            return (left["op"] == right["op"] and self.convert(left["numeric_type"], right["numeric_type"], fuel)
                    and len(left["args"]) == len(right["args"])
                    and all(self.convert(x, y, fuel) for x, y in zip(left["args"], right["args"], strict=True)))
        # Neutral matches are not compared by this prototype.
        raise Diagnostic(f"conversion of neutral {a} is unsupported", left, "unsupported")

    @staticmethod
    def describe(t):
        return json.dumps(shape(t), separators=(",", ":"))

    def elaborate(self):
        for d in self.r.decls:
            start = len(self.numbers.parent)
            if d["tag"] == "inductive":
                env = self.bindings(d["params"], {})
                self.ensure_type(d["type"], env)
                self.globals[d["id"]] = pi(d["params"], d["type"])
                for ctor in d["ctors"]:
                    fields = self.bindings(ctor["fields"], env)
                    self.ensure_type(ctor["result"], fields)
                    family, args = self.family(ctor["result"])
                    need(family is not None and family["id"] == d["id"], "constructor result has wrong family", ctor["result"])
                    need(len(args) == len(d["params"]) + d["indices"], "constructor result has wrong arity", ctor["result"])
                    for actual, parameter in zip(args[:len(d["params"])], d["params"], strict=True):
                        need(self.convert(actual, ref(parameter["id"])), "constructor parameter must be uniform", ctor["result"])
                    self.globals[ctor["id"]] = pi(d["params"] + ctor["fields"], ctor["result"])
            elif d["tag"] in ("function", "theorem"):
                env = self.bindings(d["params"], {})
                result_sort = self.ensure_type(d["type"], env)
                if d["tag"] == "theorem":
                    need(result_sort == "Prop", "theorem result must have sort Prop", d["type"])
                if d["decreases"]:
                    need(any(p["id"] == d["decreases"] for p in d["params"]), "decreases must name a parameter")
                self.globals[d["id"]] = pi(d["params"], d["type"])
                self.definitions[d["id"]] = d
                self.check(d["body"], d["type"], env)
            elif d["tag"] == "test":
                need("Bit" in self.r.names, "experiment requires Bit as the test type")
                self.check(d["body"], glob(self.r.names["Bit"]["id"]), {})
            self.numbers.require_solved(start)
            self.freeze(d)
        return self.r.decls

    def freeze(self, value):
        if isinstance(value, list):
            for item in value:
                self.freeze(item)
        elif isinstance(value, dict):
            for item in list(value.values()):
                self.freeze(item)
            if value.get("tag") == "integer":
                resolved = self.numbers.resolve(value["numeric_type"])
                value["tag"] = "literal"
                value["numeric"] = resolved["id"]
                del value["numeric_type"]
            elif value.get("tag") == "arithmetic":
                resolved = self.numbers.resolve(value["numeric_type"])
                numeric = resolved["id"]
                op = value["op"]
                if op == "unary+":
                    replacement = value["args"][0]
                    value.clear()
                    value.update(replacement)
                else:
                    operations = {"nat": {"+": "Nat.add", "-": "Nat.sub", "*": "Nat.mul", "/": "Nat.div", "%": "Nat.modulo"},
                                  "Z": {"+": "Z.add", "-": "Z.sub", "*": "Z.mul", "/": "Z.quot", "%": "Z.rem", "unary-": "Z.opp"}}
                    function = operations[numeric][op]
                    value["tag"] = "app"
                    value["fn"] = ref(function, True)
                    del value["op"]
                    del value["numeric_type"]
            elif value.get("tag") == "numeric_meta":
                resolved = self.numbers.resolve(value)
                value.clear()
                value.update(resolved)


def rocq_emitter(resolver):
    core.symbols = resolver.by_id
    original = core.rocq_term
    def term(t):
        if t["tag"] == "literal":
            return f"({t['value']}%{'nat' if t['numeric'] == 'nat' else 'Z'})"
        if t["tag"] == "let":
            b = t["binder"]
            return f"(let {b['id']} : {term(b['type'])} := {term(t['value'])} in {term(t['body'])})"
        return original(t)
    core.rocq_term = term
    try:
        return "From Stdlib Require Import ZArith.\n" + core.emit_rocq(resolver)
    finally:
        core.rocq_term = original


def main():
    cli = argparse.ArgumentParser()
    cli.add_argument("parser", type=Path)
    cli.add_argument("source", type=Path)
    cli.add_argument("out", type=Path)
    args = cli.parse_args()
    parsed = subprocess.run([str(args.parser), str(args.source)], text=True, capture_output=True, check=True)
    resolver = Resolver()
    for node in unpack(json.loads(parsed.stdout)):
        resolver.add(node)
    elaborator = Elaborator(resolver)
    elaborator.elaborate()
    for info in elaborator.types.values():
        elaborator.freeze(info["type"])
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / "candidate.json").write_text(json.dumps(resolver.decls, indent=2) + "\n")
    (args.out / "types.json").write_text(json.dumps(elaborator.types, indent=2) + "\n")
    (args.out / "Generated.v").write_text(rocq_emitter(resolver))
    (args.out / "metadata.json").write_text(json.dumps({
        "names": {name: item["id"] for name, item in resolver.names.items()},
        "roots": sum(d["tag"] in ("function", "theorem", "test") for d in resolver.decls),
        "tests": [d["id"] for d in resolver.decls if d["tag"] == "test"],
        "numeric_metavariables": len(elaborator.numbers.parent),
        "inferred_motives": sum(1 for d in resolver.decls for x in walk(d)
                                if isinstance(x, dict) and x.get("inferred_motive")),
        "universe_levels": "unresolved; Rocq elaboration required",
    }, indent=2) + "\n")


def walk(value):
    yield value
    if isinstance(value, list):
        for x in value:
            yield from walk(x)
    elif isinstance(value, dict):
        for x in value.values():
            yield from walk(x)


if __name__ == "__main__":
    try:
        main()
    except (Diagnostic, core.Rejected, OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"rejected: {error}", file=sys.stderr)
        if isinstance(error, subprocess.CalledProcessError):
            print(error.stderr, file=sys.stderr)
        sys.exit(1)
