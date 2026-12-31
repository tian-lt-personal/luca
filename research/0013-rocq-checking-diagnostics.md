# Checking Rocq output and mapping diagnostics

Research date: 2026-12-26. This investigates the current C++ parser, IR and
Rocq emitter using Rocq 9.3.1 and VsRocq 2.6.1 in the active opam switch on
Linux. The [probes](experiments/rocq-checking/) are research code, not a
production verifier. Windows, other Rocq versions and large programs were not
tested.

## Recommendation

Add a batch verification operation that emits a Rocq module and source map,
then runs `rocq compile -q -color no -noglob Generated.v` in a fresh temporary
directory. Use the activated switch's `PATH`; no opam invocation is needed.
Require a normal process exit of zero, and report other outcomes explicitly.
Preserve the current `compile` operation as source generation; checking should
be an explicit operation with its own result. The executable, standard library,
switch, exact emitted bytes, options and assumptions are part of what was
checked.

Compile an additional proof that each Luca `test` equals Rocq `true`. The
existing emitter translates a test into a Boolean definition, so ordinary Rocq
compilation accepts `test bad = False.`. A successful normal module compilation
does check the emitted theorem bodies against their emitted propositions; it
does not establish test results, absence of assumptions, correctness of the
translation, or correctness of future C++ output.

Use a source map built during emission to translate Rocq's generated-file
locations to Luca byte ranges. Preserve Rocq's own message and label it as a
rejection of the generated code: a failure can expose an emitter problem as
well as a source problem. If a location cannot be mapped, show the original
Rocq diagnostic without inventing a Luca location.

## Integration choices

| Approach | Evidence and tradeoff |
| --- | --- |
| `rocq compile` subprocess | Tested on the current emitted module and failures. Minimal extra dependencies and a clear whole-file completion signal. Reports the first failure in the tested cases. Diagnostic text is human-facing and version-sensitive. |
| VsRocq LSP | Tested with `vsrocqtop`: JSON-RPC provided a structured range and message for the same wrong proof. Useful for incremental editor feedback, but requires an extra installed server, a persistent protocol client, document/version tracking, and explicit checking/completion handling. Use batch compilation for the final gate. |
| `rocq repl` | In a probe a type error was printed but the process exited zero. Parsing an interactive transcript and tracking commands, state and proof completion is more fragile than a batch compiler. |
| Rocq OCaml APIs or a helper | Potentially structured errors or direct terms, but require a version-specific OCaml adapter and careful ownership of Rocq's environment, elaboration and kernel state. The earlier [kernel probe](0003-ocaml-rocq-first-stage.md) checks only tiny manually constructed terms, not current Luca IR or a complete module. No such adapter was tested here. |

The local server defaults to manual proof mode. The LSP probe set continuous
mode and no proof delegation, then observed initial empty diagnostics **before**
checking and a later diagnostic for the wrong proof. For a valid document it
observed the final command in `prover/updateHighlights`' processed range.
The diagnostic notifications observed did not carry a document version.
Do not interpret an empty diagnostic notification as successful verification;
stale events, errors, cancellation, skipped or delegated proofs and completion
need a documented server-specific protocol contract. UTF-16 LSP positions must
be converted to byte offsets before consulting a byte-based source map. The
installed VsRocq implementation explicitly performs that conversion. The LSP
probe maps the structured error back to `refl(Bool, True)`, both with the
emitter's ASCII output and after inserting a UTF-8 comment before that location.

## What constitutes a result

1. Parse and lower a snapshot of the Luca source, emit the exact Rocq module and
   map, and compile it normally. Until successful completion, unprocessed
   declarations and tests are unknown; a first reported error does not imply
   that later ones passed or failed. A missing executable, failed launch,
   signal, timeout, malformed output, or interrupted check is an infrastructure
   failure or inconclusive result, not a failed Luca theorem.
2. After successful compilation, check each test. A scalable option is to
   compile separate small Rocq files that import the freshly compiled `.vo`
   and prove an equality for each allocated test name. This was tested for
   `Generated.Luca.good` and `Generated.Luca.bad`; the first check passed and
   the second failed. Independent checks can report each test, at the cost of
   extra processes and imports. Another option is to append obligations to the
   same module; this is simpler but batch compilation stops at the first
   failure and leaves later tests unknown. Do not let generated helper names
   collide with Luca or Rocq names.
3. Report the result's scope and assumptions separately. A handwritten example
   with an `Axiom P : False` and a definition derived from `P` compiled and
   also passed `rocq check`; `Print Assumptions derived` reported `P`. The
   current Luca syntax has no axiom declaration, but the trusted environment
   and imported dependencies still matter. `rocq check -o` provides a context
   summary for a library; a per-theorem policy needs an appropriately scoped,
   tested transitive-assumption audit. Neither rechecking nor parsing one
   English success message by itself defines that policy.

For the test proof, the experiment inserts this inside the emitted module,
using the emitter's allocated spelling `fix_luca` for the source name `fix`:

```coq
Goal (@Corelib.Init.Logic.eq Corelib.Init.Datatypes.bool
       fix_luca Corelib.Init.Datatypes.true).
Proof. exact (@Corelib.Init.Logic.eq_refl Corelib.Init.Datatypes.bool
             Corelib.Init.Datatypes.true). Qed.
```

This asks Rocq's conversion to establish equality to `true`. It passed for the
three tests in the current indexed-vector example and failed for both a literal
`False` and `negate(True)`. A failed conversion proof does **not** always show
the Boolean is false: an opaque Boolean defined as `true` also failed this
particular proof. A diagnostic should say that the test could not be proved
equal to `True`, unless a separate, sound result establishes `False`.
Resource exhaustion or interruption is inconclusive. Existing Luca lowering
makes source definitions transparent; the opaque case is a boundary for future
IR inputs and imported definitions.

Do not use `-vos` for acceptance: it skips opaque proof bodies. The probe's
incorrect `Theorem wrong : False. Proof. exact I. Qed.` failed normal compilation
but succeeded with `-vos`. Do not use options that weaken kernel checking or
skip dependency checks as an acceptance shortcut. An optional `rocq check` can
recheck the compiled object and dependencies; it does not replace an assumption
policy or prove translation correctness.

## Source map design

The [IR](../src/luca/ir.hpp) already stores half-open Luca byte ranges for terms,
declarations, constructors and branches, with optional locations for names and
locals. [emit_v](../src/luca/emit_v.cpp) currently returns only a string; it
builds nested temporary strings, and its allocated names and module name are
private. It needs to return or expose, alongside the text:

- Generated byte intervals with their originating Luca ranges, a kind such as
  term, binder, branch, declaration or synthetic obligation, and enough
  identity to associate a test or theorem with its declaration. Also expose the
  allocated Rocq names needed for separately compiled checks.
- The exact generated bytes and source snapshot to which the intervals refer.
  The IR's `source()` is a `string_view` into the parsed program, so a caller
  must retain the owner or copy the relevant source while reporting results.

Use an append-oriented emitter that records offsets before and after each
fragment, or carry and rebase maps when composing fragments. Nested and repeated
fragments are normal; searching the final string for a spelling cannot
distinguish repeated occurrences or renamed identifiers. A single source term
may generate several ranges, and generated syntax may have no precise source
equivalent. IR lowering synthesizes terms, for example an omitted constructor
result and inferred match information; their inherited ranges are provenance,
not proof that every generated token corresponds exactly to that source text.
For a synthetic test obligation, explicitly associate it with the test body or
declaration.

For an error interval, prefer the smallest meaningful mapped interval that
fully contains it; otherwise fall back to an enclosing branch or declaration.
For an interval spanning siblings, report their common enclosing source range
or related ranges rather than arbitrarily choosing the first overlap. Handle
zero-width locations and boundaries explicitly. When an error is in an import,
module wrapper, generated punctuation or another file, only use a source range
if there is a defensible origin; otherwise present the Rocq error as unmapped.
Include the raw generated location and message on request. Rocq may print
normalized names (`eq_refl`, `true`) or generated names (`luca_prop`), so
blind textual substitution is not a reliable way to rewrite the message.

The experiment temporarily instruments a copy of the real emitter, strips its
range markers, and verifies byte-for-byte equality with the uninstrumented
CLI's output before adding test obligations. Its basic smallest-enclosing-span
algorithm gave these results:

| Luca input | Rocq location mapped to |
| --- | --- |
| `theorem wrong() : Eq(Bool, True, False) = refl(Bool, True).` | `refl(Bool, True)` |
| `function mismatch() -> Bool = Zero.` | `Zero` |
| `function loop(n: Nat) -> Nat decreases n = loop(n).` | the entire declaration |
| `inductive Bad : Type { MkBad(f: Bad -> Bool); }.` | the entire declaration |
| `test nope = negate(True).` with a failing obligation | `negate(True)` |

The mapping also worked with repeated `id(True)` occurrences, a renamed test,
a theorem whose purported proposition was `Bool`, and a non-ASCII comment before
the proof. The experiment combines the existing Luca renderer with the Rocq
message to produce:

```text
example.luca:1:43: error: Rocq could not check this proof
  theorem wrong() : Eq(Bool, True, False) = refl(Bool, True).
                                            ^~~~~~~~~~~~~~~~
  Rocq: The term "eq_refl" has type "true = true" while it is expected to have type
   "let luca_prop := true = false in luca_prop".
```

This is experimental output, not existing CLI behavior. The current
[`diagnostic`](../src/luca/diag.hpp) requires a source range, and
[`render`](../src/luca/diag.cpp) labels every diagnostic as an error; a production
result needs a separate unmapped/infrastructure path and, if warnings are
surfaced, severity. Avoid passing an invented `{0, 0}` range to the existing
renderer.

## Batch process and parsing details

Use an argument vector rather than a shell; inherit the activated switch
environment and allow an explicit executable override. On C++23 there is no
standard subprocess API: implement and test the POSIX and Windows process
boundaries or choose a suitable existing dependency. Capture both output
streams without deadlocking, preserve multiline messages, enforce configurable
time and output limits, terminate/reap the process on cancellation, and report
truncation. A process is an isolation boundary, not a sandbox for arbitrary
Rocq plugins or tactics.

Use an exclusively created temporary directory and a known, simple basename;
clean it on all paths. `-q` skips the Rocq rc file, `-color no` avoids ANSI
color in the tested compiler, and `-noglob` avoids `.glob` output, although
`.aux` and `.vo` are still created. A failed recompile left an old `.vo` in
place in a probe, so never use object existence as evidence of the current
run's success. If objects are used for separate test checks, use only the
object created by the successful current run and keep its logical load path
and generated module names consistent.

In the tested version, errors appeared on stderr as `File "...", line N,
characters A-B:` followed by `Error:`. A warning with its own location can
precede the error, so taking the first `File` header is wrong. Match the
associated severity and expected generated file, and keep the original output
if parsing or version validation fails. Do not rely on this display format as a
stable protocol. Rocq's tested `characters` offsets counted UTF-8 **bytes**,
not Unicode scalars or display columns; tabs also counted as bytes. A
multi-line recursion error used the starting line and an end offset extending
past that line. Compute absolute offsets against the exact emitted bytes, not
by clamping both offsets to one line; validate all ranges. CRLF, line-ending
normalization, quoted filenames, unknown locations and different Rocq versions
need further tests. The current emitter emits ASCII, while Luca comments may
contain UTF-8.

## Reproduce and next validation

With a GCC-built `src/b_/dev` and the active opam switch:

```sh
python3 research/experiments/rocq-checking/probe.py
python3 research/experiments/rocq-checking/batch_probe.py
python3 research/experiments/rocq-checking/lsp_probe.py
python3 research/experiments/rocq-checking/lsp_probe.py --valid
python3 research/experiments/rocq-checking/lsp_probe.py --unicode
```

`LUCA_BUILD_DIR` selects another existing build. The main probe compiles an
instrumented emitter with GCC in a temporary directory, exercises the current
indexed-vector program and the negative cases above, and checks the expected
source substrings. The batch probe covers skipped proofs, REPL exit status,
byte positions, warnings, opaque conversion, assumptions, stale objects and
independent tests. The LSP probes exercise one failure, a successful document,
and UTF-16 position conversion with an injected comment; they do not establish
a sound general-purpose completion protocol.

Production work should add process and mapping tests for missing Rocq, crashes,
timeouts, huge output, multiple warnings, zero-width and multi-line ranges,
duplicate and synthetic terms, stale document versions, local-name collisions,
and dependency/assumption changes. Exercise supported Rocq versions and both
platforms, and benchmark full and per-test compilation before choosing an
incremental design.
