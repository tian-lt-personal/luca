# LUCA

LUCA is a proposed domain-specific language for writing software specifications,
programs, and proofs. Its goal is to let people express what software must do
in types and theorems, and let humans or AI agents implement programs and proofs
that satisfy those specifications. LUCA uses Rocq for verification and emits
modern C++ itself from its own core intermediate representation (IR).

This branch is a new design with a lexer, surface AST parser, and a resolved
candidate core IR for the [prototype grammar](src/luca.ebnf). Full type
elaboration, Rocq integration, and C++ code generation are not implemented.
The first-stage research evaluates [C#](research/0002-dotnet-csharp-first-stage.md)
and [OCaml](research/0003-ocaml-rocq-first-stage.md) compiler hosts and includes
small integration experiments. A separate
[language design proposal](research/0004-cic-language-design.md) explores a minimal
CIC-oriented syntax and its Rocq and C++ correctness boundary.
Research notes in [research/](research/) are numbered in creation order; use
the next number for a new note. The order of notes first committed together is
inferred where possible.

## Direction

LUCA is intended to be a dependently typed language inspired by the Calculus
of Inductive Constructions (CIC). It should support inductive and indexed
data types, including GADT-like types, as well as propositions, theorems, and
proofs. Types and theorems should express both the shape of data and the
behavior required of programs. Proofs should be checked by Rocq's kernel;
automation may help construct them, but should not replace checking them.

The intended workflow is:

1. A person defines data types, functions to implement, and properties they
   must satisfy.
2. A person or an AI agent supplies implementations and proofs.
3. LUCA lowers the program to its core IR and translates the relevant
   definitions and proof obligations into Rocq for verification.
4. LUCA's own backend emits C++ directly from the core IR, with proof erasure
   where it is sound to do so. Rocq is not responsible for code generation or
   C++ extraction.

For example, a specification might require a sorting function to return a
sorted sequence containing exactly the input elements. A proof must connect
those properties to the actual implementation, not merely assert them. The
language design and the translation to Rocq remain work in progress.

## Initial milestones

- Define a small core language and IR and their mapping to Rocq, including
  inductive types, functions, propositions, and proofs.
- Check an end-to-end example in which a program and a nontrivial theorem
  about that same program are accepted by Rocq.
- Design executable semantics and LUCA's own IR-to-C++ backend, including
  proof erasure and a precise account of what must be trusted or verified for
  code generation.
- Define the native C++ boundary and make its assumptions explicit.
- Extend the language and automation based on examples, verification needs,
  and measured runtime performance.

## Build

Install CMake 3.21 or later, a C++23 compiler, and vcpkg. Set `VCPKG_ROOT` to
the vcpkg installation directory. On Windows, install Visual Studio with the
C++ workload and Windows SDK.

From the repository root, configure, build, and run tests:

| Platform | Command |
| --- | --- |
| Linux | `./src/dev.sh test` |
| Windows (PowerShell) | `powershell -ExecutionPolicy Bypass -File .\src\dev.ps1 test` |

Both scripts accept `build` to build without running tests and `format` to
format C and C++ files. Add `--ship` to `build` or `test` for a Release build.
Formatting skips build output and re2c files; Linux uses the bundled
[clang-format](tools/clang-format/README.md), while Windows requires
`clang-format.exe` on `PATH`.

Bundled [re2c](tools/re2c/README.md) executables are selected automatically
on Linux x86-64 and Windows x64. CI tests Release builds with GCC, Clang, and
MSVC.
