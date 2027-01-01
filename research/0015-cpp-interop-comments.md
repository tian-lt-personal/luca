# Embedding Luca in C++ with two-way interoperability

Research date: 2026-12-31. This considers source-to-source translation into
ordinary C++ with two-way interoperability: Luca can use non-template C++
records and functions, and C++ can use generated Luca types and functions.
The current compiler parses Luca and checks Rocq output; its production C++
emitter is not implemented. The native emitter in
[0012](0012-current-ir-rocq-cpp.md) is an experiment.

Use **re2c-style marked comments** as the starting surface syntax. For an
initial implementation, explicitly declare the foreign interfaces and have the
target C++ compiler validate them; automatic discovery is a useful later
extension. Neither syntax nor the interoperability described here is
implemented in Luca.

## Example

The following is a possible source file. `cpp::` and the comment syntax are
proposals; the rest follows the current Luca syntax. `cpp::Flag` and
`cpp::enabled` mean C++ name lookup at the position of the comment, not a C++
namespace literally named `cpp`.

```cpp
namespace app {
struct Flag { bool on; };
bool enabled(const Flag& f) noexcept { return f.on; }

/*!luca Policy
  inductive Decision : Type { Deny; Allow; }.

  function decide(f: cpp::Flag) -> Decision =
    match cpp::enabled(f) { False => Deny; True => Allow; }.
*/
#error Run Luca on this file before compiling it

bool permitted(const Flag& f) {
  return Policy::decide(f) == Policy::Decision::Allow;
}
}
```

A possible generated replacement for the comment and guard is:

```cpp
namespace Policy {
enum class Decision : unsigned char { Deny, Allow };

Decision decide(const Flag& f) {
  return ::app::enabled(f) ? Decision::Allow : Decision::Deny;
}
}
```

The intended C++ API and representation are examples, not an existing backend
or an automatic mapping for all inductive types. A production generator must
bind the selected overload, for example using an explicitly typed function
pointer where appropriate. The source program can have a normal `.cpp` name;
its build rule must translate it before compiling it.

This example leaves the logical model of `enabled` out of the surface syntax
for clarity. The compiler must either derive and validate a model from a
supported C++ body, or record a trusted native assumption. Looking up a C++
signature alone is insufficient to justify proofs about its behavior.

## Why marked comments

The project already uses `/*!re2c ... */` in
[`lexer.re`](../src/luca/lexer.re). A corresponding `/*!luca ... */`:

- Keeps the Luca grammar readable and isolates its tokens from C++ macros.
- Lets C++ tooling lex the surrounding file and parse it once provisional Luca
  declarations have been inserted. The compiler can reason about preceding
  C++ declarations in their actual namespace and conditional context.
- Gives the source translator an exact insertion point for the generated C++
  declarations, just as re2c emits code where its block appears.

This is a good carrier, not a solution for C++ name lookup, proof semantics,
build configuration or circular dependencies. C++ tooling cannot infer the
contents of the comment, and an editor will not automatically highlight Luca
or know the generated declarations.

There are two concrete costs. First, `*/` ends the outer C++ comment even when
it appears inside a Luca `//` comment. Valid standalone Luca can therefore be
invalid as an embedded block. C++ line splicing happens before comments are
recognized: `*` followed by backslash-newline and `/` also closes the comment,
even though the literal bytes `*/` are absent. The probe demonstrates both
cases. Forbid premature C++ comment termination and diagnose it. Requiring an
explicit closing marker such as `!luca*/` would make an early `*/` detectable;
it would not make that sequence representable in the body. A
line-comment-per-line carrier or a different quoting scheme could avoid this
particular delimiter restriction at the cost of noisier source.

Second, C++ silently ignores a comment. A file containing only proof obligations
could compile without running Luca at all. The example's adjacent `#error`
guard prevents that: Luca removes it when replacing the block, and a direct C++
compilation fails. A project-wide build gate could enforce the same policy
instead, but merely relying on missing generated symbols does not protect
proof-only blocks. The probe compiles a C++ file containing a theorem that
Luca/Rocq rejects.

Do not copy re2c's marker search blindly. In a focused probe, the bundled
re2c recognizes `/*!re2c ... */` inside an unrelated C++ raw string. Luca
should use a C++-aware lexical scan and recognize only actual specially marked
block comments, outside strings, other comments and preprocessing directives.
Define exact permitted placement, for example a namespace-scope comment at a
logical-line boundary followed by its guard. Handle line splicing, directive
continuations, header-name tokens, encodings, raw string prefixes and custom
delimiters, retaining source ranges in original physical bytes. Define the
supported C++ dialect and extensions. A lexical scan alone cannot establish
namespace scope.

## Alternatives and preprocessing

| Approach | Advantages | Main limitations |
| --- | --- | --- |
| Marked C++ comment, source first | Readable Luca; natural insertion point; host remains lexically C++ | Comment delimiter and editor support; direct compilation may omit proofs; configuration-aware lookup still needs a C++ frontend or explicit schema |
| Unquoted `luca! Policy { ... }` block, source first | Readable Luca without the C++ comment delimiter restriction | The mixed file is a C++ dialect; marker occurrences must be reserved, including in macro arguments; host tools cannot parse it before substitution |
| Source-first block with preprocessor survey | Selects active blocks while retaining ordinary C++ source output | Configuration-specific artifacts; the survey must faithfully reproduce locations, includes and repeated inclusion |
| Raw-string carrier followed by preprocessing | Protects Luca text from macros and lets the target preprocessor select active branches | Delimiter collisions; flattened, compiler-specific output; newly emitted code cannot assume normal preprocessing |
| GCC `-fdirectives-only` before Luca | Processes directives while leaving ordinary macro references unexpanded | GCC-specific and flattened; rejects some valid GCC inputs and leaves state-replay issues |
| Bare tokens in a macro | Familiar wrapper | Macro expansion and comment removal change Luca text; macros cannot generally run Rocq or implement a Luca compiler |
| Unmarked Luca declarations | Minimal marker noise | Names such as `function` and `test` are legal C++ identifiers and macros, so separation depends on C++ parsing and lookup |
| C++ library / template DSL | Input can be standard C++ | Recasts Luca as C++ expressions and templates; proof checking and generating namespace declarations still need separate machinery |
| Compiler fork or plugin | Deep C++ integration | Compiler and version coupling; accepting new syntax still needs a carrier or lexer/parser changes |

The recommended source-first block treats Luca text as opaque to the C++
preprocessor: C++ macros, `#include` and `#if` do not operate inside the
block. Host conditionals remain around the replacement. Preprocessing bare
Luca first can expand names such as `Bool` and `True` and removes comments.
Changing Luca's `.` terminator to `;`, or adding a `[[luca]]` annotation, does
not make an otherwise non-C++ declaration parse as C++.

A raw-string carrier such as `LUCA_MODULE(Policy, R"luca(...)luca")` protects
the payload from macro expansion and permits the preprocessor to select an
active block, provided the sentinel itself is not expanded. A fail-fast macro
definition must be disabled or rewritten during that pass. The first matching
`)luca"` ends the literal even in a Luca comment; the delimiter has C++ spelling
and length limits, so it must be chosen not to occur in the payload.

If Luca inserts code after preprocessing, the result is a preprocessed
translation unit, not a file to preprocess again indiscriminately. In the GCC
probe, a new `#include` inserted into `.ii` input is not processed as it would
be in a `.cpp` file. Runtime declarations must already be available or be
provided by a separately specified stage. GCC's `-fdirectives-only` also does
not solve this generally: it rejects `__COUNTER__` in a conditional directive
that ordinary GCC preprocessing accepts.

## How lookup could work

Keep Luca names and C++ names distinct. An explicit `cpp::` lookup prefix
allows natural access without requiring a separate import for every type, and
prevents an unresolved Luca identifier from silently binding to an unrelated
C++ declaration. An alternative is explicit imports such as `cpp import
::app::Flag as Flag`; this is more verbose but makes the foreign interface
easier to audit. Both need an independently recorded model or contract for any
executable C++ function used by Luca. The syntax decision can be made after
prototyping both forms.

Use the C++ frontend's semantic lookup at the block's source position, not a
text search or a hand-written partial C++ parser, for **automatic discovery**.
This matters even when the
selected record and function are not templates: namespaces, `using`
declarations, aliases, overloads, access control, includes, preprocessing and
compiler extensions still affect their meaning. A non-template function can
also have templated or otherwise unsupported parameter types; a non-template
record can have bases, private members, pointers, methods, templates as fields,
or nontrivial lifetime behavior. Restricting the imported interface to
non-templates does not eliminate templates from headers that the C++ frontend
must parse.

For a smaller first implementation, require the author to declare a foreign
schema in the Luca block: the C++ record name, the Luca-visible fields, and
each callable's exact C++ signature. The target compiler can check the named
members and selected overload in generated C++, so this path does not require a
general C++ AST importer. For the example, checks could include:

```cpp
static_assert(std::is_same_v<decltype(&::app::Flag::on), bool ::app::Flag::*>);
using Enabled = bool (*)(const ::app::Flag&) noexcept;
constexpr Enabled enabled_binding = static_cast<Enabled>(&::app::enabled);
```

These require `<type_traits>` in a valid global context. They establish that a
public, non-static `bool` member and the selected callable are usable under the
actual compiler's rules. The probe confirms that a static member is rejected,
but adding another field still passes. Such checks cannot by themselves prove
the imported field list complete, the type's invariants, or the function's
behavior. Treat any additional facts needed by the representation relation as
explicit assumptions or validate them through a more capable frontend. This
schema approach trades duplicated declarations for a substantially simpler
initial implementation; automatic `cpp::` discovery can be added later.

When importing a function, identify a particular declaration and its exact
parameter and result types, cv/ref qualifications, linkage and exception
specification. Have the C++ frontend resolve the intended overload, or require
an explicit signature when the call is ambiguous. Record that binding and
revalidate the generated call against it. Merely printing the function name
can let a different overload be chosen later. Use the real C++ compiler to
compile accesses and calls; do not reproduce C++ object layout by hand.

For a first record subset, support complete, non-template records with public,
non-volatile fields of supported value types and simple value/lifetime rules.
Represent the example record in Rocq as a record containing `on : bool`, and
generate member accesses and construction using the actual C++ type. Explicit
field access such as `f.on` would need a Luca grammar extension; `.` currently
terminates declarations. Define the field's semantics as reading a snapshot,
and establish when that snapshot is taken. A `const Flag&` does not guarantee
the object is immutable through other aliases, nor does it prevent data races.
Starting with by-value records makes ownership simpler; borrowed references
need explicit lifetime and non-mutation rules.

The mapping must be precise. For instance, Luca `Z` is unbounded, whereas C++
`int` is bounded and signed overflow is undefined. A practical boundary needs
machine integer types or checked conversions and explicit overflow semantics.
Reject unsupported fields and conversions rather than implicitly equating
C++ operations with Luca arithmetic. Do not assume that `struct` or
`std::is_trivially_copyable_v<T>` alone makes a type safe to model.

## Breaking the parsing cycle

There is a real circularity: C++ code after a block can use `Policy::decide`,
but a C++ frontend cannot analyze the whole file until that declaration exists.
The experiment confirms that deleting the Luca comment and parsing the file
fails; it also shows that inserting a suitable interface skeleton permits
semantic analysis. Compiler recovery may still return a partial AST on error,
but that is not a reliable interface snapshot.

A plausible staged pipeline is:

1. Lex marked comments and determine the active occurrences for the target
   configuration, without requiring inactive Luca bodies to parse. A compiler
   preprocessing survey or equivalent frontend callback could provide this,
   but must preserve include, macro and location behavior. Repeated inclusion
   under different macro states may need separate instances or an initial
   restriction.
2. Parse enough of each active Luca block to obtain a **provisional C++
   interface**. For a first slice, restrict this to signatures
   with explicitly representable C++ types and finite nullary inductives, for
   which a complete C++ enum declaration can be emitted. Full recursive and
   indexed inductives need more work.
3. Substitute those interface declarations at the block locations in an
   analysis copy. Parse the resulting translation unit using the target
   configuration. Insert or otherwise use compiler-supported lookup probes at
   each block to bind the referenced C++ declarations at that exact position.
4. Build the Luca core with the bound C++ interfaces and their logical models,
   check the Rocq obligations, and emit definitions using those same bindings.
   Reject a mismatch between the provisional and final interfaces.
5. Compile the generated C++ under the same target configuration. Preserve a
   source map, include resolution, dependency information, and the proof and
   toolchain identity associated with that generated output.

This is an architectural sketch. Our experiment uses a handwritten skeleton,
handwritten emitted code, and an AST dump; it does not implement this pipeline
or validate general C++ lookup. Types whose interface requires Luca elaboration
before a skeleton can be constructed may need an explicit declaration phase,
iteration with convergence checks, or restrictions. Do not assume that
forward-declaring an arbitrary C++ class is enough: later code may need its
size, fields or enumerators. A forward-declared scoped enum with a fixed
underlying type is only a limited case.

For the first version, require C++ declarations imported by a Luca block to be
visible before that block, and require C++ uses of the generated interface to
obey ordinary C++ declaration order. Cross-language declaration cycles need
explicit forward interfaces or generated headers. Actual runtime recursion
through C++ callbacks is a separate termination and semantics problem; a
declaration stub does not make it safe or provable.

### Frontend and configuration fidelity

Clang's AST can provide useful semantic information, but using Clang to
analyze code ultimately compiled by GCC is not automatically faithful. The
probe contains a `#if defined(__clang__)` record: Clang sees an `int` field and
GCC compiles a `bool` field with the same nominal source and language mode.
Different predefined macros, system headers, target options, extensions and
ABIs can cause further differences. The same issue applies to MSVC and
cross-compilation.

Prefer the actual target compiler's semantic interface where available. If a
different frontend is supported, document and validate that specific
frontend/target/configuration combination. Generated checks on field types,
selected signatures, sizes or alignments can catch some mismatches, but do not
prove the frontend understood all declarations, captured all fields, or modeled
function bodies correctly. A complete implementation needs a way to reject
configurations it cannot interpret faithfully, not just hope they match.

The local GCC `-fdump-lang-raw` option produces a raw internal tree. A narrow
probe walks that dump and finds the record, Boolean member and both overloads
using GCC itself. Clang's AST JSON also exposes those declarations in the same
fixture. Both are useful for feasibility research, but debug dump formats and
compiler internals need versioned adapters; this does not establish a stable
general query interface or source-position lookup. A compiler plugin or a
supported semantic API may be more suitable where available.

Checking every physical block independently of C++ preprocessing is simpler
for self-contained blocks, but a block may refer to a record or overload that
only exists in one `#if` branch. For such code, analyze and verify **the active
translation-unit configuration**, with proof artifacts
keyed to the compiler, target, flags, relevant source and dependencies. A
different configuration needs its own check. If generated source is reused
under another configuration, unchecked blocks must fail when they become
active; consistency of all other imported declarations and assumptions also
needs revalidation. Included headers can be reached multiple times with
different macro states, so physical filename alone is not an occurrence ID.

### Surveying active blocks

The small survey probe replaces two block bodies with distinct sentinels, runs
GCC's preprocessor to select the active sentinel, then translates that block
in the original conditional source. An unchecked inactive block becomes `#error`
inside its branch. The result compiles for the surveyed branch and fails if the
other becomes active. This demonstrates the idea, not a complete algorithm.

An implementation must use the target preprocessor, flags, predefined macros,
include paths, forced includes, module setup and relevant environment, and
track them and transitive dependencies as inputs to the result and proof record.
It must preserve the logical location seen by preprocessing, including `#line`,
`__LINE__`, `__FILE__`, `__BASE_FILE__`, `__INCLUDE_LEVEL__`, `__COUNTER__` and
implementation-specific facilities. The probe shows that collapsing a
multi-line block changes a following `__LINE__`; padding newlines fixes only
that fixture. A survey copy at a different path can also change quoted includes
and file macros. A compiler-specific virtual-file facility or other faithful
source substitution may be needed.

Instrumentation must not change macro state or consume predefined macros
relative to the emitted C++ at that point. Define where markers may occur and
prevent sentinel expansion or collisions. Discover blocks in included project
headers as well as the main file; the same header can be included multiple
times in one translation unit under different macro states. Per-file selection
is then insufficient. Keep unchecked blocks fail-fast if a later compile changes
branch selection, and bind the artifact to its configuration: such guards alone
do not establish that all other compiler options or assumptions still match.

## Meaning of a foreign C++ call

There are three different levels of support:

1. **Interface only.** Luca knows the C++ type and callable signature. This
   permits generation of a call but establishes no useful behavioral property.
2. **Trusted model or contract.** A Rocq `Parameter` can model `enabled` as a
   mathematical function, and explicit assumptions can describe its behavior.
   Proofs are conditional on that model and on the native implementation
   satisfying it. Report these assumptions transitively. Even an uninterpreted
   total function assumes the native call is deterministic and pure relative
   to the modeled inputs, returns a represented value and terminates under the
   stated resource boundary.
3. **Validated model.** Translate a deliberately restricted C++ subset into a
   logical model and validate or prove its correspondence to the actual C++
   implementation. A usable compiler could start with simple field reads and
   Boolean expressions. This is a separate compiler-correctness problem; the
   C++ AST, textual output, target compiler and runtime remain part of its
   trust story.

`const`, `noexcept`, and `constexpr` do not by themselves establish purity,
determinism, termination, absence of undefined behavior or equivalence between
Rocq and C++. C++ can observe or modify global state, interact through aliases,
perform I/O, throw or terminate, diverge, and invoke undefined behavior. An
effectful function must remain outside Luca's pure logic unless the language
gains a sound explicit effect and state model.

If calling effectful C++ from Luca is a requirement, a future executable
interface could expose an explicit effect or state-transition type, or mark
such calls and their transitive dependents as unverified execution-only code.
Neither should silently behave as a pure logical function in proofs. A useful
proof story for effects would need an explicit model of state, observations,
failures and the native implementation's conformance to that model.

When a proof depends on the behavior of a native definition, the checked
artifact must also identify the implementation actually linked or loaded,
not just a source declaration. Link-time replacement, shared-library updates
and interposition can change the function behind an otherwise unchanged
signature. Artifact identity helps associate a check with a build; it is not
itself evidence that the implementation satisfies its model.

The probe checks a Rocq theorem about `decide` with `enabled` as a `Parameter`;
`Print Assumptions` reports `enabled`. A handwritten C++ counterpart satisfies
the corresponding observation when `enabled` reads the field, but fails when
the identically typed function toggles a static Boolean. Replacing the Rocq
parameter with a field-read definition makes the theorem closed, but does not
prove that this definition matches either C++ body. This is direct evidence
that signature discovery and proof checking do not establish native behavior.

## Exposing Luca data to C++

Nullary non-indexed inductives can reasonably become `enum class` types with
stable constructor names. For payload constructors, a tagged union or
`std::variant`-based wrapper is possible, but the C++ API must specify
construction, matching, ownership, invalid states and ABI. Recursive
inductives additionally need a justified ownership and allocation strategy.
Indexed inductives require a representation relation: validate external
inputs or derive indices from the representation before generated code relies
on them. Proof erasure does not make invalid native values impossible.

Generated headers and repeated inclusion need C++ linkage and ODR rules;
private helpers, exported names, macro collisions and ABI changes need stable
policies. The host can use Luca functions through their generated C++ API, but
Rocq proofs about those functions do not automatically verify their callers.
This is independent of whether Luca blocks use comments.

Give each block a stable explicit C++ namespace and a Rocq/cache identity that
also includes a stable project or module identity. Blocks with the same label
in different files or scopes must not accidentally become the same Rocq module.
Define whether multiple blocks can contribute to a single Luca module before
allowing cross-block proofs. Reopening a generated namespace from handwritten
C++ should initially be unsupported unless the name and lookup rules account
for it.

Nested C++ namespaces create an emitter problem: the existing prototype uses
fully qualified generated names such as `::Generated::flip`, but
`::Policy::decide` would be wrong inside `namespace app`. A lexical extractor
cannot safely infer the complete namespace path from arbitrary C++. Either
constrain placement enough to know the path, or design and test capture-safe
relative references inside an exclusively owned generated namespace, including
shadowing, overload lookup and argument-dependent lookup.

Public C++ names must be deterministic across translation units. Luca permits
names such as `class`; use an explicit stable export spelling or reject such an
export while retaining independent internal names. Macros expand even after
`::`. In-place `#ifdef`/`#error` guards can detect an active macro at the
insertion point, but do not protect later call sites or internal references
unless the policy covers them too. A macro environment must not silently change
an ABI name.

Mixed headers need correctly designed inline definitions or a declaration and
implementation split, and configurations must not silently produce
inconsistent definitions. The probe links translation units with different
token sequences for an inline definition without a diagnostic. That program
violates the ODR; its observed result is not portable. Postpone arbitrary
blocks inside classes, functions, templates and C++20 module purviews until
their scope and linkage rules are defined. A runtime `#include` cannot simply
be inserted inside an arbitrary namespace or module declaration.

The output is ordinary C++, potentially with runtime header or library
dependencies. If “pure C++” requires no nonstandard library dependencies,
that is an additional backend requirement: the research C++ emitter uses GMP
for Luca's unbounded integers.

## Build and diagnostics

Translate mixed source and headers before the target C++ compiler sees them,
tracking transitive dependencies, configurations, generated files and parallel
builds. Otherwise an `#include` can expose untranslated Luca. Preserve each
output's relationship to its source, toolchain and configuration.

Relocating a generated file changes the search for `#include "..."`: GCC
searches the physical including file's directory first, and `#line` does not
restore the original directory. `-iquote` fixes the isolated probe, but is not
universal: the generated directory is still searched first, and nested includes,
shadowing, `#include_next`, file macros and other compilers need care. An
overlay or a rigorously designed generated tree may be preferable.

Map extracted Luca byte ranges back to the original host file, compose that
with the Luca-to-Rocq map, and map generated C++ back to Luca. `#line` can help
compiler line diagnostics but cannot encode arbitrary column mappings, preserve
all preprocessor semantics or replace a source map. Respect pre-existing
`#line` directives and escape filenames.

Record the checked core snapshot, generated Rocq, toolchain and assumptions;
generate C++ from that same snapshot and bind the artifacts to the
configuration. Rocq acceptance checks the emitted proof, not the faithfulness
of the Luca frontend, proof erasure, native emitter or C++ runtime. See
[0011](0011-core-ir-rocq-cpp.md), [0012](0012-current-ir-rocq-cpp.md), and
[0013](0013-rocq-checking-diagnostics.md).

## Evidence and limits

Run these probes with a built Luca and active Rocq:

```sh
python3 research/experiments/mixed-source-embedding/probe.py
python3 research/experiments/cpp-interop-comments/probe.py
```

GCC 16.2.1 compiled and ran the C++ examples; Clang 23.1.8 was used only for
AST inspection; Rocq 9.3.1 checked the logical models and a real Luca theorem.
The first probe covers raw-string selection and delimiter collisions, bare
macro expansion, a configuration survey and stale-branch guard, `__LINE__`,
`-fdirectives-only`, relative-include lookup, generated-name macros, late
includes in preprocessed input, and an ODR violation that links without a
diagnostic. The second covers the comment and line-spliced delimiters, the
untranslated proof guard, re2c marker recognition inside a raw string, GCC and
Clang AST discovery, explicit-schema checks, the Clang/GCC configuration
mismatch, and the pure versus stateful foreign-function models.

The experiment's `foreign` syntax, interface skeleton, C++ implementation and
Rocq models are handwritten. It does not implement a mixed-source compiler,
validate an actual native function body, establish a verified C++ backend, or
cover Windows, MSVC, templates, C++ modules, concurrent mutation or the full
C++ grammar. Network access was unavailable during this research; the Clang
AST JSON dump is evidence of a local tool capability, not a promise of a stable
cross-version importer API.

Local GCC documentation's “Search Path” and “Invocation” sections describe
include lookup and preprocessing options. For follow-up, relevant references
are the C++ working draft sections on
[translation phases](https://eel.is/c++draft/lex.phases),
[raw string literals](https://eel.is/c++draft/lex.string),
[macro replacement](https://eel.is/c++draft/cpp.replace),
[`#include`](https://eel.is/c++draft/cpp.include), and
[`#line`](https://eel.is/c++draft/cpp.line), plus GCC's
[search path](https://gcc.gnu.org/onlinedocs/cpp/Search-Path.html) and
[preprocessor options](https://gcc.gnu.org/onlinedocs/gcc/Preprocessor-Options.html).
Online standard wording was not checked during this research.

Open decisions include marker syntax and editor support, header and module
scope, configuration and incremental builds, export names and data
representations, and which native interactions belong within the verified
boundary.
