# CIC arithmetic proposal

Research date: 2026-12-20. This extends the prototype
[EBNF](../src/luca.ebnf); it is not implemented in the current compiler.

## Types and syntax

The prelude provides unbounded `Nat` and signed `Int`. The compiler identifies
them by their prelude symbols, not just their spelling. `Nat`, `Zero` and
`Succ` correspond to Rocq's `nat`, `O` and `S`; `Int` corresponds to `Z`.

Decimal literals are nonnegative values whose type is resolved as `Nat` or
`Int`. A leading zero does not change their base. Prefix `-` is an operator,
not part of a literal. Both the literals' types and the operators below must
be uniquely determined from the expression and its context; ambiguous cases
are rejected. There is no implicit conversion between `Nat` and `Int`.

Binary arithmetic takes two operands of the same numeric type and returns
that type. Unary `+` accepts either type and is the identity; unary `-`
requires `Int`. A type-directed elaboration step must select the primitive
before emitting Rocq; this selection is additional work beyond the earlier
syntax-to-Rocq probe and has not been implemented.

Application binds most tightly, then unary `+` and `-`, multiplication,
division and remainder, addition and subtraction, and finally `->`. Binary
arithmetic associates left, unary operators associate right, and `->`
associates right. For example, `2 + 3 * 4` means `2 + (3 * 4)` and `a / b / c`
means `(a / b) / c`. The EBNF describes a flat operator sequence; the
precedence table determines its grouping for a Pratt parser. As in C-style
lexing, `//` and `/*` start comments; they are not pairs of arithmetic
operators.

## Rocq mapping and edge cases

Once operand types are known, each operator maps to an explicit standard-library
function; it need not rely on Rocq's notation scopes or operator overloading.

| LUCA | `Nat` | `Int` |
| --- | --- | --- |
| `+x` | identity | identity |
| `-x` | rejected | `Z.opp` |
| `x + y` | `Nat.add` | `Z.add` |
| `x - y` | `Nat.sub` | `Z.sub` |
| `x * y` | `Nat.mul` | `Z.mul` |
| `x / y` | `Nat.div` | `Z.quot` |
| `x % y` | `Nat.modulo` | `Z.rem` |

The operations are total, matching those Rocq functions:

- Natural subtraction saturates at zero: `2 - 3` is `0` as a `Nat`.
- Signed division truncates toward zero. The remainder has the sign of the
  dividend when nonzero: `-7 / 3` is `-2`, and `-7 % 3` is `-1` as `Int`.
- For both types, `x / 0` is `0` and `x % 0` is `x`.

The zero-divisor rules are a deliberate consequence of the proposed total
semantics; they differ from native C++ division. `Z.quot` and `Z.rem` are
chosen rather than `Z.div` and `Z.modulo`: on `-7` and `3`, the latter return
`-3` and `2`, respectively.

An emitter can annotate literals explicitly, such as `2%nat` or `2%Z`, and
call the selected primitive with explicit arguments. For example, a resolved
`Nat` expression `x + 1` maps to `Nat.add x 1%nat`; the corresponding `Int`
expression maps to `Z.add x 1%Z`. The compiler must still resolve the types
and faithfully translate the checked program.

## Rocq evidence

The following independent Rocq 9.3.1 checks match the proposed mappings,
including negative operands and zero divisors:

```rocq
From Stdlib Require Import ZArith Arith.

Example int_precedence : @eq Z (Z.add 2%Z (Z.mul 3%Z 4%Z)) 14%Z :=
  @eq_refl Z 14%Z.
Example int_quotient : @eq Z (Z.quot (Z.opp 7%Z) 3%Z) (Z.opp 2%Z) :=
  @eq_refl Z (Z.opp 2%Z).
Example int_remainder : @eq Z (Z.rem (Z.opp 7%Z) 3%Z) (Z.opp 1%Z) :=
  @eq_refl Z (Z.opp 1%Z).
Example int_zero_divisor : @eq Z (Z.quot (Z.opp 7%Z) 0%Z) 0%Z :=
  @eq_refl Z 0%Z.
Example int_zero_remainder : @eq Z (Z.rem (Z.opp 7%Z) 0%Z) (Z.opp 7%Z) :=
  @eq_refl Z (Z.opp 7%Z).
Example nat_subtraction : @eq nat (Nat.sub 2%nat 3%nat) 0%nat :=
  @eq_refl nat 0%nat.
Example nat_zero_divisor : @eq nat (Nat.div 7%nat 0%nat) 0%nat :=
  @eq_refl nat 0%nat.
Example nat_zero_remainder : @eq nat (Nat.modulo 7%nat 0%nat) 7%nat :=
  @eq_refl nat 7%nat.
```

Save the block as `arith.v`, run `rocq compile arith.v`, then run
`rocq check -silent arith`. These are Rocq terms written for the experiment,
not output from a LUCA compiler.

A separate temporary Pratt probe parsed the three arithmetic theorems in the
EBNF example, used their explicit `Eq` type arguments to select the `Nat` or
`Int` primitives, and emitted Rocq accepted by `rocq check`. Changing the
expected result of `2 + 3 * 4` to `20` made Rocq reject the proof. The probe
was not retained and did not implement general type inference or C++ emission.

## C++ boundary

LUCA is responsible for preserving these results in generated C++. Unbounded
source values cannot in general be represented by a fixed-width C++ integer.
Natural subtraction cannot be implemented as unchecked unsigned wraparound;
native division and remainder cannot be used with a zero divisor; signed
overflow must also be avoided. A backend needs an appropriate representation
or justified bounds and must implement the zero-divisor behavior explicitly.
Resource exhaustion and allocation failure require the same stated boundary as
other generated code. No arithmetic backend or correspondence proof exists yet.
