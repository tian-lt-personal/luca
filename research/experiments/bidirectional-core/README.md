# Bidirectional elaboration experiment

See [the core-IR report](../../0011-core-ir-rocq-cpp.md). This research-only
prototype reads the production parser's AST, resolves names, and uses scoped
bidirectional checking to produce a candidate core and Rocq source. It is not
a production type checker or a verification gate.

- [example.luca](example.luca) has indexed vectors, recursive proofs, omitted
  motives, lambdas, `let`, and overloaded `Nat`/`Int` arithmetic.
- [candidate-excerpt.json](candidate-excerpt.json) retains selected elaborated
  declarations, inferred types and source byte ranges. Universe levels remain
  unresolved.
- [Generated.v](Generated.v) is the Rocq output from that example. Generated
  global IDs can be looked up in the excerpt's `globals` map.
- [elaborate.py](elaborate.py) contains the checker; [verify.py](verify.py)
  compares its output and failure cases with Rocq and an independent oracle.

The sample defines `N` and `Bit` locally; `Bit` stands in for the test
boolean. `Nat` and `Int` map to Rocq's `nat` and `Z`.

Run from the repository root:

```sh
CXX=g++ research/experiments/bidirectional-core/run.sh
CXX=clang++ research/experiments/bidirectional-core/run.sh
```

The script builds the actual parser, checks the retained outputs, runs Rocq
and its kernel rechecker, evaluates 127 vectors and 587 arithmetic proof cases,
and exercises negative controls. It uses temporary output directories.

To inspect the full candidate and type table:

```sh
cmake -S src -B /tmp/luca-bidirectional-build -DBUILD_TESTING=OFF
cmake --build /tmp/luca-bidirectional-build --parallel
c++ -std=c++23 -I src research/experiments/bidirectional-core/parse.cpp \
  /tmp/luca-bidirectional-build/luca/libluca.a -o /tmp/luca-bidirectional-parse
python3 research/experiments/bidirectional-core/elaborate.py /tmp/luca-bidirectional-parse \
  research/experiments/bidirectional-core/example.luca /tmp/luca-bidirectional-output
(cd /tmp/luca-bidirectional-output && rocq compile -q Generated.v && rocq check -silent Generated)
```

The numeric constraint solver only chooses `Nat` or `Int`; it is not general
unification. Match inference handles a limited abstraction of local indices
and scrutinees. Conversion handles the constructs used by the example and is
incomplete. The checker does not solve universes or check recursion guards or
positivity; Rocq checks those properties of the generated file. Local
`unsupported` means the prototype cannot establish a result, not that the
source is invalid. Successful local checking is provisional. This experiment
has no C++ backend; the earlier [core experiment](../core-ir/) exercises one.
