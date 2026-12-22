# A minimal CIC-oriented language for LUCA

Research date: 2026-12-20

The current prototype syntax is in [luca.ebnf](../src/luca.ebnf). This older
proposal and its experiments retain the earlier `fn` spelling and explicit
match motives; the current grammar permits an omitted motive. Later
investigations cover
[syntax, IR and Rocq checking](0005-cic-syntax-ir-rocq.md) and
[structural recursion](0006-cic-structural-recursion.md); the current arithmetic
proposal is described in [CIC arithmetic](0007-cic-arithmetic.md).

This is a proposal; the lexer and surface parser follow the current EBNF,
but the language's semantics are not implemented. It targets a small, pure,
terminating fragment that can express dependent programs
and explicit proof terms. LUCA owns a shared core, sends a faithful translation
of that core to Rocq for checking, and emits C++ from the same core. The
compiler is responsible for preserving the checked program's behavior in that
C++.

The [experiment](experiments/cic-core-slice/) checks a proposed surface example
with a syntax recognizer, a **handwritten** Rocq counterpart, and a separate
**handwritten** C++ counterpart. It does not implement the translations or
establish their correctness.

A follow-up [App Store view-model experiment](experiments/app-store-viewmodel/)
generates a proposed surface example, Rocq and C++ from one finite model.

## Recommended first subset

| Feature | Initial design | Why it is needed |
| --- | --- | --- |
| Universes | `Prop` and universe-polymorphic `Type`, with Rocq-compatible constraints | Propositions, data types, and generic definitions without `Type : Type`. |
| Dependent functions | Explicit parameters, dependent function types, lambdas and application | Types and propositions may depend on values. |
| Inductives | Strictly positive inductive families, uniform parameters and indices | Algebraic data, natural numbers and length-indexed vectors. |
| Elimination | Exhaustive dependent `match` with an explicit result motive | Inspect indexed values and express induction. |
| Recursion | `decreases` names one structural argument; Rocq must accept the guard | Programs and proofs over finite inductives. |
| Equality | Prelude `Eq`, `refl` and `cong` | State and prove equations about programs. |
| Theorems | Explicit proof terms, checked against a proposition by Rocq | Keep theorem checking distinct from proof search. |
| Tests | Named, closed `Bool` expressions run against the C++ output | Check concrete executable behavior independently of proof checking. |

This is a CIC-oriented subset, not all of CIC or all of Rocq. There are no
axioms, admitted proofs, native holes, arbitrary Rocq commands, effects,
coinductives, mutual definitions, or general recursion in the first subset.
Implicit arguments, notations and tactics can be added later as elaboration or
proof-construction conveniences; the checked core still needs explicit terms.
In particular, Rocq checks a supplied proof term. It does not automatically
discover a proof for every stated theorem.

## Example

The complete [proposed LUCA file](experiments/cic-core-slice/example.luca)
includes `Nat`, `Bool`, `Vec`, `negate`, `flip`, three theorems and a runtime
test. Treat it as a combined prelude-and-example unit: it defines `Bool`
explicitly to show its shape, while `Eq`, `refl` and `cong` are supplied by
the prelude. A normal compilation would load the standard `Bool` declaration
once rather than redeclare it. The compiler identifies that type and its
constructors by their prelude symbols, not by the spelling of arbitrary user
declarations.

```luca
inductive Vec(A: Type) : (n: Nat) -> Type {
  Nil : Vec(A, Zero);
  Cons(n: Nat, head: A, tail: Vec(A, n)) : Vec(A, Succ(n));
}

fn flip(n: Nat, xs: Vec(Bool, n)) -> Vec(Bool, n) decreases xs =
  match xs as ys in Vec(k) return Vec(Bool, k) {
    Nil => Nil(Bool);
    Cons(m, b, tail) => Cons(Bool, m, negate(b), flip(m, tail));
  };

theorem flip_nil() : Eq(Vec(Bool, Zero), flip(Zero, Nil(Bool)), Nil(Bool)) =
  refl(Vec(Bool, Zero), Nil(Bool));

test flip_true =
  match flip(Succ(Zero), Cons(Bool, Zero, BTrue, Nil(Bool)))
      as ys in Vec(k) return Bool {
    Nil => BFalse;
    Cons(m, b, tail) => negate(b);
  };
```

`Vec` has the uniform parameter `A` and the index `n`. Constructor expressions
pass `A` explicitly, as in `Nil(Bool)` and `Cons(Bool, m, b, tail)`. In a
pattern the uniform parameter is fixed by the matched value, so `Nil` and
`Cons(m, b, tail)` bind only constructor fields. `flip`'s return type states
that it preserves length. `decreases xs` marks the structural recursion;
the recursive call uses the constructor's `tail`.

In the match motive, `k` names the varying index and `ys` names the matched
value at that index. They are in scope in the expression after `return`.
Each branch is checked after substituting its constructor and index into that
motive. Here the motive does not use `ys`; it is included to demonstrate the
form needed for the dependent proof in the full example. In a `Bool` match,
the `in` clause is unnecessary because `Bool` has no indices.

The full example also proves `flip_cons`, the defining equation for each
nonempty vector, and `flip_twice`, by recursion on the vector and congruence on
its tail. The latter uses a motive depending on both `k` and `ys`. The test
executes a single example and expects `BTrue`; it is not a theorem. The
`flip_twice` theorem by itself is not a complete specification of negation:
the identity function also satisfies it. The `flip_nil` and `flip_cons`
equations constrain what this particular `flip` does, using the separately
defined `negate`.

For the proposed vector representation, the `flip_true` test could become
this C++ function, called by a generated test runner. This is illustrative;
the experiment does not generate it.

```cpp
bool test_flip_true() {
  const auto result = flip(std::vector<bool>{true});
  return !result.empty() && !result.front();
}
```

It calls the emitted `flip`, and a false result fails the test. This one
example does not test every vector or prove the backend correct.

## Concrete grammar

This EBNF describes the proposed surface fragment. `{ x }` means zero or
more repetitions; `[ x ]` means optional. The recognizer in the experiment
accepts this syntax but does not resolve names or check types.

```ebnf
program       = { declaration } ;
declaration   = "inductive" id [ binders ] ":" expr
                "{" { constructor } "}"
              | "fn" id binders "->" expr [ "decreases" id ] "=" expr ";"
              | "theorem" id binders ":" expr [ "decreases" id ] "=" expr ";"
              | "test" id "=" expr ";" ;
constructor   = id [ binders ] ":" expr ";" ;
binders       = "(" [ binder { "," binder } ] ")" ;
nonempty-bind = "(" binder { "," binder } ")" ;
binder        = id ":" expr ;
names         = "(" [ id { "," id } ] ")" ;
pattern       = id [ names ] ;

expr          = "fn" nonempty-bind "=>" expr
              | "let" id [ ":" expr ] "=" expr "in" expr
              | "match" expr [ "as" id ] [ "in" id names ] "return" expr
                "{" { pattern "=>" expr ";" } "}"
              | "(" binder ")" "->" expr
              | application [ "->" expr ] ;
application   = atom { "(" expr { "," expr } ")" } ;
atom          = id | "Type" | "Prop" | "(" expr ")" ;
```

An identifier is `[A-Za-z_][A-Za-z_0-9]*`, excluding the keywords shown in
the grammar and `decreases`, `as`, `in`, and `return`. `//` starts a line
comment. There are no literals or operators in this subset. Application binds
more tightly than `->`; arrows associate to the right. `f(a, b)` means
`f(a)(b)`, and `(x: A) -> B` is a dependent function type. `A -> B` is the
nondependent case. Multiple lambda or declaration binders also elaborate to
nested functions in order. Empty declaration binder lists declare constants;
empty applications and empty lambdas are not allowed. Arguments are explicit.

Declarations are ordered. A definition can refer to earlier definitions; a
recursive `fn` or `theorem` can refer to itself only with `decreases`. Mutual
recursion and forward references are excluded. Top-level names, including
constructor and prelude names, cannot be redeclared or overloaded. Binder
scopes are lexical and left to right. `let` is nonrecursive. A constructor's
fields may depend on its earlier fields and on the family's uniform parameters.
The family name is in scope in constructor types; index binders in the family
signature are not constructor fields. Pattern names bind fields in their
branch only and must be distinct; `_` is an ordinary name, not a
wildcard. Compiler-generated names must be hygienic.

An indexed match's `in Family(k, ...)` binds its **indices**, not its uniform
parameters, in the motive. The parameters come from the scrutinee's type.
The optional `as` binder and index binders do not escape the motive, and branch
patterns provide fresh field binders. `return` is mandatory so dependent
elimination does not require motive inference. Patterns are constructor names
with field names, with one branch per constructor, including constructors whose
indices are impossible for a particular scrutinee. The first subset has no
nested patterns. Empty inductives and empty matches are syntactically allowed;
typing and Rocq's elimination restrictions still apply.

## Static semantics and Rocq mapping

LUCA's core needs explicit universes, dependent products and lambdas,
applications, let bindings, inductive declarations and constructors,
dependent matches, and guarded fixpoints. Name resolution must use binder
identities rather than text. Conversion needs the same relevant computation
rules as the pinned Rocq version, including reduction of definitions,
matches and guarded fixpoints; tree equality is insufficient.

| LUCA | Rocq target |
| --- | --- |
| `Prop`, `Type` | Rocq sorts and universe constraints. Each written `Type` gets an inferred level; generalize and retain the declaration's constraints rather than identifying all levels or assuming `Type : Type`. |
| `(x: A) -> B`, `fn (x: A) => e`, `f(x)` | Dependent product, lambda, application. |
| `inductive`, constructor | Rocq inductive and constructor with matching parameters, indices and universe instance. |
| `match ... return ...` | Rocq dependent match with the corresponding motive and branches. |
| Recursive declaration with `decreases xs` | Guarded `Fixpoint` with `{struct xs}`. The kernel's actual guard and positivity checks are authoritative. |
| `Eq(A, x, y)`, `refl(A, x)` | The prelude equivalents of `@eq A x y` and `@eq_refl A x`; `Eq` has sort `Prop`. |
| `cong(A, B, f, x, y, p)` | A universe-polymorphic prelude proof that equality is preserved by `f`, implemented by equality elimination in `Prop`. |
| `theorem name(...) : P = proof` | A definition of the supplied proof term at `P`; a recursive proof is a guarded `Fixpoint`. Preserve transparency where conversion depends on it. |
| `test name = e` | Check that `e` has the designated prelude `Bool` type; a test runner evaluates its C++ result and fails unless it is `BTrue`. |

The initial surface spelling `Type` hides universe levels, not their existence.
The implementation must construct and retain the inferred universe context,
including constraints, and reject inconsistent contexts. How a prototype
retrieves and stores those contexts from Rocq elaboration is still an open
engineering task. A declaration can be generic over universe levels; an
implementation that assigns every occurrence to one fixed universe will not
implement this proposal. `Prop` is Rocq's impredicative proposition sort;
elimination from `Prop` follows Rocq's restrictions, including its special
cases, rather than an unrestricted conversion of proofs into data.

For the prelude, `cong` has the type:

```text
(A: Type) -> (B: Type) -> (f: A -> B) ->
(x: A) -> (y: A) -> (p: Eq(A, x, y)) -> Eq(B, f(x), f(y))
```

It can be defined without an axiom, as the experiment demonstrates. The
compiler should keep the source/core declaration of each program and proof
and translate it, not substitute a separate Rocq implementation or a theorem
about an unrelated function. Generate explicit, hygienic names and arguments;
do not expose arbitrary Rocq vernacular or unchecked directives as LUCA terms.
Rocq must reject ill-typed terms, nonpositive inductives, invalid eliminations,
universe inconsistencies and nonterminating fixpoints. The compiler can check
some of these earlier for diagnostics, but cannot treat a provisional core as
verified before Rocq accepts its faithful translation.

The C++ backend needs resolved type and relevance information. For a first
prototype, support only cases for which the necessary annotations are known
and reject unresolved cases. A general way to exchange elaborated terms,
universe constraints, and diagnostics with Rocq, while proving or validating
their correspondence to LUCA's core, remains to be designed. Parsing a `.v`
file successfully is not, by itself, a verified elaboration of arbitrary LUCA
source.

## The compiler's correctness obligation

For each supported executable core term, define a relation between its LUCA
values and their C++ representations. The target obligation is: for related,
valid inputs, if evaluation of the pure LUCA program produces a value, its
emitted C++ runs without undefined behavior and produces a related value,
under the stated target, runtime and resource assumptions. Function values,
inductives, index representations and observable results need corresponding
relations. The Rocq translation must also preserve the core's definitions and
theorem statements. Together, these obligations connect a checked theorem
about the core to the corresponding observable C++ behavior; an arbitrary
logical statement is not automatically a C++ runtime assertion.

For the example, a possible C++ representation of `Vec(Bool, n)` is
`std::vector<bool>` whose actual length represents `n`. The public C++ entry
point can take just that vector **for this function**, because `n` is not
otherwise observed. `flip` returns a vector of the same size with each element
negated. A different function could return or compute with `n`: its index
cannot simply be dropped, although a justified representation might recover it
from the vector's length. Externally supplied representations must satisfy the
relation before generated code relies on it.

Proofs in `Prop` may be erased only after checking their uses. Initially reject
computational elimination on proofs, including equality transports, unless a
particular use has a justified representation-preserving lowering. Rocq
allows some singleton `Prop` elimination into data; assuming all `Prop`
matches are harmless would be too broad. Type arguments, indices and other
values of sort `Type` are not automatically erasable. `Nat` is unbounded in
the source, so replacing an observable `Nat` with a bounded C++ integer needs
an explicit representation or proved bounds. The example does not export an
observable `Nat`.

The initial semantic claim must state its resource boundary: C++ containers
have finite sizes, allocations can fail, and execution can exhaust stack or
other resources. Normal-result correspondence under sufficient resources is
not a promise of total execution on finite hardware. If failures are part of
the supported interface, give them explicit semantics; do not silently
equate an exception, overflow or undefined behavior with a LUCA value.

To establish the obligation rather than merely trust it, formalize the core
and the supported C++ subset, then prove the Rocq and C++ translations preserve
the relevant relation, including erasure and runtime representation. A possible
alternative is a per-program translation validator with checkable equivalence
evidence, provided it validates the actual emitted C++ and has a faithful model
of the used C++ subset and runtime. Neither approach is implemented here, and
both must account for the textual emitter, runtime, C++ toolchain, and their
remaining trust assumptions. A proof about an abstract C++ AST alone does not
automatically cover a faulty printer or library implementation.

Until such evidence exists, the compiler must still be engineered against this
obligation, but its translations, runtime and C++ toolchain remain trusted.
Generated-code tests, differential tests against Rocq evaluation, sanitizers,
and multiple C++ compilers are useful evidence and regression checks; finite
tests do not establish the general compiler-correctness theorem. The experiment
deliberately breaks the C++ counterpart to show why a successful Rocq proof
alone cannot detect a backend defect.

## Design choices

The alternative to a distinct LUCA surface syntax is to accept Rocq source
directly. That gives immediate access to mature notation, elaboration and proof
automation, but arbitrary Rocq terms, tactics, plugins and declarations would
greatly expand what the LUCA C++ backend must understand. The proposed explicit
fragment keeps the initial translation and executable subset reviewable. It
can later accept convenient surface features or use tactics to construct proof
terms, provided the resulting terms enter the same checked core and unsupported
executable constructs are rejected.

Requiring match motives and explicit arguments makes early examples longer than
an inference-heavy syntax. It also makes index refinement and the generated
Rocq term visible. Motive and argument inference can be layered on after the
explicit form and its diagnostics work. Similarly, `test` declarations keep
examples alongside specifications; an external C++ test harness should remain
possible for integration behavior outside the pure language.

## Verification gate and next experiments

1. Parse and resolve source to one explicit core snapshot; produce the Rocq
   definitions, theorem statements and proof terms from that snapshot. Reject
   unsupported constructs rather than replacing them with assumptions.
2. Run a pinned Rocq version in a fresh directory with controlled options and
   dependencies. Kernel-check the result and audit transitive assumptions for
   each exported theorem and executable root. The initial mode permits no
   axioms or admitted dependencies. `Print Assumptions` is useful evidence but
   its text output is not a general, unambiguous auditing API.
3. Emit C++ from that same checked snapshot, compile it, and run the named
   tests. Report Rocq proof status, runtime test status and backend-correctness
   evidence separately; bind them to the exact core, outputs, dependencies and
   tool versions. Until the backend correspondence is established, label it
   trusted or unverified rather than reporting the C++ as formally proved.
4. Build a real shared-core vector slice and test incorrect proofs, invalid
   shared definitions, indirect assumptions and deliberately broken C++.
   Then investigate a semantic correspondence proof or validator for that
   slice, including the actual representation and resource assumptions.

The current experiment validates individual Rocq and C++ mechanisms only. It
has no LUCA elaborator, shared IR, translation, generated C++, generalized
assumption auditor, or compiler-correctness proof. The open design decisions are
how to obtain elaborated universe/type information, how to formalize the
supported C++ subset and runtime, and which executable dependent constructs can
be lowered safely in the first implementation.

## References

- [Rocq source and reference manual](https://github.com/rocq-prover/rocq), and
  the locally tested Rocq 9.3.1 behavior recorded in the experiment.
- [MetaRocq](https://github.com/MetaRocq/metarocq), for formalized Rocq and
  verified-erasure research.
- [CertiRocq](https://github.com/CertiRocq/certirocq), as a reference for
  verified compilation from Rocq; it does not verify LUCA's C++ backend.
- Existing project research: [implementation stack](0001-language-implementation-stack.md)
  and [OCaml/Rocq investigation](0003-ocaml-rocq-first-stage.md).
