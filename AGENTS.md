Rules:
- Files under research/ are not important; do not spend effort maintaining old content there.
- Name new research notes `NNNN-topic.md`, using the next number after the
  highest existing note number so that higher numbers indicate newer notes.
- In production code, use comments sparingly. Write the shortest comment conveying the most important information if and only if the code cannot convey it.
- For local changes, run tests with GCC only; there is no need to run both GCC and Clang.
- Use `std::flat_set` and `std::flat_map` instead of `std::unordered_set` and `std::unordered_map`.
- Name GoogleTest cases `Operation_WithCondition_ShouldOutcomeSucc` or
  `Operation_WithCondition_ShouldOutcomeFail`, following lexer and parser tests.
