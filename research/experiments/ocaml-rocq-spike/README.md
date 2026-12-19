# OCaml and Rocq spikes

These are research experiments, not a LUCA implementation. They were tested on
Linux x64 with OCaml 5.4.1, Dune 3.25.0, Rocq 9.3.1, Clang 23.1.6, and GCC
16.2.1. Select an opam switch containing OCaml, Dune, and `rocq-core`, and put
its executables on `PATH`. The direct probe also needs Rocq's installed OCaml
libraries. The exact Rocq APIs used have only been tested with 9.3.1.

From this directory:

```sh
dune build
dune exec ./pipeline.exe -- good
dune exec ./pipeline.exe -- bad-proof
dune exec ./pipeline.exe -- bad-ir
dune exec ./pipeline.exe -- assumption
dune exec ./pipeline.exe -- bad-cpp
dune exec ./kernel_probe.exe
```

`pipeline` constructs a Boolean expression in OCaml, emits Rocq and C++ from
it, checks a handwritten theorem in Rocq, and runs the C++ for both Boolean
inputs. The C++ checks both negation and double flipping; the theorem only
proves double flipping. As in the [C# spike](../csharp-bool-spike/), there is no
LUCA parser, dependent IR, proof-term translation, or correctness proof for the
emitters. Each run prints a fresh temporary artifact directory. Set
`LUCA_SPIKE_ROCQ` or `LUCA_SPIKE_CXX` to override executable paths; they are
single paths, not shell commands. The experiment uses Unix APIs and `/dev/null`.

`good` exits successfully. `bad-proof` and `bad-ir` fail Rocq checking;
`assumption` fails the assumption audit for an indirectly admitted lemma;
`bad-cpp` passes Rocq and fails the generated C++ test. The audit accepts only
the exact output `Closed under the global context` for this fixed generated
theorem. It is not an auditor for arbitrary Rocq source, proof scripts, or
multiple theorems. The process runner redirects output to files, but has no
timeouts, sandbox, resource limits, or production artifact provenance.

`kernel_probe` links `rocq-runtime.kernel` in-process. It constructs the closed
term `fun (P : Prop) (p : P) => p` and its expected type, uses Rocq's kernel
typing and conversion functions to check it, and tests a wrong proof and an
ill-typed application. This does not initialize a full Rocq document, import
libraries, register a theorem, audit assumptions, translate LUCA, or check C++.
The low-level API returns judgments marked unsafe; a real integration must
handle returned terms, environments, universes and any unresolved obligations
correctly. The probe is not a substitute for batch verification.
