# LUCA language reference

LUCA parses a small typed expression language into a surface AST. The library also provides name resolution and type checking; C++ code generation is not implemented yet.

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

Identifiers start with a letter or underscore and may contain letters, digits, and underscores. `//` begins a line comment. Integer literals range from 0 to 2147483647; unary minus is a separate operator, with `-2147483648` accepted as the minimum integer value.

The AST retains binding and variable names, optional `let` annotations, parentheses, unary operators, and half-open byte ranges for every expression. Keep the returned AST context alive while accessing the term.

## Types

- Lambda parameters require a type annotation. Supported types are `int`, `bool`, and function types.
- A `let` annotation is optional; when present, the bound value must match it.
- Names use lexical scope and may be shadowed. `let` bindings are nonrecursive and monomorphic: the binding is available in the body but not in its own value.
- Application requires a function and an argument of its parameter type. Arithmetic, unary minus, and ordering require integers. Equality and inequality accept matching integers or matching booleans, but not functions.
- An `if` condition must be boolean, and its branches must have the same type.
- Parsing alone does not check names or types.

```luca
let square = \x : int . x * x in
square 7
```

## Semantic analysis API

Include `sema.hpp` and call `elaborate(term)` while the AST context is alive. The returned `program` owns a `sema::type_arena` named `types`, the expression's `sema::type_id`, and an `ir::root` containing the typed expression tree and its arena. Use `result.types.get(id)` to inspect the read-only `sema::type` variant (`sema::type_int`, `sema::type_bool`, or `sema::type_arrow` with `from` and `to` IDs). Structurally equal types share an ID within that arena; type parentheses do not affect identity. IDs are meaningful only within their owning arena. The result and its IDs remain usable after the AST is destroyed and after the result is moved. References returned by `get` can be invalidated by additions to the corresponding arena.

`ir::group_currying` groups consecutive lambdas and applications into `abst_chain` and `appl_chain` nodes, preserving the original curried behavior and type. Partial applications remain valid, and applications still occur one argument at a time; grouping alone does not authorize a single C++ call. A backend can choose an uncurried representation when it can preserve that behavior, including any intermediate computation. `ir::free_bindings` finds lexical captures, including through grouped nodes and regions. Both functions operate on expression occurrences, so sharing an expression ID does not imply shared evaluation.

Include `dump.hpp` to print an AST with `dump(term)` or typed IR with `dump(result.root, result.types)`.

`compile` throws `sema_err` on the first semantic error; its `diag` can be passed to `render` with the original source. The CLI runs semantic analysis for `--ir-dump` and reports semantic errors.

## Diagnostics

The parser and semantic analyzer report one error at a time with a source location. Error codes begin with `A` for lexing, `B` for parsing, and `C` for semantic analysis.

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
| C001 | Unbound name |
| C002 | Type mismatch |
| C003 | Application of a non-function |
| C004 | Function equality |
