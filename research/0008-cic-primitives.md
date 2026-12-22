# Primitive types and literals: surface syntax and Rocq

This is a proposal. The [current EBNF](../src/luca.ebnf) remains unchanged;
a separate [research draft](experiments/cic-primitives/syntax-proposal.ebnf)
illustrates the proposed syntax. The existing lexer and parser do not implement
the added primitive keywords, Boolean patterns, or string literals. In
particular, `int`, `bool`, `string`, `true`, and `false` currently lex as
identifiers, and a quote is an error. Reserving those words will reject
programs that currently use them as names. Longer identifiers such as
`integer` and `true_value` remain names.

## Proposed syntax and meaning

```luca
function answer() -> int = -42;
function invert(b: bool) -> bool =
  match b return bool { true => false; false => true; };
function greeting() -> string = 'hello';
theorem same_text() : Eq(string, 'A\0B', 'A\u{0}B') = refl(string, 'A\0B');
test literal_true = true;
```

- `int` denotes the same unbounded signed type as the existing prelude `Int`;
  `bool` denotes the existing `Bool`; `true` and `false` denote its existing
  `BTrue` and `BFalse` constructors. These must resolve to the same symbols,
  not merely two types that happen to look alike. The keywords identify those
  prelude symbols even if the eventual name-resolution rules allow an ordinary
  `Int` or `Bool` identifier to be shadowed. `Nat` and `Int` remain distinct,
  with the arithmetic in [0007-cic-arithmetic.md](0007-cic-arithmetic.md).
- Decimal literals continue to require a uniquely determined `Nat` or `Int`
  from context. A literal is not automatically an `int`; `-42` is unary minus
  applied to the unsigned spelling `42`. There are no implicit conversions.
- The proposed `string` is a sequence of bytes. A single-quoted literal
  contains Unicode scalars, decoded from the listed escapes and encoded as
  UTF-8 without normalization. `''` and `'x'` are strings, not characters;
  `//` inside a literal is text. `\0` represents a byte zero. Raw ASCII
  controls, including CR and LF, malformed UTF-8, bad escapes, surrogates,
  and values above U+10FFFF are rejected. Exact accepted escapes and the maximum
  number of hexadecimal digits are specified in the EBNF. Literal values are
  valid UTF-8; the proposed byte-sequence type itself does not guarantee that
  every value produced by later operations or foreign code is valid UTF-8.
- Boolean patterns are part of the proposal because `true` and `false` become
  reserved words and the old branch rule only accepted identifiers. Existing
  `BTrue` and `BFalse` patterns remain available. When `BTrue` resolves to
  the prelude constructor, branches written with `true` and `BTrue` denote the
  same constructor; later pattern checking must detect that duplication and
  check exhaustiveness.

These choices are a minimal way to fit the existing design. In particular,
byte strings mean that a length or index operation defined in terms of bytes
would count `'é'` as two, not one. If LUCA instead wants a string to denote a
sequence of Unicode scalars, that should be decided before implementation: it
requires a different Rocq model or a well-formed UTF-8 invariant, scalar-aware
operations in C++, and a decision about foreign inputs. Neither choice implies
Unicode normalization unless it is explicitly specified.

## Surface AST

Types and terms are both expressions in this dependently typed grammar. Keep
that property rather than introducing the separate type grammar used by the
older `main` branch. In addition to the existing `sort_expr` for `Type` and
`Prop`, the surface AST can add:

```cpp
enum class prim_type { integer, boolean, string };
struct prim_type_expr { prim_type type; };
struct bool_expr { bool value; };
struct string_expr {};
```

Add those alternatives to `ast::expr`; its existing range covers each token.
`prim_type_expr` is a type expression, not a sort: `int : Type`, while `Type`
is itself a universe expression. Keep the unbounded decimal spelling available
through `integer_expr`'s source range and retain the existing `unary_expr`;
the parser must not impose `main`'s 32-bit integer limit on this branch.

The `string_expr` range can identify the complete original token, including
quotes and escapes, just as the `integer_expr` range identifies its spelling.
The program owns the source, so neither node needs a separate text copy.
Validate the lexical form during lexing and convert the spelling to bytes
during elaboration. Thus `'A\0B'` and `'A\u{0}B'` remain distinguishable in
the surface AST but elaborate to the same value. The range preserves the
original spelling for later use.

A match branch currently stores an `identifier ctor` and parameters, which
cannot represent reserved Boolean tokens without treating keywords as names.
A pattern variant could instead hold:

```cpp
struct ctor_pattern {
  identifier ctor;
  std::vector<identifier> parameters;
  source_range loc;
};
struct bool_pattern { bool value; source_range loc; };
using pattern = std::variant<ctor_pattern, bool_pattern>;
```

`match_branch` would hold the pattern, body and branch range. The pattern range
covers the whole pattern, while constructor and parameter names retain their own
ranges. Literal patterns other than the two Booleans are not proposed here.

## Rocq and C++ boundary

After parsing, name resolution and elaboration should resolve built-in types,
Boolean literals and patterns to their canonical identities; resolve each
integer literal and operator to `Nat` or `Int`; and decode string literals.
Emit Rocq from the same resolved candidate IR used for the program and proofs,
require Rocq elaboration and kernel checking, and retain or validate the
result before treating that IR as checked. C++ must be emitted from the same
checked program with corresponding operations; Rocq accepting its side alone
does not prove the C++ translation correct.

| Source | Candidate Rocq representation | Native requirement |
| --- | --- | --- |
| `int`, `Int` | The same `Z` identity. Context selects `Z` or `nat` for decimal literals. | Preserve unbounded values and the specified total division, remainder and subtraction; native fixed-width integers alone do not suffice. |
| `bool`, `Bool`, `true`/`false` | One Boolean inductive and its actual constructors. Rocq `bool`, `true`, and `false` are one option. | Use the same truth values and match behavior, for example C++ `bool`. |
| `string`, quoted literals | `Stdlib.String.string`, whose elements are 8-bit `ascii` values. Construct the UTF-8 bytes explicitly, including zero bytes. | Preserve byte lengths and contents, including embedded NUL. Do not use a NUL-terminated constructor for arbitrary values. |

The string entry above uses the inductive library type; the broader
[comparison](0009-rocq-stdlib-primitives.md) also covers Rocq's distinct primitive
string type and its limits and assumptions.

The earlier Rocq experiment defines its own `Bool`, so it is not definitionally
Rocq's `bool`. If the implementation chooses Rocq `bool`, both surface
spellings and both sets of Boolean constructors must lower to it consistently.
In particular, generate the actual Rocq constructors in patterns: a Rocq
`Definition` that aliases `false` is not itself a constructor pattern and may
be interpreted as a binder. A `bool` is data in `Type`, not a proposition or a
proof of `true = false`.

For strings, explicit byte constructors avoid depending on the Rocq parser's
quoting rules or C++ source encoding. Generated C++ must also avoid accidental
C++ hexadecimal-escape concatenation and preserve lengths. Proofs involving
string equality, length, or other operations are meaningful only when the Rocq
and native operations have the same specified byte semantics. Foreign code and
runtime behavior remain part of the trusted boundary.

## Evidence and next work

Run the focused [Rocq and C++ probe](experiments/cic-primitives/run.sh):

```sh
research/experiments/cic-primitives/run.sh
```

With Rocq 9.3.1, the kernel rechecked Boolean and `Z` examples, UTF-8 bytes,
embedded NUL, and expected negative cases. `Print Assumptions` reported the
selected Boolean, integer, and string proofs closed under the global context.
In particular, Rocq's `String.length` of `"é"` is two and composed and
decomposed spellings compare unequal. The C++ probe confirms the same byte
lengths and demonstrates that construction through
a NUL-terminated pointer truncates `A\0B`. These are handwritten probes, not
output from LUCA's parser, elaborator, Rocq emitter, or C++ backend.

Implementation should proceed from the EBNF to lexer tokens and failures, the
surface AST and parser, then elaboration and target mappings. Tests should cover
keyword boundaries, all escapes, empty strings, comments inside strings,
invalid UTF-8 and escapes, unterminated strings, Boolean patterns and duplicate
aliases, literal source ranges and lifetimes, unbounded `Nat`/`Int` context,
and positive and negative Rocq proofs over the emitted program. Follow the
existing `Operation_WithCondition_ShouldResultSucc` / `Fail` test naming
pattern.

For a broader comparison of Rocq's inductive types, machine primitives, and
the assumptions reported for their libraries, see
[Leveraging Rocq primitives](0009-rocq-stdlib-primitives.md).
