# LUCA language implementation stack

Research date: 2026-12-19

> Update, 2026-12-20: The [C# first-stage investigation](0002-dotnet-csharp-first-stage.md)
> recommends .NET/C# for the initial prototype and reports a small integration
> experiment. The C++ recommendation below is the earlier assessment; C++
> remains LUCA's intended output language.
> A later [OCaml investigation](0003-ocaml-rocq-first-stage.md) evaluates a
> functional-language host; the earlier exclusion below is historical.

## Recommendation

Implement the LUCA compiler in C++23, with a small custom dependently typed
core intermediate representation (IR). Use Rocq as an external verifier and
implement a separate LUCA-owned backend that emits C++ directly from the core
IR. Rocq does not generate LUCA's C++.

This choice fits the project's existing C++ experience and permits reuse of
ideas and infrastructure from the `main` branch. That branch's simply typed IR
is a useful reference, but it is not yet a dependent core suitable for LUCA's
proposed CIC-like language. The v3 branch is a new design.

Rocq itself is implemented in OCaml, but LUCA's compiler need not be. This
earlier recommendation excluded functional languages as implementation
languages for LUCA; the later investigation evaluates OCaml explicitly.

## Proposed stack

| Component | Recommendation | Rationale |
| --- | --- | --- |
| Compiler | C++23, CMake, Ninja, vcpkg | Fits the project and gives direct access to C++ tooling. |
| Front end | Handwritten parser; optionally [re2c](https://github.com/skvadrik/re2c) for lexing | Allows control over syntax and diagnostics. The previous branch already uses re2c. |
| Core IR | Custom typed IR with arena-allocated nodes and stable IDs | Dependent types, binders, inductives, and proof terms need explicit semantics that a general-purpose compiler IR does not supply automatically. |
| Verification | Generate Rocq `.v` files and invoke `rocq compile` | Provides an inspectable process boundary for checking translated programs and proofs. |
| Interactive proofs | [rocq-lsp and Petanque](https://github.com/rocq-community/rocq-lsp) | Provide incremental checking and proof-state queries for humans and AI agents. |
| C++ backend | LUCA-owned lowering and C++ source emitter | Emits directly from LUCA IR, independently of Rocq extraction. |
| Automation | Rocq tactics initially; evaluate [SMTCoq](https://github.com/smtcoq/smtcoq) later | SMTCoq checks supported solver witnesses within Rocq; solver and proof-format support must be tested. |
| Tests | CTest, generated-code tests, Clang and GCC, sanitizers | Exercise the compiler and catch C++ defects, but do not prove correctness. |

For an initial integration experiment, evaluate Rocq 9.2 with a corresponding
`rocq-lsp` version. The server's documentation lists 9.2 as supported and
recommends it; Rocq 9.3.1 is newer. Pin a pair only after testing it. See the
[rocq-lsp supported versions](https://github.com/rocq-community/rocq-lsp#-supported-rocq-and-ocaml-versions)
and [Rocq releases](https://github.com/rocq-prover/rocq/releases).

## Implementation language alternatives

**Rust** is the strongest alternative. Its memory safety and algebraic data
types suit compiler construction. Choose it if implementation safety outweighs
reuse of the existing C++ work and direct access to C++ tooling. Rust would not
by itself establish the correctness of LUCA's translations or generated code.

**C#** is viable for rapid development of compiler tooling, but offers less
direct reuse of the project's existing C++ infrastructure. See the follow-up
investigation for the revised first-stage recommendation. Neither C# nor C++
nor Rust changes the logical guarantees of the resulting LUCA programs by
virtue of the implementation language alone.

## Compiler and verification architecture

```text
LUCA source
    |
    v
Parser -> elaboration -> typed core IR
                            |
                 +----------+----------+
                 v                     v
         Rocq translation       LUCA C++ backend
                 |                     |
         Rocq proof checking      C++ source
```

The central requirement is that the two paths preserve the intended meaning
of the same program. Rocq can verify a translated theorem about a translated
program, yet a defect in either translation can make that theorem irrelevant to
the emitted C++ executable.

Start with a small core: dependent functions, inductive and indexed types,
pattern matching, terminating recursion, and propositions. Keep the core close
to Rocq's calculus where practical, while retaining LUCA's own syntax and
diagnostics. More language features should follow once their semantics and
translation are understood.

For GADT-like types, distinguish indices needed at runtime from indices used
only in proofs. Erase proof data only when the representation and elimination
rules justify it. Mathematical integers cannot silently become bounded C++
integers: use a matching representation or prove the bounds needed by the
chosen representation. Memory safety, exceptions, effects, and termination
also need explicit semantics across the generated-code boundary.

## Verification and trust boundaries

The final acceptance gate should compile the generated Rocq files in batch
and audit the transitive assumptions of each exported theorem. Successful Rocq
compilation alone does not rule out axioms or admitted claims. This matters for
AI-generated proofs: `rocq-lsp` supports automatically admitting unfinished
lemmas during interactive editing, so an interactive result alone is not a
final acceptance result. See the server's
[error-recovery documentation](https://github.com/rocq-community/rocq-lsp#-smart-cache-aware-error-recovery).

C++-backed holes should have explicit contracts and be reported as trusted
assumptions unless separately verified. Bind a verification result to the
exact IR, specifications, native implementations, and tool versions used to
produce the executable.

Initially, the system must still trust LUCA's translations, its runtime, the
C++ compiler, and the execution environment. A proof covers the properties
actually specified and proved, subject to its assumptions; it does not show
that a specification captures every human intention.

### Relevant state of the art

- [MetaRocq](https://github.com/MetaRocq/metarocq) formalizes Rocq in Rocq and
  includes work on verified erasure. It is useful research for LUCA's core and
  proof-erasure semantics.
- [CertiRocq](https://github.com/CertiRocq/certirocq) targets C and WebAssembly;
  large parts of its compiler are verified, while others are still being
  verified. It is a reference for verified compilation, not LUCA's C++ backend.
- [BRiCk and cpp2v](https://github.com/SkyLabsAI/BRiCk) provide a Rocq program
  logic for C++ and a translation tool. Their coverage and integration need a
  prototype before relying on them for generated C++ or native holes.
- [CompCert](https://github.com/AbsInt/CompCert) is a verified compiler for a
  core C language; it does not establish correctness of modern C++ compilation.
- [SMTCoq](https://github.com/smtcoq/smtcoq) checks proof witnesses from
  supported external solvers. Confirm compatibility for the exact solver and
  proof format before using it as an automation path.

Defer MLIR, an SMT dependency, and a full IDE until the core pipeline works.
They add machinery without resolving the correspondence between proof and
generated C++.

## First experiment

Build an end-to-end vertical slice with an indexed vector, a function over it,
and a theorem about that same implementation:

1. Generate Rocq and C++ from the same core IR.
2. Check the theorem with Rocq, then compile and run the C++.
3. Introduce a wrong proof, an admitted dependency, and a mismatched native
   contract; check that the acceptance gate rejects or reports each case.

The mismatched native contract must be reported as an assumption unless its
implementation is separately checked; a proof checker cannot detect a false
contract merely from the contract itself.

## Research limitations

The recommendations draw on upstream project documentation available on the
research date. Rocq was not installed in the workspace, so the proposed
integration, version combination, generated-code behavior, and performance
were not tested. Formal verification of LUCA's translations and backend remains
future work.
