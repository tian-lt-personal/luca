# LUCA language reference

LUCA parses a small typed expression language into a surface AST. Name resolution, type checking, and C++ code generation are not implemented yet.

## Syntax

```ebnf
program       ::= term
term          ::= let-term | if-term | lambda | binary
let-term      ::= "let" id [":" type] "=" term "in" term
if-term       ::= "if" term "then" term "else" term
lambda        ::= "\\" id ":" type "." term
binary        ::= unary { operator unary }
unary         ::= "-" unary | application
application   ::= atom { atom }
atom          ::= id | integer | "true" | "false" | "(" term ")" | let-term | if-term | lambda
operator      ::= "+" | "-" | "*" | "/" | "=" | "!=" | ">" | "<"
type          ::= "int" | "bool" | "(" type ")" | type "->" type
```

Application and binary operators associate to the left. Function types associate to the right. Precedence, from tightest to loosest, is application, unary minus, `*` and `/`, `+` and `-`, then comparisons.

Identifiers start with a letter or underscore and may contain letters, digits, and underscores. `//` begins a line comment. Integer literals range from 0 to 2147483647; unary minus is a separate operator.

The AST retains binding and variable names, optional `let` annotations, parentheses, and unary operators. Keep the returned AST context alive while accessing the term.

## Types

- Lambda parameters require a type annotation. Supported types are `int`, `bool`, and function types.
- A `let` annotation is optional and is preserved when present.
- The parser does not check names or types.

```luca
let square = \x : int . x * x in
square 7
```

## Diagnostics

The parser reports one error at a time with a source location. Error codes begin with `A` for lexing and `B` for parsing.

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
