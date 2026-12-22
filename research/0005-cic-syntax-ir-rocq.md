# CIC syntax, IR, and Rocq checking

Research date: 2026-12-20. These are prototype findings, not an implemented
LUCA compiler. The current syntax proposal is [luca.ebnf](../src/luca.ebnf).
The earlier [language proposal](0004-cic-language-design.md) and experiment sources
use `fn`; the current grammar uses `function`. LUCA source comments use `//`;
comments in the EBNF file itself use `(* ... *)`.
The grammar now permits omitted constructor results and match motives; their
elaboration is not implemented by the production parser.

## Conclusion

The current syntax is a promising starting point for a small CIC-oriented
frontend. Explicit binders, argument lists, return types, match motives and
structural recursion choices make a translation to Rocq relatively direct.
They do not by themselves produce a typechecked IR or prove the translation
correct.

For an initial design, distinguish a **resolved candidate IR** from a
**checked IR**:

1. Parse and resolve names into an IR with unique binder identities and source
   locations. Preserve declaration order, signatures, parameters, constructor
   fields, match motives and branches, and structural recursion annotations.
   Resolve the index telescope as part of elaboration.
2. Translate the candidate to Rocq and require elaboration and kernel
   checking. Also enforce LUCA-specific rules that Rocq does not enforce.
3. Obtain or validate the checked term's types, universe constraints and
   correspondence to the IR before treating the IR as checked. The interface
   for exchanging that information with Rocq remains to be designed.
4. Emit C++ from the corresponding checked snapshot and run the named tests.
   LUCA's compiler is responsible for preserving the checked behavior.

Possible core expressions are sorts, variables, dependent products, lambdas,
applications, lets, inductives and constructors, dependent matches, and
guarded fixpoints. Tests are executable declarations; they are not proof
terms. The exact IR representation is still an open design decision.

The grammar calls a typed name such as `x: A` a `binder`. That rule is used
for parameters, constructor fields, dependent products, lambdas and `let`.
`binder` describes the common scoping role; a C++ declarator is a different
part of a declaration. `typed_binding` is a possible alternative name, but no
rename was adopted.

## Evidence

The existing [vector experiment](experiments/cic-core-slice/) checks a
handwritten Rocq counterpart and a separate handwritten C++ counterpart. The
[App Store experiment](experiments/app-store-viewmodel/) generates Rocq and
C++ from a shared finite model, then compares their observations. Neither is a
general LUCA frontend or a compiler-correctness proof. The App Store model
also assumes callbacks are serialized: after a retry, a stale success event
from the previous download is indistinguishable from the current one.

A later **temporary, unretained** parser and Rocq emitter processed an earlier
snapshot of the EBNF vector example, before arithmetic was added, plus the
following additional declarations:

```luca
function apply(f: Bool -> Bool, b: Bool) -> Bool = f(b);
function local(b: Bool) -> Bool = let x: Bool = b in x;
function use_underscore(_: Bool) -> Bool = _;
test lambda_works = apply(function (b: Bool) => b, BTrue);
test let_works = local(BTrue);
test underscore_works = use_underscore(BTrue);
```

The probe produced syntax trees, resolved the names needed by these examples,
generated hygienic Rocq names, and emitted Rocq. With Rocq 9.3.1, 13
declarations were accepted; `rocq check` accepted the compiled artifact and
`Print Assumptions` reported the `flip_nil` theorem closed under the global
context. Five example results were separately shown equal to `BTrue` **in
Rocq**. Invalid proof, type and structural-recursion mutations were rejected;
an unbound name was rejected during name resolution.

The probe reused the older experimental tokenizer after replacing the
`function` keyword with `fn` in its input. It covered only this narrow input,
not the whole current grammar, and required inductive arities to be explicit
in the syntax. It did not preserve a separately checked IR, retrieve Rocq's
elaborated universe information, emit C++, or verify either translation. The
probe itself was not saved; the standalone Rocq examples below preserve the
specific observations.

The current arithmetic proposal adds type-directed selection between `Nat` and
`Int` operations. The probe did not implement that selection; its requirements
and Rocq mappings are recorded in [CIC arithmetic](0007-cic-arithmetic.md). The
earlier vector snapshot defined its own `Nat`; the current proposal uses the
designated prelude `Nat` for arithmetic.

## Inductive families and matches

In `Vec(A: Type) : (n: Nat) -> Type`, `A` is a uniform parameter and `n` is an
index. The family is applied to both arguments as `Vec(A, n)`; its constructors
have their own fields. Constructors choose indices in their result types. A
pattern binds constructor fields, not uniform parameters. The compiler must
retain this distinction when generating Rocq patterns: LUCA's `Nil` and
`Cons(m, b, tail)` become patterns such as `Nil _` and `Cons _ m b tail`,
where `_` stands for the family parameter.

For `match xs as ys in Vec(k) return ...`, `ys` and `k` are bound only in the
return expression. Branch fields have their own scopes. The compiler must
resolve names without capture and construct a motive with the correct
scrutinee and index binders. Omitting the `in` clause can make an otherwise
natural indexed match ill-typed, even though its syntax parses:

```rocq
Inductive N : Type := Z : N | S : N -> N.
Polymorphic Inductive Vec (A : Type) : N -> Type :=
| Nil : Vec A Z
| Cons : forall n, A -> Vec A n -> Vec A (S n).

Definition copy (n : N) (xs : Vec bool n) : Vec bool n :=
  match xs as ys in Vec _ k return Vec bool k with
  | Nil _ => @Nil bool
  | Cons _ m b tail => @Cons bool m b tail
  end.

Fail Definition copy_without_index (n : N) (xs : Vec bool n) : Vec bool n :=
  match xs as ys return Vec bool n with
  | Nil _ => @Nil bool
  | Cons _ m b tail => @Cons bool m b tail
  end.
```

This says the particular match needs the index in its motive; it does not say
every indexed match requires a written `in` clause. Rocq's typing and
elimination rules remain authoritative.

## Hidden inductive arities and universes

The EBNF accepts an expression as an inductive signature. An expression can
name a definition that reduces to a product, so counting written arrows does
not always reveal the indices. The following Rocq analogue is accepted:

```rocq
Set Universe Polymorphism.
Inductive N : Type := Z : N.
Polymorphic Definition Kind : Type := N -> Type.
Polymorphic Inductive Indexed : Kind := C : Indexed Z.
Set Printing Universes.
Print Kind.
```

Rocq 9.3.1 prints distinct universe levels with a constraint between them.
LUCA can initially require explicit index products ending in `Type` or `Prop`,
or support aliases by reducing signatures with the appropriate conversion
rules. The EBNF alone does not currently impose the former restriction.
Whatever choice is made, the checked representation must retain consistent
universe information; `Type : Type` at the same level is not valid.

## Theorems and names require LUCA checks

Rocq accepts a theorem whose declared type is computational data:

```rocq
Theorem computation : bool.
Proof. exact true. Qed.
Print computation.
```

Consequently, checking a generated Rocq declaration is insufficient to
enforce LUCA's proposed `theorem` rule. For example, the surface declaration
`theorem t() : Bool = BTrue;` parses, and a corresponding Rocq definition is
accepted, but LUCA should reject it because `Bool` is not a proposition.
The compiler must check that the theorem's stated result has sort `Prop`.
Conversely, a `test` must have the designated prelude `Bool` type and passes
at runtime when its emitted C++ result is `BTrue`.

The Luca identifier `_` is an ordinary name, whereas Rocq uses `_` as a
placeholder. Other valid LUCA names can collide with Rocq keywords. Resolved
names should therefore use identities in the IR and fresh target spellings,
not direct textual substitution. This Rocq probe illustrates the issue:

```rocq
Fail Definition bad_underscore (_ : nat) : nat := _.
Definition safe_underscore (luca_local : nat) : nat := luca_local.
```

## Verification boundary

Rocq must check types, conversion, positivity, elimination, universe
constraints and structural recursion. A proof can still depend on an axiom;
successful compilation alone is not an assumption audit. `Print Assumptions`
is useful for the controlled experiments, but is not itself a general LUCA
auditing interface.

Rocq checks the generated Rocq term. Connecting that result to the candidate
IR requires a faithful translation or a validator. Connecting it to emitted
C++ additionally requires a representation and compiler-correctness argument,
including proof erasure, observable indices, runtime behavior and resource
assumptions. Runtime tests and finite differential comparisons provide useful
evidence, but do not establish those general correspondences. See the
[compiler correctness discussion](0004-cic-language-design.md#the-compilers-correctness-obligation).

## Reproducing the Rocq probes

Each `rocq` code block in this file is a separate source file. With Rocq 9.3.1,
save a block as `probe.v` and run `rocq compile probe.v`. Declarations prefixed
with `Fail` are expected to be rejected; compilation fails if Rocq accepts
them. These small probes do not reproduce the unretained translator.

For the structural recursion experiments and recommendation, see
[Structural recursion and `decreases`](0006-cic-structural-recursion.md).
