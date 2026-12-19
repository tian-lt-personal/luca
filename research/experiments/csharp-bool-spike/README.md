# C# Boolean pipeline spike

This is a feasibility experiment, not a LUCA prototype. A C# program builds a
tiny Boolean expression tree, emits a Rocq definition and C++ from it, checks a
handwritten Rocq theorem, then compiles and runs the C++ on both Boolean inputs.
The C++ checks both negation and the double-flip property; the Rocq theorem
proves only the latter, which alone would also hold for the identity function.
There is no LUCA parser, elaborator, dependent IR, proof-term translation, or
general assurance that either emitter preserves meaning.

Requirements: .NET 10 SDK, Rocq, and a C++23 compiler on Linux. The experiment
uses `rocq compile -native-compiler no`. It was tested with SDK 10.0.405,
Rocq 9.3.0, Clang 23.1.6, and GCC 16.2.1. Rocq must be correctly configured in the
environment. Override executable paths with `LUCA_SPIKE_ROCQ` and
`LUCA_SPIKE_CXX` if necessary; each is one executable path, not a shell command.

From the repository root:

```sh
dotnet build research/experiments/csharp-bool-spike/BoolSpike.csproj
dotnet run --no-build --project research/experiments/csharp-bool-spike -- good
dotnet run --no-build --project research/experiments/csharp-bool-spike -- bad-proof
dotnet run --no-build --project research/experiments/csharp-bool-spike -- bad-ir
dotnet run --no-build --project research/experiments/csharp-bool-spike -- assumption
dotnet run --no-build --project research/experiments/csharp-bool-spike -- bad-cpp
```

`good` exits successfully. `bad-proof` and `bad-ir` fail Rocq proof checking;
the latter corrupts the shared definition used by both emitters. `assumption`
fails the assumptions check because the theorem indirectly depends on an
admitted lemma. `bad-cpp` deliberately corrupts only the C++ path: the proof
still checks, but the generated program fails, illustrating that checking Rocq
alone does not verify code generation.

Each run prints its fresh temporary artifact directory and leaves the generated
files there for inspection. The assumption check accepts only the exact output
`Closed under the global context` for this one generated theorem. It is a
fail-closed experiment for a fixed input, not an auditor suitable for arbitrary
Rocq files, proof scripts, or multiple theorems. No process sandbox, timeout,
artifact provenance, or production error handling is implemented.

[`vector_reference.v`](vector_reference.v) is a separate handwritten Rocq
reference for the next milestone. It defines a length-indexed Boolean vector,
flips its elements and proves that flipping twice returns the original vector.
It was checked with Rocq 9.3.0 and reported no assumptions. It is not generated
from C# and has no corresponding C++ implementation. To check it without
writing Rocq artifacts into the repository, copy it to a fresh temporary
directory and run `rocq compile -native-compiler no vector_reference.v` there.
