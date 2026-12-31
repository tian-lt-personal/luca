#!/usr/bin/env python3
"""Check batch-mode and position assumptions against the active Rocq switch."""

import pathlib
import re
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from probe import BUILD, map_location


def run():
    with tempfile.TemporaryDirectory(prefix="luca-rocq-batch-") as tmp:
        work = pathlib.Path(tmp)

        def compile_file(name, contents, *options):
            (work / name).write_bytes(contents.encode())
            return subprocess.run(["rocq", "compile", "-q", "-color", "no", *options, name],
                                  cwd=work, capture_output=True)

        wrong = "Theorem wrong : False.\nProof. exact I. Qed.\n"
        normal = compile_file("Wrong.v", wrong)
        skipped = compile_file("Wrong.v", wrong, "-vos")
        assert normal.returncode != 0 and skipped.returncode == 0
        print("wrong opaque proof: normal", normal.returncode, "-vos", skipped.returncode)

        repl = subprocess.run(["rocq", "repl", "-q", "-color", "no"], cwd=work,
                              input=b"Definition bad : bool := O.\n", capture_output=True)
        assert repl.returncode == 0 and b"Error:" in repl.stderr
        print("REPL with error:", repl.returncode)

        encoded = "(* é🙂 *) Definition bad : bool := O.\n"
        location = compile_file("Unicode.v", encoded)
        match = re.search(rb'line 1, characters (\d+)-(\d+)', location.stderr)
        assert match
        first, last = map(int, match.groups())
        assert encoded.encode()[first:last] == b"O"
        print("UTF-8 generated location:", first, last, "bytes")

        warning = ('#[deprecated(since="1")] Definition old := true.\n'
                   'Check old.\nDefinition bad : bool := O.\n')
        warning_result = compile_file("Warning.v", warning)
        assert b"Warning:" in warning_result.stderr and b"Error:" in warning_result.stderr
        assert warning_result.stderr.index(b"Warning:") < warning_result.stderr.index(b"Error:")
        byte = warning.encode().rfind(b"O.")
        location = map_location(warning.encode(), [(byte, byte + 1, 0, 1, 0)], warning_result.stderr)
        assert location == (byte, byte + 1, (0, 1))
        print("warning precedes error: yes")

        opaque = ('Definition hidden : bool.\nProof. exact true. Qed.\n'
                  'Goal hidden = true.\nProof. exact (eq_refl true). Qed.\n')
        result = compile_file("Opaque.v", opaque)
        assert result.returncode != 0 and b"expected to have type" in result.stderr
        print("true opaque Boolean not proved by reflexivity:", result.returncode)

        axiom = ('Axiom P : False.\nDefinition derived : False := P.\n'
                 'Print Assumptions derived.\n')
        result = compile_file("Sample.v", axiom, "-noglob")
        assert result.returncode == 0 and b"P : False" in result.stdout
        check = subprocess.run(["rocq", "check", "-silent", "-o", "Sample"], cwd=work, capture_output=True)
        assert check.returncode == 0 and b"Sample.P" in check.stderr
        print("axiom-dependent proof compiles and rechecks:", result.returncode, check.returncode)
        bad = compile_file("Sample.v", "Definition bad : bool := O.\n")
        assert bad.returncode != 0 and (work / "Sample.vo").is_file()
        print("stale .vo survives failed compilation: yes")

        source = b"test good = True.\ntest bad = False.\n"
        emitted = subprocess.run([str(BUILD / "cli/luca"), "compile", "-"], input=source,
                                 capture_output=True, check=True).stdout
        (work / "Generated.v").write_bytes(emitted)
        base = subprocess.run(["rocq", "compile", "-q", "-color", "no", "Generated.v"],
                              cwd=work, capture_output=True)
        assert base.returncode == 0
        checks = []
        for name in ("good", "bad"):
            check = ('Require Import Generated.\n'
                     f'Goal Generated.Luca.{name} = true.\n'
                     'Proof. exact (eq_refl true). Qed.\n')
            checks.append(compile_file(f"Check_{name}.v", check).returncode)
        assert checks[0] == 0 and checks[1] != 0
        print("independent checks after compiling Generated.vo:", checks)


if __name__ == "__main__":
    run()
