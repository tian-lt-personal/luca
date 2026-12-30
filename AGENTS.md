Rules:
- Files under research/ are not important; do not spend effort maintaining old content there.
- Name new research notes `NNNN-topic.md`, using the next number after the
  highest existing note number so that higher numbers indicate newer notes.
- In production code, use comments sparingly. Write the shortest comment conveying the most important information if and only if the code cannot convey it.
- For local changes, run tests with GCC only; there is no need to run both GCC and Clang.
- Do not add end-to-end or integration tests for the CLI.
- Avoid default arguments for function parameters.
- Avoid top-level `const` on local variables; keep `constexpr` and
  const-qualified references and pointees where appropriate.
- Use `std::flat_set` and `std::flat_map` instead of `std::unordered_set` and `std::unordered_map`.
- Prefer braces for explicit construction. Use parentheses for constructors of
  types with ambiguous initializer-list overloads, such as `std::string` and
  `std::vector`; keep braces for intended initializer lists and preserve `=`
  initialization style.
- Name GoogleTest cases `Operation_WithCondition_ShouldOutcomeSucc` or
  `Operation_WithCondition_ShouldOutcomeFail`, following lexer and parser tests.
- Keep implementation details out of README. Record necessary implementation
  notes for AI sessions in files indexed below.

Implementation notes:

- [Rocq emission](.agents/rocq-emission.md): read when changing the Rocq emitter
  or its tests.
