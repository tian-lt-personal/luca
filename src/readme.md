# LUCA language reference

LUCA currently implements a small typed expression language. Names are resolved to de Bruijn indices during parsing, and the resulting AST is evaluated directly.

## Syntax

```ebnf
program       ::= term
term          ::= let-term | if-term | lambda | binary
let-term      ::= "let" id [":" type] "=" term "in" term
if-term       ::= "if" term "then" term "else" term
lambda        ::= ("\\" | "lambda") id ":" type "." term
binary        ::= application { operator application }
application   ::= unary { unary }
unary         ::= "-" unary | atom
atom          ::= id | integer | "true" | "false" | "(" term ")"
operator      ::= "+" | "-" | "*" | "/" | "=" | "!=" | ">" | "<"
type          ::= "int" | "bool" | "(" type ")" | type "->" type
```

Application and binary operators associate to the left. Function types associate to the right. Precedence, from tightest to loosest, is application, unary minus, `*` and `/`, `+` and `-`, then comparisons.

Identifiers start with a letter or underscore and may contain digits, underscores, and hyphens. `//` begins a line comment. Integer literals are checked for range while parsing.

## Types and evaluation

- Lambda parameters require a type annotation. Supported types are `int`, `bool`, and function types.
- A `let` annotation is optional. When omitted, LUCA uses the type of the bound expression; there is no polymorphism.
- Arithmetic and comparison operators accept integer operands. Comparisons return `bool`.
- `if` requires a boolean condition and branches of the same type. Only the selected branch is evaluated.
- The top-level expression must have type `int` or `bool`.
- Addition, subtraction, multiplication, and division report overflow or division by zero at runtime.

```luca
let square = \x : int . x * x in
square 7
```

## Diagnostics

The compiler reports one error at a time with a source location. Error codes begin with `A` for lexing, `B` for parsing, and `C` for type checking.

| Code | Meaning |
| --- | --- |
| A001 | Unexpected character |
| A003 | Identifier cannot start with a digit |
| B001 | Unexpected token |
| B002 | Expected a type |
| B003 | Expected a name after a binding keyword |
| B005 | Expected a delimiter or punctuation |
| B006 | Unexpected end of input |
| B011 | Integer literal is out of range |
| C001 | Unbound identifier |
| C002 | Applied a value that is not a function |
| C003 | Function argument has the wrong type |
| C004 | `if` condition is not boolean |
| C005 | `if` branches have different types |
| C008 | Operator operand is not an integer |
| C009 | Top-level expression is a function |
| C015 | `let` value does not match its annotation |
