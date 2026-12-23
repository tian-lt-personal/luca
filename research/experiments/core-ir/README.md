# Core-IR experiment

See [the design and findings](../../0011-core-ir-rocq-cpp.md). This is a
research prototype, not a production compiler or verification gate.

[generated.cpp](generated.cpp) is the generated output for
[vector.luca](vector.luca). Its comments identify the source functions and
constructor tags; for example, `g10` is `flip`. It contains functions and
tests, not a standalone `main`; `verify.py` supplies the executable harness.

From the repository root, run `CXX=g++ research/experiments/core-ir/run.sh` or
set `CXX=clang++`. The script builds the real parser, compiles Rocq output,
rechecks it, compares 127 vectors across Rocq, C++ and an independent oracle,
checks the retained C++ against freshly generated output, and runs negative
controls. Temporary outputs are removed on exit.

To retain the resolved candidate and its two generated targets:

```sh
cmake -S src -B /tmp/luca-core-ir-build -DBUILD_TESTING=OFF
cmake --build /tmp/luca-core-ir-build --parallel
c++ -std=c++23 -I src research/experiments/core-ir/parse.cpp \
  /tmp/luca-core-ir-build/luca/libluca.a -o /tmp/luca-core-ir-parse
python3 research/experiments/core-ir/compile.py /tmp/luca-core-ir-parse \
  research/experiments/core-ir/vector.luca /tmp/luca-core-ir-output
(cd /tmp/luca-core-ir-output && rocq compile -q Generated.v && rocq check -silent Generated)
```

`candidate.json` is a resolved candidate, **not** a checked or complete core;
`Generated.v` and `generated.cpp` are both emitted before any Rocq check.
The experimental C++ backend accepts only the sample's inductive layout and a
restricted set of terms. `verify.py` supplies the observation and invalid-input
harness; `semantics.v` is a separate handwritten Rocq probe.
