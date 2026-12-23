# Preserving source names

See [the research note](../../0011-core-ir-rocq-cpp.md). This experiment
reuses the production parser and the core-IR prototype.
It is research code, not a production compiler or a verification gate.

The retained outputs are:

- [generated.cpp](generated.cpp): the name-preserving C++ for [names.luca](names.luca).
- [Generated.v](Generated.v): the corresponding Rocq module and proof terms.
- [names.json](names.json): source identities and their target spellings.
- [snapshot-metadata.json](snapshot-metadata.json): the Rocq version, C++
  compiler and preprocessor environment used for this snapshot.

The C++ names `N`, `Bit`, and `Vec` are aliases for the same tagged research
value; the aliases do not provide static type or index safety. Generated code
contains functions and tests, but no standalone `main`.

From the repository root:

```sh
CXX=g++ research/experiments/core-ir-names/run.sh
CXX=clang++ research/experiments/core-ir-names/run.sh
```

The script builds the actual parser, compares both generators on the same
resolved candidate, checks both Rocq artifacts, runs 157 observations on both
backends against an oracle, and tests a compiler-injected macro. It compares
retained files byte-for-byte when the Rocq version and C++ macro environment
match the snapshot. Temporary outputs are removed on exit.

To regenerate files in a retained directory:

```sh
cmake -S src -B /tmp/luca-core-ir-build -DBUILD_TESTING=OFF
cmake --build /tmp/luca-core-ir-build --parallel
c++ -std=c++23 -I src research/experiments/core-ir/parse.cpp \
  /tmp/luca-core-ir-build/luca/libluca.a -o /tmp/luca-core-ir-parse
CXX=g++ python3 research/experiments/core-ir-names/compile.py /tmp/luca-core-ir-parse \
  research/experiments/core-ir-names/names.luca /tmp/luca-core-ir-names-output
(cd /tmp/luca-core-ir-names-output && rocq compile -q Generated.v && rocq check -silent Generated)
```

The prototype probes Rocq identifiers individually and discovers C++ macros
using GCC/Clang-style `-dM`; the target is C++23 with `-O2` and the headers in
the generated file. Other flags, headers, platforms, Rocq syntax extensions or
compilers require their own target environment and validation.
