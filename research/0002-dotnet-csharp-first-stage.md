# .NET/C# as LUCA's first implementation stage

Research date: 2026-12-20

> Follow-up: the [OCaml investigation](0003-ocaml-rocq-first-stage.md) evaluates an
> alternative host and provisionally favors it for language-core research,
> subject to contributor familiarity and a fuller prototype comparison.

## Recommendation

Use .NET 10 and C# 14 for a first LUCA prototype. Keep the intended architecture:
LUCA owns the core IR and emits C++; Rocq checks the translated definitions and
proofs in a separate process. C# is the implementation language for the
compiler, not the output language or the proof checker. This revises the
[earlier C++23 host recommendation](0001-language-implementation-stack.md) for the
initial stage; it does not change LUCA's long-term goals.

This is feasible for a narrow vertical slice, not yet demonstrated for LUCA's
dependent language. A [Boolean spike](experiments/csharp-bool-spike/) exercised
the C# / Rocq / C++ process boundary and relevant failure cases. It did not
implement a LUCA parser, dependent types, proof-term translation, or the
indexed-vector example. The central risks remain the semantics of the core,
the correspondence of its two translations, and a trustworthy acceptance gate;
switching host languages does not solve them.

## Stack

| Part | First-stage choice | Reason and qualification |
| --- | --- | --- |
| Compiler host | .NET 10, C# 14, CLI and class library | Managed memory, records, pattern matching and good process and testing APIs support quick iteration. Avoid unsafe code and native bindings initially. |
| Build | SDK projects and `dotnet` CLI; pin the SDK in `global.json` and CI | Start with the tested SDK 10.0.405, update servicing patches deliberately, and record the actual SDK and runtime. No production project is pinned by this research. |
| Front end | Handwritten lexer and recursive-descent parser for a small LUCA subset | Precise syntax and source diagnostics without a parser generator. The C++ `main` branch is a design reference, not a dependent front end. |
| Core | LUCA-owned, immutable typed nodes, stable symbol/binder IDs and source spans | Keep syntax, binding, and type information independent of both output formats. A managed heap does not eliminate the need to specify scopes, identity, and typing. |
| Proof checking | Emit `.v`, run batch `rocq compile`, then audit each exported theorem's transitive assumptions | Evaluate Rocq 9.2.1 and the `rocq-lsp` 9.2 branch; this pairing is not tested here. The spike used Rocq 9.3.0. |
| Code generation | LUCA-owned C++23 emitter; Clang and GCC | The code and theorem come from the same definition in IR. Initially use only explicitly modeled representations. |
| Tests | MSTest and `dotnet test`, plus end-to-end fixtures that invoke Rocq and C++ tools | The SDK's MSTest template restored and ran locally. Pin test dependencies; the spike itself needs no external .NET packages. |
| Interactive tooling | Defer `rocq-lsp` / Petanque and a LUCA LSP server | Batch checking establishes a simpler baseline. Add interactive protocols after the core pipeline works. |

Microsoft's [release metadata](https://builds.dotnet.microsoft.com/dotnet/release-metadata/releases-index.json)
lists .NET 10 as LTS through November 14, 2028. .NET 11 is also supported but
does not have a longer support window in the published metadata. Targeting
`net10.0` selects C# 14 by default; using a newer C# version than the one
associated with the target framework is [unsupported](https://learn.microsoft.com/en-us/dotnet/csharp/language-reference/language-versioning).
Avoid `LangVersion=latest` because the effective version can vary with the SDK.
The current [`rocq-lsp` support table](https://github.com/rocq-community/rocq-lsp#-supported-rocq-and-ocaml-versions)
lists Rocq 9.2 and recommends it; verify an exact patch-level pair in CI before
depending on it. The [OCaml investigation](0003-ocaml-rocq-first-stage.md) found
that the newest Rocq 9.x-tagged GitHub `rocq-lsp` release is for 9.1, so using
9.2 may require a source or alternative package build. Rocq [9.2.1](https://github.com/rocq-prover/rocq/releases/tag/V9.2.1)
includes soundness fixes and requires rebuilding earlier compiled libraries.

### Why C# for stage one

C# makes it straightforward to represent and transform trees, report
diagnostics, orchestrate external tools, and test pure passes. Managed memory
reduces manual lifetime and ownership work compared with the earlier C++
proposal. It is still possible to introduce logic errors, unsafe operations,
stack overflows, or excessive allocation. Records do not make referenced
collections immutable, and a record hierarchy in C# 14 does not by itself make
pattern matches exhaustively checked. Use immutable collections or defensive
ownership, explicitly handle unsupported nodes, and test every pass.

C++ would reuse the project's language and some existing parser and IR ideas
directly, and avoids a managed runtime for the compiler. That is a real
advantage if native integration or measured compiler performance dominates.
However, `main`'s existing IR and semantics are simply typed, and its own
language reference says C++ code generation is not implemented. They do not
provide the dependent core or verification path required here. Porting
selected ideas is more appropriate than assuming the existing compiler can
simply be extended into this prototype. A later host-language change is
possible but would be a separate engineering project, not an automatic stage
of bootstrapping.

Do not use Roslyn as the LUCA front end: it understands C#, not LUCA's dependent
syntax or semantics. Do not add C++ interop, LLVM/MLIR, an SMT solver, an IDE,
or Native AOT merely to start. Evaluate each only against a demonstrated need.
The prototype requires a .NET runtime/SDK for the compiler and separate Rocq
and C++ toolchains; its generated C++ need not depend on .NET.
Use Linux x64 as the first CI environment. .NET also supports other operating
systems, but installing a compatible Rocq and native C++ toolchain is a
separate concern; Windows and macOS have not been tested here. Begin with a
framework-dependent compiler deployment and evaluate self-contained packaging
only when distribution requirements are known.

## Smallest useful compiler

```text
LUCA source -> parse -> resolve/elaborate -> shared core definitions
                                                  |             |
                                                  v             v
                                       Rocq + theorem      C++ emitter
                                                  |             |
                                         batch + audit     native compiler
                                                  \             /
                                                   result manifest
```

Separate source syntax and diagnostics from core terms. Give each binder a
stable identity; never rely on spelling alone for scope, substitution, or
generated names. Track type and source location as appropriate, and produce
deterministic, hygienic names in both emitters. Make unsupported syntax, IR
nodes, type constructions, or proof operations errors rather than silently
dropping them. Definitionally equal dependent types require actual conversion
rules; C# record equality is not a substitute.

For the first slice, LUCA can check its supported syntax, binding, and simple
types locally and delegate dependent validity and proof checking to Rocq by
emitting definitions and theorem statements. That is not an independently
implemented dependent type checker: acceptance is only as meaningful as the
translation. The program body must occur once in the shared IR and be emitted
from that body on both paths. A handwritten Rocq copy, an unrelated theorem,
or a C++ implementation pasted into a template does not establish this link.
Initially generate or translate only a controlled proof fragment; do not accept
arbitrary Rocq commands as LUCA terms or proof scripts. Proof construction can
start with a fixed example-specific tactic; it need not be generated from LUCA
proof terms yet, but that limitation must be visible.

Use structured process arguments, not a shell command string. Drain stdout and
stderr concurrently, propagate nonzero exits, and implement cancellation,
timeouts and clean temporary directories in the real driver. Pin and record
tool versions. Avoid stale `.vo` files by compiling in a fresh build directory.
Map diagnostics to source spans as the syntax matures. Treat compiler and Rocq
inputs as untrusted when isolation becomes a requirement; a proof checker or a
process boundary alone is not a sandbox for arbitrary commands or plugins.

## Milestones and acceptance tests

1. **Infrastructure slice.** Establish a CLI, source locations, a Boolean
   expression subset, and a shared IR. Compile a `flip` function and a theorem
   that flipping twice returns the input. Rocq must check the theorem about the
   emitted definition; compile and run the C++ on both inputs, checking both
   negation and double flipping. Double flipping alone also holds for the
   identity function, so it is not a complete specification of negation. The spike
   demonstrates the process and emission mechanics, not this full milestone:
   its IR is constructed directly in C#, and its theorem is handwritten Rocq.
2. **First dependent example.** Add the limited dependent functions and
   inductives needed for `Vec Bool n`, structural recursion, and a function
   that flips every element. Prove, for every `n` and vector `xs`, that flipping
   twice returns `xs`. The Rocq definition, theorem, and C++ must refer to the
   same IR definition. This is the indexed-vector milestone from the earlier
   research; do not replace it with the Boolean spike. Check expected
   elementwise negation as well, and add a theorem for that property when it is
   required by the specification. Expanding to arbitrary CIC features is later
   work.
3. **Acceptance and negative cases.** Reject an incorrect proof and an
   incorrect implementation that invalidates the theorem; reject an admitted
   transitive lemma. Deliberately corrupt the C++ emitter and show that Rocq
   still accepts while generated-code tests detect the discrepancy. Test
   scoping, shadowing, malformed input, unsupported constructs and external
   tool failures. Future native holes need explicit contracts: report each
   unchecked contract as a trusted assumption, and reject it in a no-assumption
   mode. A false contract cannot be detected by proof checking alone.

For the vector slice, one possible C++ representation is `std::vector<bool>`:
the length index is erased only when it is used solely as a type-level index,
and the sequence's actual size represents that index. If an external interface
also receives an `n`, check that it equals the vector's size before relying on
the indexed type. Prove or otherwise justify each erasure and representation
choice; do not erase runtime-observable indices. Bounded C++ container sizes,
allocation failure, and other execution failures mean the mapping is restricted
to representable inputs and successful execution. This proposal does not settle
the semantics of arbitrary mathematical integers, general effects, or foreign
code. Choose and document those semantics before supporting them.

## Acceptance and trust

Rocq's [`Print Assumptions`](https://github.com/rocq-prover/rocq/blob/V9.2.1/doc/sphinx/proof-engine/vernacular-commands.rst)
reports transitive axioms, parameters, and admitted claims. Batch compilation
success is not enough. For the first prototype, accept no assumptions; later,
use an explicit per-theorem allowlist and include any permitted native contracts
in the result. Run the audit for every exported theorem, fail on an incomplete
or unrecognized result, and test it against admitted and indirect dependencies.
The spike's exact-output check is deliberately limited to one generated theorem
and one controlled source file. It is not a general auditor: arbitrary proof
scripts can print misleading text, formats can change, and multiple theorem
outputs must be unambiguously associated with their names. A real gate needs a
version-pinned, independently controlled audit step, or a validated structured
API, and tests for those cases.

Produce a manifest tying the result to the exact source, core IR, generated
Rocq and C++, assumptions, native implementations if any, and tool versions;
include hashes of relevant compiled artifacts when claiming a particular
executable was checked. Generate and compile from that snapshot. Rocq checks
the generated theorem under the reported assumptions, not the correctness of
LUCA's elaborator, translations, erasure, C++ runtime, native toolchain, or
execution environment. Generated-code tests provide evidence, not a proof of
compiler correctness. There is no claim that the original specification
captures every intended behavior.

## Experiment and open questions

The reproducible [spike](experiments/csharp-bool-spike/) used .NET SDK 10.0.405,
Rocq 9.3.0, Clang 23.1.6 and GCC 16.2.1 on Linux. Its `good` case compiled,
audited one assumption-free theorem, compiled C++ with both compilers, and ran
both Boolean inputs. An invalid
proof and an incorrect shared definition each failed Rocq; an indirect
`Admitted` dependency compiled but failed the audit; and a deliberately wrong
C++ translation passed Rocq but failed the executable test. Its C# process
runner used argument lists and captured both output streams. A separate
[handwritten Rocq reference](experiments/csharp-bool-spike/vector_reference.v)
also checked an indexed vector, its element-flipping function, and the
double-flip theorem without assumptions. That reference has no C# or C++ path.
These checks are evidence for the individual mechanics only: the audit is not
suitable for arbitrary inputs, and neither the shared translation nor generated
C++ for vectors has been demonstrated.

Separately, the .NET SDK's MSTest template restored MSTest 4.0.2 and ran its
single placeholder test. That checks the tooling setup, not LUCA behavior.

Before choosing a stable implementation, test the exact Rocq / `rocq-lsp`
pair, the indexed-vector translation and representation, and assumption
auditing across multiple modules and indirect dependencies. Measure compiler
latency, allocations and peak memory on a repeatable corpus before choosing
arenas, interning, or a different host language for performance. The current
spike provides no comparative C# versus C++ performance data.
