# Current IR to Rocq and C++

This research prototype calls the production parser and `ir::lower`, and emits
both targets directly from the resulting `luca::ir::module`. It is not a
production compiler or verification gate. See [the findings](../../0012-current-ir-rocq-cpp.md).

[example.luca](example.luca) is the input. The retained [Rocq](Generated.v)
and [C++](generated.cpp) use source spellings where possible; [names.txt](names.txt)
maps each IR ID to its source, Rocq and C++ names. An assigned C++ name need not
appear in the output: theorem definitions and some type parameters are erased.
[environment.json](environment.json) records the target environment used for the
snapshot. The runner compares snapshots when this recorded environment matches.
[collisions/](collisions/) retains the generated outputs and name map for
[names.luca](names.luca).

Run from the repository root:

```sh
research/experiments/current-ir-backends/run.sh
```

The script needs GCC with C++23 support, CMake, Python 3, Rocq, and GMP's C++
headers and libraries (`gmpxx`). It builds in a temporary directory and removes
it on exit. Pass an output directory to retain generated sources, maps, test
harnesses and negative controls:

```sh
research/experiments/current-ir-backends/run.sh /tmp/luca-current-ir-output
```

To reuse a GCC build of the project, set `LUCA_BUILD_DIR` to its absolute path.
Given an existing emitter, translate a different input with:

```sh
python3 research/experiments/current-ir-backends/generate.py \
  /tmp/luca-current-ir-output/emit path/to/example.luca /tmp/luca-emitted
```

The generator probes Rocq's parser for source and fallback names and queries
GCC's preprocessor with the generated headers. Supply each additional target
compiler flag via `--cpp-flag=FLAG`, and compile the result with the same flags.
The experiment does not model arbitrary later header additions or other target
compilers. Some macros that collide with fixed runtime implementation tokens are
rejected rather than renamed.

The runner checks Rocq before building its native harness, but the emitter can
write C++ independently. The runtime uses dynamically tagged values and GMP
integers. It erases `Type`-valued uniform parameters and omits theorem
definitions, but retains runtime index arguments and constructor fields. It
does not enforce dependent indices or protect its native interface. Its
rejection checks are experiment guardrails, not a complete type checker.
