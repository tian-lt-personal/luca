# OCaml and Rocq for LUCA's first stage

Research date: 2026-12-20

## Recommendation

OCaml is a strong first-stage host for LUCA. I would favor it for a compiler
centered on a dependently typed core and Rocq, provided the contributors are
comfortable maintaining OCaml. Algebraic variants and pattern matching fit
compiler passes, and the Rocq implementation and OCaml ecosystem offer a
potential path to deeper integration. This is a provisional preference over
the [C# proposal](0002-dotnet-csharp-first-stage.md), not evidence that OCaml will
deliver the prototype faster. Neither language's indexed-vector compiler has
been built or benchmarked here.

For the first working prototype, still keep LUCA's own IR and invoke Rocq as a
separate batch checker. Generate modern C++ from the same IR using LUCA's own
backend. Investigate direct Rocq library access separately; sharing a language
does not require embedding Rocq or using its extraction backend.

The [experiments](experiments/ocaml-rocq-spike/) demonstrate both options: an
OCaml-hosted Boolean-to-Rocq/C++ pipeline and a small in-process kernel call.
They do not constitute a LUCA parser, dependent elaborator, proof translation,
assumption auditor, or indexed-vector-to-C++ compiler.

## Proposed stack

| Component | Initial choice | Reason or limit |
| --- | --- | --- |
| Compiler host | OCaml 5.4.1 | Tested locally; variant types and pattern matching are convenient for syntax and IR. The host type system does not itself implement dependent types. |
| Build and packages | [Dune](https://github.com/ocaml/dune), opam switch, locked dependencies | Isolate the compiler, Rocq, OCaml and library versions. Pin the resolved set in CI and record it in build results. |
| Front end | Handwritten parser initially; consider `ocamllex` and [Menhir](https://github.com/LexiFi/menhir) once grammar and diagnostics justify them | Menhir is an LR(1) generator with incremental APIs; it does not provide dependent elaboration. |
| Core IR | LUCA-owned immutable algebraic variants, binder IDs, explicit types and source locations | Exhaustive matches help catch omitted variants; use private interfaces or validation to maintain typing and scope invariants. |
| Batch verification | Emit `.v`; run `rocq compile`; audit assumptions for each exported theorem | The same acceptance boundary proposed for C#. Compilation success alone is insufficient. |
| C++ backend | LUCA-owned C++23 emitter, with Clang and GCC tests | Both outputs must be derived from the same IR definition; Rocq extraction is not used. |
| Tests | Dune-run OCaml unit tests and end-to-end process fixtures | Start with standard assertions and fixture tests; add a test framework only when useful. |
| Interactive proof work | `rocq-lsp` / Petanque later, after a compatible version is tested | Language-server output is useful for interaction, but final acceptance still needs batch checking and assumption auditing. |

The tested Linux switch contains OCaml 5.4.1, Rocq 9.3.1, and Dune 3.25.0.
It has not been tested with `rocq-lsp`. For an interactive-tooling candidate,
investigate OCaml 5.4.1 with Rocq 9.2.1 and the `rocq-lsp` 9.2 branch in a
separate switch. The upstream [`rocq-lsp` table](https://github.com/rocq-community/rocq-lsp#-supported-rocq-and-ocaml-versions)
lists Rocq 9.2 and OCaml 5.4, but not a released 9.3 combination. Do not assume
the table proves a particular patch-level combination works. The newest Rocq
9.x-tagged [GitHub release](https://github.com/rocq-community/rocq-lsp/releases)
found is `0.2.5+9.1`; the local default opam repository snapshot has no
`9.2`-tagged `coq-lsp` package. A source or alternative package build may be
needed for 9.2, and has not been tested.

Version solving matters: the opam metadata for [Rocq runtime 9.2.1](https://github.com/ocaml/opam-repository/blob/master/packages/rocq-runtime/rocq-runtime.9.2.1/opam)
requires Dune `>= 3.8` and `< 3.24`; the metadata for [9.3.1](https://github.com/ocaml/opam-repository/blob/master/packages/rocq-runtime/rocq-runtime.9.3.1/opam)
requires Dune `>= 3.21`. The local 3.25.0 setup is therefore not a valid 9.2.1
package solution. The [`rocq-lsp` 9.2 branch metadata](https://github.com/rocq-community/rocq-lsp/blob/v9.2/coq-lsp.opam)
adds its own constraints, including Dune `>= 3.13` and a `memprof-limits`
dependency for OCaml 5.4. Solve and test the complete set before pinning it;
the 9.2.1 / 5.4.1 / `rocq-lsp` combination remains unverified.

An isolated opam solver dry run found a solution with OCaml 5.4.1, Dune 3.23.1,
Rocq core 9.2.1, and `memprof-limits` 0.3.0. For this check the 9.2 branch's
`coq-lsp.opam` was inserted into a local repository under a synthetic version,
and Rocq core 9.2.1 was requested explicitly because the branch metadata has
its release constraint commented out. This resolves the metadata in that
repository snapshot only: nothing was downloaded, built, or tested, and it is
not a released or pinned language-server package.

## External checking versus linking Rocq

**Start with an external process.** Translate the checked LUCA core into
inspectable Rocq source, compile it in a fresh directory, and audit each
exported theorem. Use argument arrays, separate stdout and stderr, exit-status
checks, resource limits and timeouts; do not invoke a shell with constructed
commands. Store or hash the exact source, IR, Rocq input, C++ output, native
contracts and toolchain used for the result. Arbitrary tactics or plugins can
execute code; a process boundary alone is not a sandbox.

This boundary is language-neutral, easier to reproduce and debug, and keeps
proof-state crashes and global state out of the compiler process. It pays
process and serialization costs, and source generation and diagnostic mapping
still need to be correct. Measure those costs on real examples before assuming
that they dominate.

**In-process access is possible, but lower level.** The local OCaml switch
exposes `rocq-runtime.kernel`. The probe constructs a Rocq `Constr` term, checks
its expected type in an empty environment with `Typeops`, and verifies that
invalid terms are rejected. This provides a possible route to structured terms,
kernel diagnostics and lower overhead without the `.v` text boundary. It does
not establish that a LUCA term was translated correctly, that the C++ emitter
preserves it, or that a theorem has no assumptions.

In particular, Rocq's [`Typeops` interface](https://github.com/rocq-prover/rocq/blob/V9.3.1/kernel/typeops.mli)
describes its judgments as not yet tagged safe, notes that terms can be updated
while typechecking, and discusses universe constraints. A real integration must
use the returned terms and context correctly, manage universes, inductives,
global declarations, recursion, and unresolved obligations, and distinguish
elaboration from a final checked proof. The [`Safe_typing` interface](https://github.com/rocq-prover/rocq/blob/V9.3.1/kernel/safe_typing.mli)
provides safe environments and checked insertion operations; choosing it does
not eliminate the need to design and test the surrounding lifecycle.

Rocq's [`Coqinit` interface](https://github.com/rocq-prover/rocq/blob/V9.3.1/sysinit/coqinit.mli)
documents global initialization and runtime state. Do not assume independently
reentrant documents, safe concurrent calls, or interchangeable versions. The
OCaml API is version-specific: for example, `Typeops.check_hyps_inclusion`
appears in [9.2.1](https://github.com/rocq-prover/rocq/blob/V9.2.1/kernel/typeops.mli)
and is absent in [9.3.1](https://github.com/rocq-prover/rocq/blob/V9.3.1/kernel/typeops.mli).
Pin the exact Rocq version for any adapter and test upgrades. Rocq's opam
metadata identifies the runtime license as LGPL-2.1-only; direct linking also
affects how that dependency is distributed.

Adopt embedded checking only after a prototype demonstrates all of the
following on the same example: create or load the intended environment, check
the translated definition and proof against the intended proposition, report
transitive assumptions, reject unresolved obligations, and reproduce the batch
result on negative cases. Keep batch compilation as a reference gate while
evaluating this. The tiny direct probe does none of the environment, library or
assumption work needed for that decision.

## OCaml versus C# for LUCA

| Concern | OCaml | C# |
| --- | --- | --- |
| Core representation | Closed algebraic variants and exhaustiveness checks suit compiler passes; mutable fields and unsafe modules still require discipline. | Records and pattern matching are practical, but a C# 14 class hierarchy does not provide the same closed-variant exhaustiveness by default. |
| Rocq integration | Can link Rocq's OCaml libraries directly, at the cost of version-specific interfaces and lifecycle management. | The demonstrated integration uses an external process; interactive APIs are accessible over protocols without matching Rocq's implementation language. |
| Developer tooling | Dune/opam, OCaml tooling, Rocq ecosystem; distribution and switch reproducibility need work. | .NET SDK, NuGet and widely available IDE tooling; requires the .NET runtime for a framework-dependent compiler. |
| Runtime and performance | OCaml native compilation and managed GC; recursion and allocation patterns require measurement. | Managed .NET runtime and GC; performance and startup also require measurement. |
| Correctness | Neither OCaml variants nor Rocq's availability prove LUCA translations, code generation or assumptions. | The same verification and trust obligations apply. |

OCaml GADTs can encode some relationships in host data structures, but LUCA
requires object-language binders, dependent conversion, inductives and
termination to be specified explicitly. Do not confuse OCaml's type checker
with a CIC checker. In either language, use stable binder identities, hygienic
output names, explicit source spans and rejection of unsupported nodes. Neither
OCaml structural equality nor C# record equality is general definitional
equality for dependent terms.

## Prototype plan and evidence

1. Start a Dune workspace with a compiler library, CLI and tests. Add a small
   lexer/parser, source spans, name resolution and Boolean core. Generate Rocq
   and C++ from one definition, prove a property of that definition, compile
   and run the C++. The existing experiment constructs its core directly and
   uses a handwritten Rocq proof; it is a test of the mechanics only.
2. Extend the core only as needed for an indexed `Vec Bool n`, structural
   recursion and an element-flipping function. Translate that same definition
   to Rocq and C++; prove double flip for every index and vector. Also test
   elementwise negation: double flip alone holds for the identity function.
   The separately [checked Rocq reference](experiments/csharp-bool-spike/vector_reference.v)
   demonstrates the proof shape, not the shared translation or C++ behavior.
3. Fail closed for incorrect proofs and transitive admitted dependencies;
   separately test an intentionally wrong backend. Do not silently accept
   foreign C++ contracts as proved: expose them as assumptions or reject them
   in an assumption-free mode. Bind the result to the generated executable and
   its inputs. Retain the representation, index-erasure and runtime limitations
   in the [C# investigation](0002-dotnet-csharp-first-stage.md#milestones-and-acceptance-tests).

On the tested switch, the Boolean pipeline passed with both Clang and GCC.
The wrong proof and incorrect shared definition failed Rocq, an indirect
`Admitted` dependency failed the limited audit, and a deliberately broken C++
path passed Rocq but failed the executable. The separate kernel probe accepted
the closed identity proof, rejected a different well-typed term against that
proposition, and rejected an ill-typed application. Rocq 9.3.1 also checked the
handwritten vector reference without assumptions. These observations establish
feasibility of individual interactions only, not end-to-end dependent code
generation or a production verification gate.

The C# spike was also rerun against the same Rocq 9.3.1 installation and
passed the corresponding positive and negative cases with Clang and GCC.

Before committing to OCaml over C#, implement the same indexed-vector slice,
check the exact Rocq / `rocq-lsp` pair, exercise auditing across modules, and
measure representative compiler latency, memory and development effort. The
current probes provide no performance or productivity comparison. The
prototype's required trust remains the same in both languages: LUCA's core and
translations, C++ emission and runtime, native toolchain and any stated foreign
assumptions are not established correct merely by a successful Rocq proof.
