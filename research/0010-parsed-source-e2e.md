# Parsed-source end-to-end research

Research date: 2026-12-21; initial production baseline: commit `4782de7`.
The authorization sample and its adapter were updated on 2026-12-22 to use
the later parser's optional constructor types and match motives.

## Result

The next useful implementation step is a **small, explicit, pure end-to-end
slice**: parse LUCA source, resolve and type-check it, translate the same
candidate program and its proof terms to Rocq and C++, check the Rocq output,
and run the emitted program's tests. Do this before adding a native I/O
boundary. In parallel, retain the indexed-vector example as the acceptance
case for a second slice: finite enums alone do not exercise dependent types,
recursion, or proof erasure.

The [research prototype](experiments/parsed-finite-slice/) exercises the first
path using the **actual production parser**. Two LUCA source files define an
installer retry policy and an access-control policy. A restricted elaborator
builds one resolved, typed in-memory representation; separate emitters produce
Rocq terms and C++ from it. Rocq checks four source-supplied theorems, and
compiled C++ agrees with Rocq and a separately written oracle on all 55 finite
function/input combinations. Deliberate defects exercise the proof, test and
backend boundaries. This is stronger evidence than a handwritten counterpart,
but it is not a production compiler or a proof of compiler correctness.

A separate, handwritten [Rocq probe](experiments/parsed-finite-slice/dependent_probe.v)
checks index recovery, equality transport and match-motive inference; it is
not translated from LUCA. The original research did not change production source.

## Starting point and questions

The [README](../README.md) describes a lexer and surface AST parser; name
resolution, type checking, Rocq integration and C++ generation are absent.
The [earlier vector experiment](experiments/cic-core-slice/) uses handwritten
Rocq and C++; the [App Store experiment](experiments/app-store-viewmodel/)
generates both from a finite table, rather than compiling its LUCA source.
The latter also identifies a real missing case: after retrying a failed
download, an old completion cannot be distinguished from a current one.

This work asks:

1. Can a small implementation consume real parsed source and connect a
   nontrivial proof and executable behavior to the same function definitions?
2. What changes in the retry model are necessary to express stale-event
   handling, and what remains an assumption about an actual installer?
3. What must the next indexed and proof-erasing slice preserve?

## Experiment and observations

| Source case | Properties checked by Rocq | Exhaustive observations | Native tests |
| --- | --- | --- | --- |
| [Install retry](experiments/parsed-finite-slice/install.luca) | For **every** event in `RunningB`, installation occurs exactly on `FinishB`; `FinishA` leaves `RunningB` unchanged. | 25 transition inputs and 15 helper inputs; all agree with the independent table. | Two retry traces, including an old completion and a current completion. |
| [Authorization](experiments/parsed-finite-slice/access.luca) | For **every** role, delete permission equals `is_admin`; for **every** action, visitor permission equals `is_read`. | Nine role/action inputs and six helper inputs; all agree with the independent policy. | Member edit and admin delete. |

Both programs use the current `function` syntax, finite nullary inductives,
exhaustive matches, explicit equality propositions, and explicit proof terms.
The authorization sample omits constructor results and executable match
motives. The finite prototype infers an executable match's type from its
branches; it still requires explicit motives for proof matches.
The proof terms are compiled from the input, rather than being synthesized by
the harness. `Bool`, `BFalse`, and `BTrue` map to Rocq's `bool`, `false`, and
`true`. Every supported finite type is an enum in C++; values are converted to
constructor ordinals for the observations. The independently written oracle in
[verify.py](experiments/parsed-finite-slice/verify.py) checks the meanings of
those constructors, in addition to comparing Rocq and C++ observations.

The harness compiles the Rocq output and runs `rocq check`. For these controlled
files, `Print Assumptions` reports every emitted function, test definition and
theorem closed under the global context. Native tests are evaluated separately:
a `test` definition is **not** automatically a theorem that its result is true.

The negative controls were as important as the positive results:

- Changing a proof branch and, separately, changing the shared transition for
  `RunningB`/`FinishA` made Rocq reject the corresponding proof.
- Changing a named test to return false left the Rocq proofs accepted, but
  failed the native test. This separates proof checking from test success.
- A fault inserted **only** in the generated C++ transition left the Rocq
  artifacts byte-for-byte unchanged. The retry test failed and the comparison
  found the one changed finite observation.
- The adapter or elaborator rejected an unbound name, a type mismatch, missing
  and duplicate match branches, a theorem declared as data, arithmetic outside
  the slice, and unsupported global-name shadowing. A separate example using
  the C++ keyword `class` and LUCA's ordinary `_` name passed both targets.

The observation set covers every valid combination for the seven finite
functions in these two programs, not arbitrary LUCA programs or invalid native
enum bit patterns. The oracle, encoders, parser adapter and emitters can have
common mistakes. No claim about all C++ implementations follows from 55
observations or from kernel-checking the Rocq counterpart.

## What the retry and authorization examples imply

The retry source makes attempts `A` and `B` distinguishable in both the phase
and the completion event. The tested sequence is `Idle -> RunningA -> Failed
-> RunningB`; an old `FinishA` keeps `RunningB`, while `FinishB` reaches
`Installed`. This directly addresses the ambiguity in the earlier App Store
model, but only for two preassigned, non-reused tags. It has no failure of the
second attempt, arbitrary retries, persistence, threads, actual downloads, or
adapter.

A general model needs a request identity carried through **both** the start
command and each completion/failure event, plus a rule for a fresh identity on
retry. A useful inductive invariant is: a completion can change a running
operation only if its identity equals the active identity. Several identity
choices remain:

- A monotonic counter has a simple logical model, but a bounded C++ counter can
  wrap, and restoring a counter after restart may reuse an identity while old
  callbacks remain possible.
- An opaque identity supplied by an adapter avoids exposing representation to
  the core, but freshness, correct event correlation, and any collision risk
  become explicit adapter assumptions.
- Reuse is safe only under a stated lifecycle condition that excludes earlier
  events for that identity. That condition must be established by the adapter
  or reflected in an epoch/identity scheme; the pure transition proof alone
  cannot establish it.

For a real installer, define how identities survive restart, cancellation,
reordering, duplicate callbacks and command failure, then test a runtime
adapter against those contracts. Do not claim that a finite proof establishes
those properties of an external installer.

Likewise, the authorization case proves the returned decision for modeled
roles and actions. It neither authenticates the role nor forces an external
caller to consult `permitted` before deleting. An end-to-end authorization case
needs an enforcement boundary, a model of when roles may change, and a contract
connecting the checked decision to the actual protected operation. A dependent
permission token can make an internal call require evidence, but its creation,
erasure and native entry points still need a sound boundary. The earlier App
Store experiment already notes that a caller can construct a launch command
outside its permission-checked function.

## Indexed data and proof erasure

In the handwritten dependent probe, Rocq checks `length_is_index`: for every
well-typed `Vec A n`, its structural length equals `n`. It rejects a vector
whose stated index disagrees with its constructor. `index_is_observable`
also shows that a function can return the index. Thus a backend may represent
an index by a native vector's length **when the representation relation and
entry-point checks justify that choice**; it may not simply discard every
index as noncomputational. If the native interface accepts both `n` and a
vector, validate their relationship. If it derives `n` from the vector, make
that changed interface and its representable range explicit.

A vector length is a bounded native size; LUCA's proposed `Nat` is unbounded.
Correctness must state the representable inputs and normal-execution/resource
boundary, or use a suitable unbounded representation. A proof about Rocq `nat`
does not discharge native overflow, allocation, stack use, or validation of
foreign inputs.

The same probe confirms that Rocq permits equality elimination into `Type`
through `transport`, while rejecting an arbitrary two-constructor proposition
matched into `bool`. Therefore “all proofs disappear without consequences” is
not a sufficient lowering rule. A first backend can conservatively reject
computational proof matches and transports while allowing unused proof
parameters, then expand the accepted fragment only with a justified lowering
and representation relation. The probe establishes Rocq's behavior for these
examples; it does not implement or validate an erasure pass.

For one dependent match, Rocq 9.3.1 infers the motive when an expected type is
available, rejects it without that context, and accepts an explicit motive.
The current LUCA parser records whether a motive is present; a production
elaborator still needs to infer omitted motives and diagnose failures.

## Design choices for a production path

1. **Represent an explicit candidate program.** Resolve names to identities,
   retain source locations and declaration order, distinguish types, terms,
   propositions and proof terms, and reject unsupported constructs. The
   finite prototype does this only in memory and only for a small monomorphic
   fragment. A production IR must additionally address universes, constructor
   fields and parameters, indices, recursive definitions and match motives.
2. **Make checking and code generation refer to the same snapshot.** Emit both
   targets from that snapshot; invoke a pinned Rocq and libraries in an
   isolated directory, compile and recheck the generated artifact, and audit
   transitive assumptions for all relevant exported roots. Preserve the source,
   snapshot, output and tool-version identities in the result. A hash associates
   artifacts but does not establish that translations preserve meaning. The
   prototype emits both files before checking and relies on its harness to
   order verification and execution; it has no durable checked-IR protocol.
3. **Choose how checked Rocq terms relate to the IR.** An external Rocq process
   with explicit generated terms is a small, testable initial integration, but
   successful elaboration alone does not return the fully elaborated types,
   universes and terms to LUCA. Restricting the accepted IR and trusting its
   translator is a practical first step with an honest trust label. Importing
   checked terms through a versioned Rocq API or an independently checked
   interchange could expose more information, but adds integration and version
   coupling and still needs a correspondence argument. Do not call the candidate
   IR “checked” merely because a related Rocq file compiled.
4. **Treat backend correspondence as a separate obligation.** For each accepted
   core construct, define related LUCA/Rocq and C++ values, including invalid
   external representations and resource failure. Differential tests,
   independent expectations and negative mutations are evidence; they do not
   prove the emitters, printer, runtime or C++ toolchain correct. A verified
   backend or translation validator would need to cover the actual emitted
   program and its runtime assumptions.
5. **Keep the verification boundary visible.** This controlled experiment
   expects a fixed `Print Assumptions` output. That text comparison is not a
   general assumption-auditing API, particularly for kernel primitives or
   libraries; see [Rocq primitives research](0009-rocq-stdlib-primitives.md).
   Production results should identify every approved primitive or external
   assumption and never silently turn unsupported LUCA code into an axiom.

## Suggested acceptance sequence

1. **Finite source-to-proof-to-runtime.** Implement a production version of a
   small first-order subset with explicit source diagnostics, exhaustive
   matching, deterministic target names, a Rocq gate and named native tests.
   Accept both source examples; reject the recorded bad proof, bad shared
   definition, unbound name, missing branch and false test. Confirm that an
   intentionally corrupted C++ branch is caught independently of Rocq.
2. **Realistic retry core.** Add constructor payloads, request identities and
   arbitrary retry/failure sequences. Prove stale completions preserve the
   current operation under the freshness/correlation assumptions. Exercise
   reordered, duplicated and failed events through an actual adapter, with
   assumptions and integration-test results reported separately.
3. **Indexed vector and erasure.** Translate source using the current grammar
   for `Vec`, structurally recursive `flip` and a `flip_twice` proof;
   reject bad indices, recursion and proof terms. Specify the representation
   of indices and proofs, test invalid native inputs and observable indices,
   and compare Rocq and C++ for bounded vectors. Establish the erasure and
   backend obligations before claiming native correctness.
4. **Enforced authorization.** Extend the policy case to an actual protected
   operation, authenticated identity and changing authorization state. Prove
   the core policy, specify the external contract, and test the adapter and
   enforcement path. Proving a decision function by itself is insufficient.

These are ordered by dependency, not an assertion that the finite experiment
already supports the later cases. Practical choices such as a general effect
system, UI framework or optimizer can wait for these boundaries and examples.

## Reproduction and limits

On Linux x86-64 with Python 3.10+, CMake 3.20+, Rocq and a C++23 compiler on
`PATH`:

```sh
CXX=g++ research/experiments/parsed-finite-slice/run.sh
CXX=clang++ research/experiments/parsed-finite-slice/run.sh
```

The script builds the current production parser with tests disabled in a fresh
temporary directory, builds the research adapter, runs both examples and all
negative controls, and removes generated artifacts afterward. The dependent
probe is copied to that directory, compiled and independently rechecked. See
[the experiment README](experiments/parsed-finite-slice/README.md) for how to
inspect outputs.

Both runs passed with Rocq 9.3.1, Python 3.15.0, GCC 16.2.1 and Clang 23.1.6.
A fresh separate CMake build of the production tests using the existing local
GoogleTest installation passed all 58 tests. The regular `src/dev.sh test`
preset could not configure in this sandbox because vcpkg attempted to lock its
read-only external installation; the fresh build avoided that toolchain lock.

The prototype has no recursive functions, indexed or parameterized inductives,
payloads, arithmetic, strings, foreign calls, general dependent typing or
proof-erasure implementation. It uses no network sources and does not claim to
benchmark Rocq or C++. The exact source files, independent oracle, mutation
checks and generated-code logic are retained under `research/experiments` so
the conclusions can be inspected and challenged.
