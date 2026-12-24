# Rocq and C++ from the current IR

Research date: 2026-12-24. The [experiment](experiments/current-ir-backends/)
uses the current parser and `ir::lower`, and emits both targets directly from the
resulting `luca::ir::module`. This establishes feasibility for a useful slice;
it does not establish a verified compiler.

## What works

One [source program](experiments/current-ir-backends/example.luca) contains an
indexed `Vec`, Boolean negation, structural recursion over naturals and vectors,
a polymorphic identity function, `let`, natural and signed arithmetic, five
proofs, and three tests. The [Rocq output](experiments/current-ir-backends/Generated.v)
contains the indexed inductive, dependent match motives, structural fixpoints,
`Eq`/`refl`/`cong`, and the source proof terms. The most involved proof is
`flip_twice`, a recursive proof over indexed vectors that uses congruence and a
nested Boolean match. The [C++ output](experiments/current-ir-backends/generated.cpp)
uses the same IR declarations and IDs, omits the theorems, and erases
`Type`-valued parameters while retaining vector indices and fields. Both
outputs preserve source names where possible.

Rocq 9.3.1 compiled and rechecked all 19 source definitions. Each reported
`Closed under the global context`. Rocq additionally checked 696 ground
observations against independent expected results. A GCC 16.2.1 executable using
GMP agreed with the same Python oracle on those 696 observations. They include:

- All 127 Boolean vectors of lengths 0–6, checking both `flip` and the exposed
  index, and validating every stored vector index in the native observations.
- Boolean pattern matching and polymorphic identity; structural natural-number
  recursion; natural subtraction, multiplication, division and remainder.
- Signed division and remainder with positive, negative and zero divisors, plus
  arithmetic on 81-digit integers. Signed quotient truncates toward zero, and
  division by zero returns zero with the dividend as remainder.
- All three source tests evaluated to `True` in both targets.

These are finite differential checks. The recursive `flip_twice` theorem is a
Rocq proof for all well-typed inputs of the **generated Rocq function**; it is
not a proof of the C++ implementation.

## Preserving source names

The prototype applies the identity-based naming approach from
[research 0011](0011-core-ir-rocq-cpp.md) to the current IR. Names are
presentation: binding, references and constructor tags still use module-local
IR identities. Rocq and C++ names are allocated separately, with valid user
globals reserved before fallbacks are chosen. The [name map](experiments/current-ir-backends/names.txt)
records each source name, ID and target spelling.

Rocq globals and library primitives are qualified; an inductive or recursive
definition's own name remains unqualified until Rocq has installed it. C++
globals and runtime helpers are fully qualified, with the helpers in a separate
namespace. Generated namespaces and match temporaries avoid source spellings.

The allocator follows binder scopes and reuses a spelling for safe shadowing.
For `let x: Bool = x in x`, Rocq keeps both occurrences of `x`; C++ renames the
inner binder because a C++ variable enters scope in its own initializer. If a
Rocq recursive function's fallback name would be captured by a parameter, the
parameter is renamed. The same protection applies to an inductive's
self-reference.

The research driver probes the installed Rocq parser for candidate and fallback
identifiers, and asks GCC's preprocessor for macros using the target flags and
headers. For example, `class` is valid Rocq but a C++ keyword; `fix` is a Rocq
keyword but valid C++. If a user also declares `class_luca`, the fallback for
`class` becomes `class_luca_1` so it cannot steal the valid spelling. A visible
`EOF` macro forces a C++ fallback even when the identifier is namespace-qualified.
The [collision input](experiments/current-ir-backends/names.luca) also exercises
library names, runtime helpers, reserved identifiers, nested shadowing and
module-name collisions; its [name map](experiments/current-ir-backends/collisions/names.txt)
shows the target-specific decisions.

The vector and arithmetic program preserves all 22 source global names in Rocq
and all 16 global names actually emitted in C++; theorem and type erasure
account for the other C++ declarations. Rocq rechecked 42 definitions in the
name-collision program, and 18 observations agreed across both targets. An
injected `flip` macro changes the C++ spelling while leaving Rocq output
unchanged; the native test still passes.

## Boundaries revealed by the prototype

`ir::lower` produces a resolved candidate, not a checked core. The Rocq emitter
prints unresolved `Type` levels as `Type`, leaving Rocq to infer universes; it
rejects unresolved numeric operators but does not solve all elaboration
obligations. The native emitter handles a first-order runtime slice and supports
lambdas in proof terms, not higher-order runtime calls. It rejects some
unsupported forms, but its checks are not an exhaustive language boundary.

The native value is a dynamic tag, GMP integer and recursive field vector.
This is convenient for exploring inductives and exact arithmetic, but does not
statically enforce source types or dependent indices. A deliberate probe passes
a length-one vector with index two: Rocq rejects the corresponding call, while
the native entry point accepts it. Even the retained index fields are not
validated at the native boundary. Recursive value copying, allocation failures,
stack limits, and native calling conventions are also outside the modeled
semantics.

Name discovery depends on the tested Rocq, GCC, flags and headers. A different
environment, extra headers, syntax extensions or compiler needs its own rules
and tests. The snapshot's compiler and macro fingerprint is a comparison aid,
not a complete provenance record. The prototype rejects macros that conflict
with some fixed runtime tokens rather than renaming them. Per-identifier Rocq
subprocess probes are slow; a production implementation needs a tested,
versioned parser interface or equivalent cached rules.

The negative controls are important:

- A wrong `refl`, an invalid structural recursive call, and a type mismatch
  lower to IR but fail Rocq compilation. A false source test still compiles as a
  `bool` definition, and fails only when explicitly checked to equal `true`.
- A higher-order runtime application and an unresolved number are rejected by
  the experiment. A C++-only mutation leaves the Rocq output intact but fails
  native observations.
- Rocq acceptance checks the emitted terms and proofs, not the fidelity of the
  IR-to-Rocq printer, native erasure, or C++ translation. The prototype neither
  proves those translations nor binds a Rocq result to native output as a
  trusted artifact.

## Implications for a real pipeline

The current IR already carries enough binding identities, constructor fields,
case motives and recursion metadata to print these examples. The next boundary
should make elaboration obligations explicit: check types, numeric choices,
coverage, universes, positivity, structural recursion, and the intended
`theorem`/`test` roles before calling the IR checked. Preserve the checked
snapshot and its assumptions and toolchain identity across Rocq and runtime
lowering.

Native lowering needs explicit erasure rules and a representation relation. In
particular, determine which indices are runtime data, and enforce or derive
index/value relationships at external entry points. Decide separately how to
handle proof elimination into data, arbitrary precision arithmetic, resource
limits and native interoperability. Source-location-aware diagnostics, stable
public names across source edits, and a versioned ABI also remain open. A proof
that generated Rocq checks and a suite of differential examples are useful
evidence, but neither replaces a correctness argument for the emitters and
runtime.

Reproduce the checks with the [experiment runner](experiments/current-ir-backends/run.sh).
