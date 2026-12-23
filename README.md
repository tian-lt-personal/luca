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

## C++ and the verification boundary

LUCA should provide explicit C++-backed language holes for operations that
need native facilities or greater runtime efficiency. Their interface should
state the types, preconditions, postconditions, and effects on which LUCA code
may rely. Such code is outside Rocq's ordinary proof checking unless its
behavior is separately modeled and verified. An unchecked contract is an
assumption, not a proved fact; it should be visible in the verification
result and in the trusted boundary of any theorem that depends on it.

The relationship between the core IR translated for verification and the C++
emitted from it is also a critical part of the design. Rocq checking proofs
alone does not establish that either translation, the LUCA compiler and its
runtime, foreign C++ code, or the C++ toolchain preserves the intended
semantics. Integer representation and overflow, memory safety, exceptions,
termination, and effects all need explicit semantics at this boundary.
Efficiency is a goal to measure, not a property assumed from using C++.

The long-term goal is to rule out specified classes of runtime errors and
functional bugs through types and proofs. A guarantee applies only to the
properties actually specified and proved, under the assumptions and trusted
components involved. Proofs cannot by themselves establish that a
specification captures every human intention or that unchecked native code and
the execution environment behave as modeled.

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

## Parser API

Include `luca/parser.hpp` and call `luca::parse(source)` to parse a complete
program. `parse` takes a `std::string` by value; pass an lvalue to keep the
source for diagnostics if parsing fails, or move it when it is no longer
needed. The returned `luca::ast::program` owns the source and nodes and is
movable. Expression references remain valid while the program owns the nodes,
including after moves. Source views must be reacquired after a move.
Declarations and expressions are variants; their nodes retain half-open byte
ranges into the source, including the ranges of identifiers and integer
literals. Use `luca::ast::source_text(program, loc)` to read a range, or
`luca::ast::source_text(program)` to read the full source. See
[`ast.hpp`](src/luca/ast.hpp) for the node types.

All declarations, including inductives, end with `.`. Constructors and match
branches end with `;`. For a non-indexed inductive, a constructor may omit its
result type; it denotes the inductive applied to its uniform parameters. An
indexed constructor needs an explicit result type. The parser retains omitted
constructor types as absent and does not enforce this semantic rule.

A match may omit `return` when its motive can be inferred; an explicit motive
remains available for dependent matches. The AST retains its absence, and the
parser does not perform inference or check whether a motive is needed.

Invalid syntax throws `luca::parse_error`; invalid source bytes throw
`luca::lexer_error`. Both provide an `offset()` in bytes and derive from
`luca::diagnostic_error`. Render either error using the original source:

```cpp
try {
  (void)luca::parse(source);
} catch (const luca::diagnostic_error& error) {
  std::cerr << luca::render(error.diag, source, "input.luca");
}
```

The rendered line and column are one-based; columns and caret widths count
bytes, so non-ASCII text may not align with terminal display columns. Control
bytes other than tabs and CR appear as `?`. Recursive expression nesting,
such as parentheses and function bodies, is limited to 512 levels; exceeding
it throws `luca::parse_error`. Flat operator and arrow chains do not count
toward that limit. Parsing checks syntax only, not name binding, types,
recursion, or proofs.

## Candidate IR API

Include `luca/ir.hpp` and call `luca::ir::lower(program)` with a parsed
`luca::ast::program`. The returned module owns its source and immutable nodes;
its term, local and global IDs are specific to that module and remain valid
when it moves. Reacquire references and source views after moving it. Each
source declaration retains its order, original name and byte range. Prelude
names have distinct global identities. Definitions preserve their role and
structural recursion parameter; inductives retain ordered parameters, indices,
fields and constructor results. Products, lambdas, applications, lets,
matches, arithmetic and literals are represented explicitly.

Lowering resolves names with lexical scope, removes parentheses, expands an
omitted non-indexed constructor result, checks branch constructor families,
field counts and coverage, instantiates some match binders from annotations
and declared call results, and infers some omitted motives from expected types.
It resolves some `Nat` and `Int` arithmetic from local annotations, result
types, calls and equality. Numeric literals retain their full decimal spelling.
Inferred motives are provisional. Motives, binder types, universe contexts
and instances, and some numeric types may remain unresolved. Source
`Type` levels have distinct universe metavariables; no universe constraints
have yet been solved. Forward references are not supported. Prelude names
cannot be redeclared. Unsupported match coverage and expression nesting over
512 levels produce `ir_error` diagnostics.

The result is a **candidate**, not a type-checked core. In particular, lowering
does not establish that constructor results have the right indices, matches
have the right scrutinee type in general, theorem results are propositions,
tests return `Bool`, or proofs are valid. It does not check conversion,
universes, positivity, elimination rules or structural recursion guards.
These obligations must be addressed before treating a snapshot as checked or
lowering it to C++. A future Rocq translator must account for any inference it
delegates to Rocq. Neither backend is implemented. A Rocq acceptance record
must identify the exact snapshot and toolchain, and does not by itself
establish C++ correspondence or sound proof erasure.

`ir_error` derives from `diagnostic_error`; its source range can be rendered
with `luca::render` just like a parse error.

## Tree dumps

Include `luca/dump.hpp` and call `luca::dump` with an AST program or an IR
module to get a labeled ASCII tree. Labels use short forms such as `dcl`,
`func`, `ctor`, `param`, `arg`, `pi` (dependent product), `mot` (motive), and
`scrut` (scrutinee). The IR dump includes names, module-local binding
identities, universe information and unresolved match and numeric
metadata. An absent term type is omitted. Source ranges are not printed; use
the nodes directly when checking locations. Dumps are for inspection and tests,
not a stable serialization format.

To bound recursion, trees deeper than `luca::max_dump_nesting` throw
`std::length_error`.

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
