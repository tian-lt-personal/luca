# Minimal CIC slice experiment

This is research, not a LUCA compiler. The [language proposal](../../0004-cic-language-design.md)
explains the syntax, checking and C++ correctness obligations.

The files have deliberately separate roles:

- [example.luca](example.luca) is a proposed LUCA source example, including
  an indexed, polymorphic vector, a recursive function, proof terms, and a test.
- [recognize.py](recognize.py) recognizes the proposed grammar. It does not
  build an AST, resolve names, elaborate universes, check types or generate code.
- [reference.v](reference.v) is a handwritten Rocq counterpart, not output
  from the example. It includes direct proof terms for the vector equations
  and double-flip theorem, plus a proof that the sample test evaluates to true.
  Rocq checks those four results without assumptions. It also requires Rocq
  to reject six invalid declarations: an incorrect vector length, a false
  equality proof, unguarded recursion, a nonpositive inductive, forbidden
  elimination of a multi-constructor `Prop` into `Bool`, and `Type@{u} : Type@{u}`.
- [runtime.cpp](runtime.cpp) is a handwritten C++ counterpart, not compiler
  output. It checks length, each expected negated element, and double flipping
  for all 8,191 Boolean vectors of lengths zero through 12.
- [assumption.v](assumption.v) shows that a successfully compiled definition
  can depend indirectly on an axiom, which `Print Assumptions` reports.

On Linux, with Python 3, Rocq, and a C++23 compiler on `PATH`:

```sh
CXX=clang++ ./run.sh
CXX=g++ ./run.sh
```

The script runs in a temporary directory. It checks one malformed grammar
example, compiles and independently rechecks the Rocq artifact, and compares
the four assumption reports for this controlled input. It then mutates the
handwritten Rocq `flip` definition and expects Rocq to reject its proof,
confirms that the indirect assumption is reported, and runs the C++ tests.
Finally it compiles the C++ with `LUCA_BROKEN_CPP`, which makes `flip` return
its input, and expects the tests to fail. The Rocq proof is unaffected by
that C++-only mutation.

Tested with Rocq 9.3.1, Python 3.15.0, Clang 23.1.6, and GCC 16.2.1. Both
compiler runs passed the positive and negative checks. `rocq check` rechecks
the compiled reference, and the fixed exact-output assumption check is only a
test for this controlled file and version; neither is a general LUCA auditing
gate.

The LUCA example has not been typechecked or translated. The Rocq and C++
files were written independently, so their agreement on these tests is useful
evidence for the proposed slice but does not prove they represent the same
program. In particular, the experiment does not verify an erasure pass,
compiler, C++ semantics, or correctness for inputs beyond the finite test set.

The follow-up [App Store view-model experiment](../app-store-viewmodel/) uses a
shared finite model to generate LUCA-shaped source, Rocq and C++ examples.
