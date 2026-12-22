# Structural recursion and `decreases`

Research date: 2026-12-20. This note records a proposal and experiments with
Rocq 9.3.1; the parser for the current [LUCA grammar](../src/luca.ebnf) is not implemented.

## Recommendation

For the first prototype, require `decreases` on recursive functions and
theorems, and reject it on nonrecursive declarations. The annotation names a
parameter, not a numerical measure or an arbitrary expression. The IR records
that parameter's identity, and the Rocq emitter can write `{struct parameter}`.
Rocq must still check that recursive calls satisfy its structural guard.

This is a recommendation, not a rule enforced by the current EBNF: the
grammar makes `decreases` optional and cannot determine whether a declaration
is recursive. The earlier [language proposal](0004-cic-language-design.md) also
recommends the annotation for recursive declarations.

For example, `flip` recurses on the tail of its vector:

```luca
function flip(n: Nat, xs: Vec(Bool, n)) -> Vec(Bool, n) decreases xs =
  match xs as ys in Vec(k) return Vec(Bool, k) {
    Nil => Nil(Bool);
    Cons(m, b, tail) => Cons(Bool, m, negate(b), flip(m, tail));
  };
```

Its Rocq counterpart uses `Fixpoint ... {struct xs}`. The
[vector experiment](experiments/cic-core-slice/reference.v) checks this
function and a recursive theorem about it. The annotation tells Rocq which
argument to inspect; it does not prove termination or enable arbitrary
well-founded recursion.

## Alternatives

| Surface design | Benefit | Work left to the compiler |
| --- | --- | --- |
| Require `decreases` for recursion | The chosen structural argument and intent are explicit. | Resolve the named parameter, reject misuse, and let Rocq check the guard. |
| Infer it | Recursive functions need no annotation. | Detect recursion, choose or retrieve the structural argument, and record it in the IR. |
| Make it optional | Users can override inference where needed. | Support both paths and specify how inference and explicit choices affect proofs. |

Rocq can infer a structural argument when it is omitted; `decreases` is not a
requirement of CIC or Rocq. A compiler could also try candidate arguments and
ask Rocq to check the result. In either approach it must define a deterministic
choice and retain the selected argument in a Rocq-style fixpoint IR. A failed
inference does not mean that a function is mathematically nonterminating;
Rocq's structural checker does not recognize every terminating algorithm.

## The selected argument affects reduction

In Rocq 9.3.1, the following first function infers `b` as its structural
argument. In the second, both arguments are structurally smaller in the
recursive call, and Rocq infers `a`. The third uses the same cases but
explicitly selects `b`:

```rocq
Fixpoint infer_second (a b : nat) : nat :=
  match b with
  | O => a
  | S b' => infer_second a b'
  end.

Fixpoint infer_both (a b : nat) : nat :=
  match a with
  | O => O
  | S a' =>
      match b with
      | O => O
      | S b' => S (infer_both a' b')
      end
  end.

Fixpoint choose_second (a b : nat) {struct b} : nat :=
  match a with
  | O => O
  | S a' =>
      match b with
      | O => O
      | S b' => S (choose_second a' b')
      end
  end.

Definition inferred_first_reduces (b : nat) : infer_both O b = O := eq_refl.
Fail Definition explicit_second_reduces (b : nat) : choose_second O b = O := eq_refl.
Fail Fixpoint infinite (n : nat) : nat := infinite n.

Print infer_second.
Print infer_both.
Print choose_second.
```

`infer_both O b` reduces when `b` is unknown because its selected argument is
the known constructor `O`. `choose_second O b` does not unfold until its
selected argument `b` is known, so the analogous proof by `eq_refl` is
rejected. The two definitions use the same computational cases, but the choice
of structural argument affects definitional equality and which proof terms
typecheck. It is therefore part of the checked IR's semantics, not merely an
emitter hint.

The observations concern this Rocq version and these examples. A LUCA design
that relies on inference must specify its policy rather than assume future
Rocq versions will make the same choice.

## An unnecessary annotation also matters

Emitting a `Fixpoint` merely because `decreases` is present can change
reduction even if the body does not recurse:

```rocq
Fixpoint redundant (n : nat) {struct n} : nat := O.
Definition ordinary (n : nat) : nat := O.

Fail Definition redundant_eq (n : nat) : redundant n = O := eq_refl.
Definition ordinary_eq (n : nat) : ordinary n = O := eq_refl.
```

Rocq accepts `redundant` with a warning that it is not truly recursive, but
does not unfold it on an unknown `n`. The ordinary definition reduces. LUCA
can reject a redundant annotation, as recommended above, or explicitly define
it to lower to an ordinary definition. Either way, name resolution must detect
self-reference using binder identities rather than matching text.

## Reproducing the probes

Each `rocq` code block is a separate file. With Rocq 9.3.1, save a block as
`probe.v` and run `rocq compile probe.v`. `Fail` requires the following
declaration to be rejected. The nonrecursive `Fixpoint` emits the expected
warning.

For the broader syntax, IR and compiler-correctness findings, see
[CIC syntax, IR, and Rocq checking](0005-cic-syntax-ir-rocq.md).
