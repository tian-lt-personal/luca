#!/usr/bin/env python3
"""Discover target identifier rules, then emit directly from the current IR."""
import argparse
import concurrent.futures
import hashlib
import json
import re
import subprocess
import tempfile
from pathlib import Path

HEADERS = "#include <gmpxx.h>\n#include <stdexcept>\n#include <string>\n#include <vector>\n#include <iostream>\n"
CPP_FLAGS = ["-std=c++23", "-Wall", "-Wextra", "-Wpedantic", "-Werror"]


class Environment:
    def __init__(self, emitter, scratch, cpp_flags=(), rocq_cache=None):
        self.emitter = Path(emitter).resolve()
        self.scratch = Path(scratch).resolve()
        self.scratch.mkdir(parents=True, exist_ok=True)
        self.cpp_flags = list(cpp_flags)
        probe = subprocess.run(["g++", *CPP_FLAGS, *self.cpp_flags, "-dM", "-E", "-x", "c++", "-"],
                               input=HEADERS, text=True, capture_output=True, check=True)
        self.macros = set(re.findall(r"^#define\s+([A-Za-z_][A-Za-z_0-9]*)", probe.stdout, re.M))
        self.rocq_cache = rocq_cache if rocq_cache is not None else {}
        self.metadata = {
            "rocq_version": subprocess.run(["rocq", "--version"], text=True, capture_output=True, check=True).stdout.splitlines()[0],
            "cpp_compiler": subprocess.run(["g++", "--version"], text=True, capture_output=True, check=True).stdout.splitlines()[0],
            "cpp_flags": CPP_FLAGS + self.cpp_flags,
            "macro_hash": hashlib.sha256("\n".join(sorted(probe.stdout.splitlines())).encode()).hexdigest(),
        }

    def _probe(self, key):
        kind, name = key
        if name == "_":
            return key, False
        ty, value = "Corelib.Init.Datatypes.bool", "Corelib.Init.Datatypes.true"
        if kind == "global":
            source = f"Definition {name} : {ty} := {value}.\n"
        else:
            source = f"Definition luca_name_probe ({name} : {ty}) : {ty} := {name}.\n"
        with tempfile.TemporaryDirectory(prefix="rocq-name-", dir=self.scratch) as work:
            Path(work, "Probe.v").write_text(source)
            result = subprocess.run(["rocq", "compile", "-q", "Probe.v"], cwd=work, text=True, capture_output=True)
            # A syntax rejection is evidence about this candidate. Missing tools and
            # compiler crashes must not silently classify every name as reserved.
            if result.returncode and not re.search(r"\b(Error|Syntax error):", result.stderr):
                raise RuntimeError(f"Rocq name probe failed for {key}: {result.stderr}")
            return key, result.returncode == 0

    def probe(self, candidates):
        todo = sorted(set(candidates) - self.rocq_cache.keys())
        if todo:
            with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
                for key, valid in pool.map(self._probe, todo):
                    self.rocq_cache[key] = valid

    def generate(self, source, directory):
        source, directory = Path(source).resolve(), Path(directory).resolve()
        directory.mkdir(parents=True, exist_ok=True)
        result = subprocess.run([self.emitter, source, "--candidates"], text=True, capture_output=True)
        if result.returncode:
            return result
        candidates = [tuple(line.split()) for line in result.stdout.splitlines()]
        self.probe(candidates)
        for _ in range(20):
            rules = [f"macro {name}" for name in sorted(self.macros)]
            rules += [f"rocq_{kind} {name}" for (kind, name), valid in sorted(self.rocq_cache.items()) if not valid]
            rule_file = directory / "target-rules.txt"
            rule_file.write_text("\n".join(rules) + "\n")
            result = subprocess.run([self.emitter, source, directory, rule_file], text=True, capture_output=True)
            if result.returncode:
                return result
            target_names = []
            for line in (directory / "names.txt").read_text().splitlines():
                parts = line.split()
                if parts[:2] == ["meta", "rocq_module"]:
                    target_names.append(("global", parts[2]))
                elif parts[0] in ("global", "local") and parts[3] != "-":
                    target_names.append((parts[0], parts[3]))
            self.probe(target_names)
            if all(self.rocq_cache[key] for key in target_names):
                (directory / "environment.json").write_text(json.dumps(self.metadata, indent=2) + "\n")
                return result
        raise RuntimeError("could not allocate names accepted by Rocq")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("emitter", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--cpp-flag", action="append", default=[])
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="luca-name-probes-") as scratch:
        env = Environment(args.emitter, scratch, args.cpp_flag)
        result = env.generate(args.source, args.output)
    if result.stdout:
        print(result.stdout, end="")
    if result.stderr:
        import sys
        print(result.stderr, end="", file=sys.stderr)
    return result.returncode


if __name__ == "__main__":
    raise SystemExit(main())
