# Core IR for Rocq and C++

Research date: 2026-12-23. This proposes a design; LUCA currently has a
surface parser, not a production type checker or backend. The experiments use
that parser and retain their generated [Rocq](experiments/core-ir-names/Generated.v)
and [C++](experiments/core-ir-names/generated.cpp).

## Recommendation

Use one dependently typed **logical core** as the common input to Rocq and to a
separate runtime-lowering pass:

```text
surface AST -> resolved and elaborated core -> Rocq checking
                                           -> runtime IR -> C++
```

The core must preserve types, proofs, universes, indexed matches and structural
recursion. Resolve surface conveniences once, before either backend sees them.
Keep source names for readability, but use unique identities for binding.

A Rocq-accepted file is evidence about the **generated Rocq terms**. It does
not by itself prove that the core, printer or C++ backend has the same meaning.
The prototype therefore calls its representation a *candidate*, not a checked
core.

## Core structure

A module owns immutable declarations and terms. An initial core can use:

```text
Term = Sort(Prop | Type(level)) | Local(id) | Global(id, universe_instance)
     | Pi(binder, body) | Lambda(binder, body) | Apply(function, arguments)
     | Let(binder, value, body) | Case(case)
Binder = { id, type }

Inductive = { id, universe_context, parameters, indices, result_sort, constructors }
Constructor = { id, family, fields, result_indices }
Definition = { id, universe_context, parameters, result_type, body,
               recursion: None | Structural(parameter_id), transparency, role }
Case = { family, universe_instance, parameters, scrutinee, scrutinee_indices,
         motive: (index_binders, subject_binder, result_type), branches }
Branch = { constructor_id, field_binders, body }
```

Parameters, indices and fields are ordered: later types may refer to earlier
binders. Record universe parameters, instances and constraints; reject unsolved
metavariables at the checked boundary. Preserve definition transparency because
it changes which terms are definitionally equal. A theorem is a definition
whose result has sort `Prop`; a test is a separate executable entry returning
the designated `Bool`.

For example, `Vec` and `flip` need the following information:

```text
Vec(A: Type(u)) : N -> Type
  Nil                          : Vec(A, Z)
  Cons(m: N, b: A, tail: Vec(A,m)) : Vec(A, S(m))

flip(n: N, xs: Vec(Bit,n)) structural(xs) : Vec(Bit,n) =
  Case(xs, motive = (k, ys) => Vec(Bit,k),
       Nil              => Nil(Bit),
       Cons(m, b, tail) => Cons(Bit,m,negate(b),flip(m,tail)))
```

The motive binds an index and a subject; a branch binds constructor **fields**,
not uniform parameters. The subject and index scope over the motive, while
branch fields have separate scopes. The checker must instantiate field and
result types using the constructor's indices and check coverage, conversion,
elimination rules, positivity and recursion. Begin with a documented subset
and reject constructs the core cannot represent.

## Preserving names

Allocate printed names independently for Rocq and C++. Keep the original spelling
when it is legal and resolves to the same identity; otherwise choose a
deterministic fallback. Reserve usable source globals before choosing fallbacks,
so a renamed `class` cannot steal an existing `class_luca`. Reuse local names
in separate scopes and under safe shadowing. Retain an identity-to-target-name
map for diagnostics and debugging.

Put generated declarations in a Rocq module and a C++ namespace, and qualify
global and library references. This prevents a local from capturing a global
and allows C++ names such as `main` inside the generated namespace. Rocq needs
one exception: the inductive or recursive definition currently being declared
is not yet available under its module-qualified name. Emit that self-reference
unqualified and avoid capturing it with a local binder. The
[qualification probe](experiments/core-ir-names/qualification.v) checks this.

| LUCA name | Rocq | C++ | Why |
| --- | --- | --- | --- |
| `flip` | `flip` | `flip` | Valid in both targets. |
| `class` | `class` | `class_luca_1` | C++ keyword; `class_luca` is already used. |
| local `_` | `luca_underscore` | `_` | Rocq treats `_` as anonymous. |
| `EOF` | `EOF` | `EOF_luca` | A C++ header defines an `EOF` macro. |

C++ also reserves identifiers containing `__` or starting with an underscore
followed by an uppercase letter; leading underscores are reserved in the
global namespace. Macros expand before namespace lookup, so name allocation
must use the actual compiler, flags and headers. Preserve public names with an
explicit versioned ABI policy: adding a conflicting source name or changing
the macro environment can change a fallback. The prototype's allocation-order
identities are not stable across source edits.

## Checking and lowering

Use **bidirectional elaboration** during AST-to-core translation: synthesize a
term's type where possible, and otherwise check it against an expected type.
For `f(a)`, synthesize `f` as a dependent product, check `a` against its
domain, and substitute `a` into its result type. Expected types guide lambda
bodies, match motives and overloaded numeric operations. For example, checking
`flip` against `Vec(Bit,n)` lets the experiment infer the motive
`(k, ys) => Vec(Bit,k)` and check each branch at its constructor's index.

The [elaboration experiment](experiments/bidirectional-core/) implements that
approach for a restricted subset. It resolves scoped names, carries expression
byte ranges, solves `Nat`/`Int` constraints, and compares types after weak-head
reduction. An ambiguous or unsupported case is not a proof that the source is
invalid. Validate LUCA-specific rules as well as Rocq's rules: for example,
Rocq accepts a declaration labeled as a theorem whose type is `bool`, but LUCA
intends theorem results to be propositions.

Generate explicit Rocq terms from an immutable core snapshot, check them with a
pinned Rocq and libraries, and report assumptions for the relevant roots. Bind
the result to the snapshot, generated file and toolchain; require that record
before producing deployable C++. A hash associates artifacts but does not prove
the printer correct. To call the core itself *checked*, LUCA additionally
needs a trusted checker and correspondence argument, or a versioned way to
import and validate Rocq's elaborated terms and universe constraints.

The translation must preserve typing, binding, reduction and conversion; for
full equivalence, it must not introduce extra conversions either. C++ lowering
has a separate obligation to produce related observable values. Neither follows
from Rocq acceptance alone, and unsupported constructs must not silently
become axioms or admitted proofs.

Erase proofs and types only under a stated representation and erasure rule. An
index can be runtime data: the experiment's `exposed_index` returns it. Native
entry points must validate an index/value relationship or derive the index
from a representation that enforces it. Rocq permits equality transport from
proofs into data; an initial C++ backend may reject that operation until its
lowering is justified. Integer behavior, allocation, stack limits, exceptions
and foreign code also need explicit semantics.

## Evidence

The [core experiment](experiments/core-ir/) parses an indexed vector program,
emits Rocq and C++ from one candidate, and checks three source proofs including
recursive `flip_twice`. Rocq 9.3.1 compiles and rechecks the output; all nine
function, proof and test roots report closed assumptions. Rocq, C++ and an
independent oracle agree on all 127 bit vectors of lengths 0–6.

The [name experiment](experiments/core-ir-names/) feeds the same candidate to
identity-only and name-preserving emitters. Both Rocq modules recheck, with all
44 roots reporting closed assumptions. The outputs agree with the oracle on
127 vectors and 30 shadowing cases. It retains 115/121 Rocq names and 90/95
emitted C++ names in this sample; counts are per source declaration or binder,
exclude synthetic and erased names, and do not count qualification as a rename.
An injected `flip` macro causes only the C++ name to change and its native test
still passes.

Negative controls show the boundaries:

- Rocq rejects a wrong proof, an implementation change that invalidates a
  theorem, a bad index, a wrong decreasing argument and a wrong motive.
- A C++-only fault leaves Rocq output unchanged but fails a native test and
  changes 120 of 127 vector results. A bad proof also leaves the emitted C++
  unchanged before Rocq rejects it: the prototype is not a verification gate.
- Native code can construct a mismatched index/vector pair that Rocq rejects.
  Rocq also fills in universe information missing from the candidate.

The local elaborator infers six omitted motives and resolves 15 numeric
metavariables in the [example](experiments/bidirectional-core/example.luca).
Its [candidate excerpt](experiments/bidirectional-core/candidate-excerpt.json)
records inferred types and branch field types; the generated
[Rocq](experiments/bidirectional-core/Generated.v) rechecks 23 roots, including
eight proofs. Rocq agrees with an independent oracle on 127 vectors and accepts
587 additional `Nat`/`Int` arithmetic proofs, including division by zero.
Local checks catch wrong indices, proof terms, numeric types, constructor
parameters and unbound names with source ranges. They correctly leave some
conversion and universe cases unsupported; Rocq accepts both `1+n = Succ(n)`
by reflexivity and a valid universe case the prototype cannot handle.
Conversely, the prototype accepts examples with a bad recursion guard or
non-positive inductive, which Rocq rejects. The local result is therefore
provisional.

The C++ prototype supports only a small first-order slice. Its `N`, `Bit` and
`Vec` aliases share one tagged value type, so they do **not** enforce source
types or indices. The experiments do not prove core-to-Rocq correspondence,
proof erasure or C++ correctness. `Print Assumptions` is useful for these
controlled examples, not a general assumption-auditing interface. The naming
probe uses the installed Rocq parser and GCC/Clang-style macro discovery; other
imports, compilers, flags or headers need their own checks. The local
elaborator has only a numeric constraint solver, limited motive inference and
conversion, and no universe, positivity or recursion-guard checker. It does
not produce C++.

## Reproduce

```sh
CXX=g++ research/experiments/core-ir/run.sh
CXX=g++ research/experiments/core-ir-names/run.sh
CXX=g++ research/experiments/bidirectional-core/run.sh
```

All three experiments also passed with `CXX=clang++`, Rocq 9.3.1, GCC 16.2.1 and
Clang 23.1.8. Their READMEs explain how to retain generated outputs and inspect
the [name map](experiments/core-ir-names/names.json).
