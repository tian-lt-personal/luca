# Leveraging Rocq's standard types and primitives

Research against Rocq 9.3.1, with the project's current [grammar](../src/luca.ebnf)
and existing arithmetic proposal as the starting point. This is research, not an
implemented LUCA-to-Rocq or LUCA-to-C++ translation. The earlier
[primitive syntax draft](0008-cic-primitives.md) remains a separate proposal.

Rocq's everyday standard types and its kernel primitives are different things.
The most direct initial mapping for the current language is `Bool` to Rocq
`bool`, `Nat` to `nat`, and unbounded `Int` to `Z`, using the corresponding
constructors and operations throughout a program and its proof. Rocq's
primitive `int` instead has 63-bit modular behavior. It is useful for an
explicit machine-word type, but it is not a replacement for the proposed
unbounded `Int`.

## What the installed Rocq provides

| Rocq type | Representation and implications | Candidate LUCA use |
| --- | --- | --- |
| `bool` | Inductive type in `Set`, with constructors `true` and `false`. It supports dependent matches and induction. It is data, not a proposition. | One canonical Boolean type and constructor identities for tests, terms, and patterns. |
| `nat` | Inductive Peano naturals, `O` and `S`. A logical numeral `n` has `n` successor constructors; matches and structurally recursive functions can use those constructors directly. | Existing `Nat`, `Zero`, and `Succ`, including dependent indices and `decreases`. |
| `N` | Inductive binary nonnegative integers: `N0` or `Npos positive`, with a binary `positive` representation. It is a different type from `nat`. | Possible separate binary natural type or a future optimization with a validated correspondence. |
| `Z` | Inductive binary integers: `Z0`, `Zpos positive`, or `Zneg positive`. It is unbounded mathematically. | Existing unbounded `Int`; use `Z` operations and explicit literal scopes. |
| `PrimInt63.int` | Kernel primitive word with 63 bits. `%uint63` and `%sint63` are different interpretations and operations on the **same** Rocq type. | An explicitly specified 63-bit word type, not the current unbounded `Int`. |
| `String.string` | `Stdlib.Strings.String.string` is inductive, with `EmptyString` and `String` carrying an 8-bit `ascii` value. | A simple logical byte-string model if byte semantics are chosen. |
| `PrimString.string` | A distinct kernel primitive byte-string type. Its length and character values use `PrimInt63.int`; it has a `max_length`. | A separate bounded primitive-string model only after specifying its edge cases and trust policy. |
| `PrimFloat.float` | Kernel primitive IEEE 754 binary64; IEEE comparison and Leibniz equality tests are different operations. | A future explicit float type, with specified rounding, NaN, and zero behavior. |

`positive`, `N`, and `Z` use binary constructors, whereas `nat` uses successors.
That is a representation difference, not a performance benchmark. Large `nat`
literals and reductions can place very different demands on Rocq from binary
numbers; measure real workloads before selecting a representation for speed.
`N` is not definitionally `nat`. Replacing `nat` with `N` would change source
constructor matches, dependent indices, and guarded recursion. The probe shows
that a naive fixpoint recurring on `N.pred n` is rejected by Rocq's structural
guard. The standard library provides `N.peano_rec` and `N.peano_ind` as one
alternative: the probe implements a predecessor-style recursion with them and
proves its result equals `N.to_nat`, without extra assumptions. However, the
successor equation for that recursion is not definitionally reducible for a
symbolic `N`; `eq_refl` fails, while the library's `N.peano_rec_succ` proves
the equation propositionally. The equivalent successor equation for the
probe's structurally recursive `nat` function holds by `eq_refl`. A translation
that relies on definitional reduction in dependent types may therefore require
explicit equality proofs and transports. A general correspondence for LUCA
programs remains to be established; this example is not a substitute for it.

There is also `Stdlib.ZArith.Int.Int`, an **abstract module signature**, not
the same object as `PrimInt63.int`. Its parameters include operation laws; its
concrete `Z_as_Int.t` is definitionally `Z`, and the checked example
`Z_as_Int.i2z_add` is closed under the global context. Audit the assumptions of
a particular module instance or theorem rather than assuming every use of an
abstract signature has the same trust status.

## Semantics that must match across targets

The current proposal uses unbounded `Nat` and `Int`. For that proposal, map a
resolved `Nat` literal and operation to `nat`/`Nat.*`, and a resolved `Int`
literal and operation to `Z`/`Z.*`. `Nat.sub 2 3` is zero; in the probed
version division by zero returns zero and remainder by zero returns the
dividend. On negative integers, `Z.div (-7) 3 = -3` and
`Z.modulo (-7) 3 = 2`, while `Z.quot (-7) 3 = -2` and
`Z.rem (-7) 3 = -1`. The current EBNF chooses the latter pair. Selecting
functions explicitly avoids changing semantics when notation scopes change.

For a 63-bit word, unsigned values range from `0` through `2^63 - 1`; the
signed interpretation ranges from `-2^62` through `2^62 - 1`. Addition wraps
modulo `2^63`. The probe establishes, for example, that unsigned max plus one
is zero, a left shift of one by 63 is zero, and the signed minimum divided by
minus one produces the signed minimum. The signed division specification in
`Sint63Axioms` explicitly excludes that overflow case. The same word compares
differently with signed and unsigned comparisons, so a LUCA type checker and
IR must remember which operation is intended even though the Rocq type is the
same. Rocq's out-of-range numeral notation is rejected in the tested cases.

A C++ `std::uint64_t` wraps modulo `2^64`, not `2^63`; a `std::int64_t` is not
a signed 63-bit word. A backend must explicitly implement the intended width,
signed interpretation, shifts, overflow and zero-divisor cases. Conversely,
`Z` and `nat` cannot be faithfully represented by fixed-width C++ values for
all inputs without a checked bound. A proof about a Rocq implementation does
not by itself prove a native representation, overflow rule, foreign function,
or C++ translation correct.

The two Rocq string types are not interchangeable. The inductive
`String.get` returns an option and can distinguish out-of-bounds from a NUL
byte. The probe shows `PrimString.get` returns zero for an out-of-bounds read,
the same result as reading an actual zero byte; `PrimString.make` also takes a
`char63` that is an `int`, and a probed value of 511 produces byte 255. Both
models can represent bytes that are not valid UTF-8. In the tested Rocq build,
`PrimString.max_length` evaluates to 16,777,211; do not assume this observed
value is portable to other builds. The library's primitive-string specifications
state that `make` is bounded and `cat` truncates to `max_length`; those
statements are axioms, not proofs of C++ behavior. A LUCA `string` design must
choose byte versus Unicode-scalar semantics, NUL handling, length and indexing,
normalization, bounds, and foreign-input validation explicitly.

For floats, the probe verifies `PrimFloat.eqb nan nan = false`, while
`PrimFloat.Leibniz.eqb nan nan = true`; IEEE equality also considers positive
and negative zero equal, while the Leibniz test distinguishes them. A future
float feature must choose which equality is exposed and establish that the C++
target's arithmetic and compilation settings preserve the selected semantics.
No float mapping is proposed for the current grammar.

## Kernel checking and assumptions

In the installed sources, `bool`, `nat`, `N`, `Z`, and the inductive string are
ordinary inductive definitions. `PrimInt63.int`, its operations,
`PrimString.string`, and `PrimFloat.float` are declared with Rocq's
`Primitive` command. They and their evaluator are part of the trusted Rocq
implementation. On this Rocq version, `Print Assumptions` reports even those
kernel primitive declarations under `Axioms:`. For example, the concrete
`eq_refl` proof that word addition wraps reports the primitive `int` and
`PrimInt63.add`; it does not require the separate `Uint63Axioms.add_spec`.

That is distinct from a source declaration written `Axiom`. `Uint63Axioms`
explicitly assumes specifications such as `add_spec` and `of_to_Z`.
`Uint63.add_comm` transitively depends on those specifications. Likewise,
`PrimStringAxioms.length_spec`, `get_spec`, and `cat_spec` are explicit
axioms. The probe's `rocq check` accepts the file using these library axioms:
acceptance means the terms type-check relative to their declared assumptions,
not that those assumptions have been independently proved.

A verification policy must therefore audit each exported theorem's transitive
assumptions. It should distinguish known, pinned kernel primitive declarations
from explicit library or user axioms by their actual identities and kinds; it
must not silently approve every entry under `Axioms:` or reject every kernel
primitive merely because of that heading. Pin Rocq and the relevant libraries,
make the allowed trusted boundary visible, and treat proof-checker, primitive
implementations, source-to-Rocq translation, and Rocq-to-C++ correspondence as
separate trust obligations. `Print Assumptions` is evidence about dependencies,
not a proof that those components or the user's specification are correct.

## Translation and surface AST implications

A direct first-stage translation can use Rocq's existing identities instead of
redeclaring lookalike inductives: map prelude `Bool`/Boolean literals to one
`bool` and its constructors, `Nat`/`Zero`/`Succ` to `nat`/`O`/`S`, and `Int` to
`Z`. If the project retains a custom prelude inductive instead, use that same
inductive consistently; a custom `Bool` is not definitionally Rocq `bool`.
Resolve by symbol identity rather than spelling, and emit hygienic, unambiguous
Rocq names. `Corelib.Init.Datatypes.bool`, `Corelib.Init.Datatypes.nat`, and
`Corelib.Numbers.BinNums.Z` are accepted qualified names in the tested version.
A source alias for a constructor should lower to the actual Rocq constructor in
a pattern; merely emitting a Rocq `Definition` alias can be parsed as a binder.

Keep surface syntax and elaborated meaning distinct. The proposed surface AST
in [0008-cic-primitives.md](0008-cic-primitives.md) preserves primitive-type, Boolean and
string literal spelling and Boolean patterns; decimal literals remain unbounded
and type-directed. Elaboration should resolve each operation and constructor to
one canonical identity, decide `Nat` versus `Int`, validate and decode string
literals, and build a candidate IR. Generate both Rocq terms and eventual C++
from the corresponding checked program, not independent handwritten versions.
The interchange needed to establish that the candidate IR corresponds to
Rocq's elaborated and checked term is still an open design problem.

## Reproducible evidence

The local [probe](experiments/rocq-stdlib-primitives/run.sh) uses Rocq 9.3.1
and a C++23 compiler:

```sh
research/experiments/rocq-stdlib-primitives/run.sh
research/experiments/cic-primitives/run.sh
```

The first probe compiles and kernel-rechecks `logical.v`, `machine.v`, and
`axioms.v`, verifies positive and expected negative cases, and checks the
reported assumptions. Representative `nat`, `Z`, inductive-string, and
concrete `Z_as_Int` facts, plus proofs about the Boolean and recursive
natural-number functions and the `N` eliminator, are closed under the global
context. Concrete machine proofs list primitive declarations, while the
selected generic library laws also list `add_spec`, `of_to_Z`, or
`length_spec`. The C++ probe illustrates
why 63-bit and ordinary 64-bit arithmetic differ. The second probe checks the
previous Boolean and byte-string examples, including embedded NUL.

These are handwritten reference programs and selected observations, not a
benchmark, a complete specification of every primitive edge case, or output
from a LUCA translator. The reported primitive string limit and exact printed
assumption names are specific to the tested installation. The current
production grammar, parser, and lexer have not been changed by this research.

The inspected primary sources are in the installed Rocq libraries under
`$(opam var lib)/rocq-core/rocq.d/Init/Datatypes.v`,
`Numbers/BinNums.v`, `Numbers/Cyclic/Int63/PrimInt63.v`,
`Numbers/Cyclic/Int63/Uint63Axioms.v`, `Numbers/Cyclic/Int63/Sint63Axioms.v`,
`Strings/PrimString.v`, `Strings/PrimStringAxioms.v`, and `Floats/PrimFloat.v`;
`$(opam var lib)/rocq-stdlib/rocq.d` contains `Strings/String.v`,
`Strings/Ascii.v`, `Numbers/Cyclic/Int63/Uint63.v`,
`Numbers/Cyclic/Int63/Sint63.v`, `NArith/BinNat.v`, and `ZArith/Int.v`.
