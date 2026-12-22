# Parsed finite-source experiment

See the [experimental report](../../0010-parsed-source-e2e.md) for findings,
limitations and next steps. These files are research artifacts, not a production
compiler or a general verification gate.

From the repository root, run:

```sh
CXX=g++ research/experiments/parsed-finite-slice/run.sh
CXX=clang++ research/experiments/parsed-finite-slice/run.sh
```

The script builds the actual parser in a temporary directory, translates
`install.luca` and `access.luca`, checks their Rocq proofs and assumptions,
compares all finite function observations with compiled C++ and an independent
oracle, and exercises deliberate failures. It also checks the handwritten
`dependent_probe.v`. The temporary outputs are removed on exit.

The authorization sample omits constructor results and executable match
motives. This finite experiment infers the latter from matching branch types;
its proof matches still require explicit motives. Production LUCA has no
elaborator yet.

To retain and inspect one generated program, run from the repository root:

```sh
cmake -S src -B /tmp/luca-research-build -DBUILD_TESTING=OFF
cmake --build /tmp/luca-research-build --parallel
c++ -std=c++23 -I src research/experiments/parsed-finite-slice/parse.cpp \
  /tmp/luca-research-build/luca/libluca.a -o /tmp/luca-research-parse
python3 research/experiments/parsed-finite-slice/compile.py \
  /tmp/luca-research-parse research/experiments/parsed-finite-slice/install.luca \
  /tmp/luca-research-output
(cd /tmp/luca-research-output && rocq compile -q Generated.v && rocq check -silent Generated)
(cd /tmp/luca-research-output && rocq compile -q Observe.v)
c++ -std=c++23 /tmp/luca-research-output/generated.cpp -o /tmp/luca-research-output/native
/tmp/luca-research-output/native
```

`Generated.v` and `generated.cpp` come from the same restricted candidate IR;
`Observe.v` evaluates each finite input in Rocq; `cases.json` describes their
source names and result encoding. `compile.py` emits files before Rocq checks
them: only the harness runs the checks and negative controls in the intended
order. Generated output is not evidence of a checked IR or a proven C++ backend.
