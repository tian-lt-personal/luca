# C++ emission for a Luca module

Research updated: 2027-01-02. This is a design investigation, not a production
backend or a proof of compiler correctness. The current compiler parses and
resolves Luca, emits Rocq, and checks the generated file; `emit_cpp` is declared
but not implemented. [0015](0015-cpp-interop-comments.md) considers how a Luca
module might be embedded in C++. This note concerns the module's native code
and its interface, independent of the source carrier.

## Recommendation

Use a separate **runtime lowering pass** followed by a C++ source printer. Start
with a statically represented, first-order subset, and reject unsupported
constructs with source locations. Associate deployable C++ with the exact
candidate module and generated Rocq file that passed checking. Extend the
subset as the compiler gains the type, relevance, and representation
information needed for each extension.

```text
Luca source -> resolved candidate -> Rocq source -> Rocq check, including tests
                      |
                      +-> subset/relevance validation -> runtime IR -> C++
```

The check and the native lowering must use the same owned snapshot, not two
independently reparsed sources. A successful Rocq check establishes properties
of the **emitted Rocq definitions**. It does not establish the correctness of
the Luca-to-Rocq printer, the native lowering, the C++ printer or the runtime.
Association of artifacts prevents accidental mixing; it is not a proof of
correspondence.

Do not make a complete dependent type checker a prerequisite for the first
useful backend. An intentionally restricted subset can rely on Rocq to reject
ill-typed programs while a conservative native validator checks the structural
facts its own translation requires. It must reject missing or ambiguous facts,
not guess at them. This is still a trusted translation, and Rocq acceptance
alone does not validate the IR metadata or the validator. More general
erasure will need an elaborated core or a reliable, versioned way to obtain
and relate Rocq's elaborated terms to the Luca module.

## Approaches compared

| Approach | Strength | Limitation |
| --- | --- | --- |
| Print C++ directly from the parser or current candidate | Smallest first experiment. | The candidate is not fully typed; syntax and declaration roles do not identify all proofs or all required runtime types. Ad hoc printing makes unsupported cases easy to miscompile. |
| Validated runtime IR, typed C++ representations | Explicit erasure, types, evaluation and boundaries; readable C++ APIs; errors can identify the unsupported source construct. | The first subset is deliberately smaller than Luca; a representation and a correctness argument are needed for each extension. |
| Universal tagged runtime value | Can represent a wider range of data with a small emitter; useful as an experimental interpreter-like target. | Less idiomatic and potentially expensive; native type and index invariants require explicit checks; it still needs sound erasure and a semantics. |
| Extract Rocq to another language and bridge to C++ | Reuses an existing extraction implementation for Rocq-checked terms. | Does not generate a natural C++ interface and introduces another runtime and compiler. This Rocq installation extracts to OCaml in the probe; its output uses `Obj.magic` for dependent examples. Extraction does not verify Luca's printer or a subsequent C++ bridge. |

Keep the tagged-value experiment as evidence and a differential reference, not
as the default public ABI. Typed representations are a better starting point
for the intended C++ interoperability. They do not by themselves make the
compiler verified or cover the full dependent language. Measure allocation,
copying, compile time and runtime before choosing representations for larger
programs.

## A concrete first slice

Begin with `Bool` and nonempty, non-indexed inductives with nullary constructors;
first-order functions over these types; fully applied named calls; `let`;
exhaustive matches; tests; and separately checked proof-only declarations.
Reject recursion initially, then add it with an explicit representation for
recursive inductives and any runtime natural-number values.
Reject runtime `Type` values, function values, partial application, indexed or
payload inductives, proof elimination into data, and unknown or unresolved
runtime types. These are limitations of this backend, not claims that the
source program is invalid. A proof can still refer to supported executable
definitions: its Rocq body need not be expressible in the runtime subset.

For example, a nullary sum and a match can have a small native interface:

```luca
inductive Decision : Type { Deny; Allow; }.
function decide(b: Bool) -> Decision =
  match b { False => Deny; True => Allow; }.
function permitted(d: Decision) -> Bool =
  match d { Deny => False; Allow => True; }.
```

One possible C++ lowering is:

```cpp
namespace policy {
enum class Decision : unsigned char { Deny, Allow };

Decision decide(bool b) { return b ? Decision::Allow : Decision::Deny; }
bool permitted(Decision d) {
  switch (d) {
    case Decision::Deny: return false;
    case Decision::Allow: return true;
  }
  throw std::invalid_argument{"invalid Decision"};
}
}
```

The actual generated file must include the required header. The fallback is
necessary at a public boundary: C++ can construct `static_cast<Decision>(2)`
even though there is no corresponding Luca value. Another valid design is a
wrapper that prevents invalid construction. State the chosen invalid-input
behavior; do not put an unreachable assertion after the switch and assume
foreign callers respect the invariant.

The subset validator should inspect all definitions selected for emission and
their reachable runtime dependencies. With no explicit export mechanism, do not
silently omit a source function merely because this backend cannot compile it.
Distinguish proof-only definitions using their *result sort*, not their source
keyword. A function declaration may return a proposition, and a data
constructor may carry a proof. The current IR's optional term types, universe
instances and match motives are often unresolved. For the first slice, accept
only forms for which the needed representation and call arity can be determined
conservatively from explicit declarations and known builtins; reject the rest.
The validator should independently check every field it relies on, including
branch families, arities and typed locals, rather than assume Rocq's successful
elaboration populated the candidate IR.

The runtime IR can initially be small: typed functions and parameters, local
bindings, constants, direct calls, primitive operations, constructor tags and
cases, with source ranges and original IDs. Carry an explicit representation
for each retained source value. Lower `let` and cases to blocks and temporaries,
and print C++ from this IR rather than making the printer infer source-language
semantics. Source nullary definitions are referenced by name; emitting them as
zero-argument C++ functions avoids introducing global initialization order.
Translate a fully applied source call using its resolved global identity and
arity, including nested applications when validated; reject escaping partial
applications until function values exist.

For this slice, a limited type-directed walk is enough to determine the native
types without filling every `term.type` in the existing IR:

1. Build signatures from explicit direct references to `Bool` and supported
   enum families. Classify an explicitly recognized proposition result as
   proof-only; reject aliases or other result types whose status is unknown.
2. Check each runtime body against its declared result. A local reference gets
   its type from the current binder environment. A constructor gets its enum
   type from its family. A direct call must have the declared arity, and each
   argument is checked against its corresponding parameter type. Check a
   `let` initializer against its annotation before extending the environment.
3. For a match, require a supported scrutinee family and exactly its
   constructors, with no fields. Check each branch against the expected result
   type. An omitted motive need not be reconstructed if these restrictions
   establish the runtime representation; reject an explicit motive the subset
   cannot classify. Check tests as closed Boolean expressions.

This walk is a conservative recognizer and native type assignment, not a
general CIC elaborator. Rocq must still check the emitted program, and the
implementation must test that the accepted IR and its Rocq representation
correspond. To prevent invalid native enum values from flowing through a
function that does not itself match on them, validate every external entry
point or use an invariant-preserving wrapper.

## Types, proofs and indexed data

Erasure is based on checked *use*, not spelling:

- A declaration written `function proof() -> Flag` can be proof-valued if
  `Flag : Prop`. A `Holder : Type` constructor can contain a `Flag` proof
  field. Erasing only declarations marked `theorem` would miss both cases.
- A `Type`-valued parameter may become a C++ template parameter when its use
  is parametric, but not every source type is a static C++ type. Luca accepts
  `Choice(b)`, which is `Nat` for `False` and `Bool` for `True`, and a function
  `pick(b) -> Choice(b)`. A runtime `b` cannot select one ordinary static C++
  return type. A closed special case could use a tagged union; general computed
  types and existential `Pack(A: Type, x: A)` need a broader representation.
- Rocq accepts equality elimination into data: the probe's `cast` matches a
  proof `Eq(Type, A, B)` and returns an `A` as `B`. Forbid such eliminations in
  the initial runtime subset. Supporting them later requires a justified
  representation and erasure rule, not simply deleting the match and casting
  arbitrary native objects.
- An index is not automatically a proof. For `Vec(A, n)`, a function can
  return `n` as a `Nat`. A native API accepting an independent `n` and vector
  must validate their relationship, or derive `n` from the vector and make the
  changed API explicit. Constructor fields may also be observable. General
  dependent indices need their own representation relation; do not assume
  every relation has a cheap or available runtime validator.

For ordinary payload sums, consider a wrapper over `std::variant`; for recursive
data, use an explicit immutable ownership scheme such as boxed nodes, with
defined copying, destruction and allocation behavior. A generic
`std::variant` can become valueless if an operation throws, and external
construction can violate invariants unless the wrapper controls it. Do not
expose a public variant and then assume it is always a valid source value.
Polymorphic templates, existential packages, closure conversion and recursive
data each need separate design and tests before acceptance.

## Evaluation, arithmetic and resource limits

Specify a strict runtime evaluation order in the lowering and emit temporaries
where needed. C++ does not specify a left-to-right order for ordinary function
arguments. Pure, terminating Luca computations have the same mathematical
result under different orders, but native allocation, exceptions and resource
use can make the choice observable. A lambda returned from a function must own
its captured values or otherwise have a proved lifetime; an immediately
invoked lambda may borrow locals only while they remain alive. Treat escaping
closures as unsupported until that representation exists.

### Bounded integers

For executable signed arithmetic, introduce explicit Luca types such as `I32`
and `I64`, modeled as bounded integers in Rocq and represented by
`std::int32_t` and `std::int64_t` in C++. Do not introduce a GMP dependency or
an arbitrary-precision signed runtime for generated C++. The exact-width C++
typedefs are optional in the standard, so the backend should require and check
their availability on supported targets.

The existing [grammar](../src/luca.ebnf) instead defines unbounded `Nat` and
`Z`, with natural subtraction saturating, signed division truncating toward
zero, division by zero returning zero, and remainder by zero returning the
dividend. `I32` and `I64` are a proposed language change; silently mapping
current `Z` to either would change accepted values and arithmetic. For the
first native backend, reject runtime `Z` and any runtime `Nat` whose unbounded
behavior has no supported representation. They can still occur in Rocq-only
proofs or types if a justified erasure removes all their runtime uses. A
runtime-dependent index, returned `Nat`, or structural recursion over `Nat`
cannot simply be erased. A later design could add bounded natural types or a
proven bound and checked native boundary, but neither changes existing `Nat`
semantics automatically.

Rocq's standard library already provides a suitable fixed-width **word**
model. In Rocq 9.3.1, `Stdlib.Zmod.Bits` defines `bits n` as `Zmod (2^n)`;
it provides `bits 32` and `bits 64`, signed and unsigned interpretations,
arithmetic, signed quotient and remainder, shifts, bitwise operations and
proofs about those operations. Its logical representation is a reduced `Z`
with an invariant proof, not an array of booleans. `Zmod.signed` interprets
the same word in the signed range, so Luca would still need distinct signed
and unsigned identities if the language exposes both.

```rocq
From Stdlib Require Import ZArith Zmod.Bits.
Open Scope Z_scope.
Definition I32 := bits 32.
Definition I64 := bits 64.
```

Consider this standard-library model first, with a Luca wrapper for the
desired arithmetic policy. Its `add`, `sub`, `mul` and `bits.of_Z` wrap modulo
the word width. `Zmod.squot` truncates toward zero but returns `-1` for a zero
divisor; `Zmod.srem` returns the dividend for a zero divisor. Signed `min / -1`
wraps to `min`, and its remainder is zero. These choices differ from the
checked model below and from the existing Luca `Z` division-by-zero rule.
Checked or proof-preconditioned operations can still use `bits n` values,
but need range and divisor checks or proofs instead of exposing these raw
operations without qualification. Check an out-of-range input before calling
`bits.of_Z` if it must be rejected instead of wrapped.

The earlier prototype uses a different Rocq subtype of mathematical `Z`:

```text
I32 = { z : Z | -2^31 <= z < 2^31 }
I64 = { z : Z | -2^63 <= z < 2^63 }
```

In both models, `Z` is used inside Rocq, not as a generated C++ value or
dependency. Rocq 9.3.1's *primitive* `PrimInt63.int` is a different facility:
it has 63 bits, so it is neither of these C++ types. A 32-bit encoding in that
primitive would need masking and a 64-bit encoding more than one word.
Primitive and library assumptions require auditing. Compare the standard
word model and the subtype's proof ergonomics and performance on real
specifications; do not assume the modular operations already implement a
checked policy.

One local proof-performance probe illustrates that qualification. In Rocq
9.3.1, `vm_compute` on `try_signed half32 2147483648 = None`, whose option
element type contains the dependent bound predicate, did not finish within
five seconds. Projecting the option to `option Z` before evaluating finished
in under a second. This is a single formulation, not a benchmark or evidence
that bounded integers are impractical; proof APIs and tactics can affect cost.

Rocq does not automatically turn either logical model into a C++ integer. The
native lowering must recognize the bounded type and operations by identity and
map them to native values and operations. The local OCaml extraction probes
erase the range proofs but retain Rocq's `Z` representation for both models;
they do not emit `std::int32_t` or `std::int64_t`. A custom C++ mapping and its
correspondence are part of the trusted backend.

The integer representation does not settle overflow and division semantics:

| Policy | Result and tradeoff |
| --- | --- |
| Proof preconditions | Operations return an integer and may use ordinary signed C++ when the required range and divisor conditions hold. The source language must express or discharge the obligations; foreign entry points must enforce them. |
| Checked arithmetic | Operations return an option or explicit error when the result is not representable or the divisor is invalid. This works for arbitrary native inputs but changes the result type and requires checks. |
| Wrapping arithmetic | Operations return an integer with defined modulo behavior. This gives a total fixed-width operation but changes mathematical identities and needs unsigned-based lowering. Division and remainder still need separate edge-case rules. |

Recommend proof-preconditioned operations for direct signed C++ arithmetic,
plus checked operations when a caller cannot establish the precondition. Give
wrapping operations distinct names or types if they are needed. As another
possible total policy, division by zero could return zero, remainder by zero
could return the dividend as current `Z` does, and `min / -1` could wrap to
`min` with remainder zero; every case must still be guarded in C++. The choice
of default operators, overflow behavior and division-by-zero behavior remains
open; do not inherit the existing `Z` rules or C++ undefined behavior by
accident.

| Operation | Checked model explored here | Safe C++ lowering |
| --- | --- | --- |
| Addition, subtraction, multiplication | Return no value if the mathematical result is outside the type's range. | Check bounds without overflowing before performing the signed operation, or use it after a checked/proved precondition. |
| Division and remainder | Truncate toward zero; return no value for zero divisors and for `min / -1` or `min % -1`. | Guard both cases before using `/` or `%`. The mathematical remainder in the latter case is zero, but this model deliberately treats both operations as failures. |
| Explicit wrapping add/subtract/multiply | Reduce modulo `2^width`, then interpret the result as signed. | Use unsigned operations and an explicit conversion to the signed result; never rely on signed overflow. |

The probe models checked operations with `option` and wrapping operations
separately. These are candidate semantics, not an implementation or an
approved change to Luca. An alternative is to reject overflowing programs
through proof obligations, with no `option` in the source result. That produces
simple signed C++ only where the proof's precondition holds. In particular,
erasing a proof parameter makes the generated function callable by C++ without
that proof: external entry points must validate the corresponding predicate or
otherwise enforce it, and report failures consistently. A checked wrapper can
then call a private preconditioned implementation. Do not compute the possibly
overflowing expression while checking its precondition.

For explicit wrapping, signed-to-unsigned conversion and unsigned arithmetic
are defined modulo the unsigned range. In C++23, conversion back to a signed
type selects the congruent value modulo `2^width`. The probe first promotes
operands to `std::uintmax_t`, then truncates to the corresponding unsigned
width before the signed conversion; this also avoids integer promotions making
an intermediate signed multiplication overflow. Any production lowering must
validate those assumptions for its supported target types. Shifts, bitwise
operations and narrowing conversions need their own specified edge cases.

Resolve a decimal literal by its expected bounded type and diagnose
out-of-range values before narrowing. Handle the minimum value specially:
`-9223372036854775808` is valid as an `I64`, even though its positive magnitude
does not fit in `I64`. A C++ emitter can use
`std::numeric_limits<std::int64_t>::min()` rather than form an out-of-range
positive decimal literal and negate it. Numeric type resolution in the
current IR only knows `Nat` and `Z`; bounded types and operation identities
would need explicit frontend and IR support.

State that native execution is conditional on adequate memory and stack, and
define how allocation failure and other exceptions cross the public API. Rocq's
termination check is not a bound on native stack or execution time. Pure
mathematical values must not accidentally gain mutable shared aliases, dangling
references, signed-overflow undefined behavior or data races in their C++
representation.

## Module and C++ boundary

Initially generate a declaration header and implementation file in a configured
module namespace, with private runtime helpers and explicit exported functions.
This avoids requiring every consumer to compile the implementation and gives
ordinary linkage rules. Generic templates or an embedded single-file mode may
need inline definitions; define those separately. Neither a namespace nor
qualification protects a name from C++ macros. Give public names stable,
deterministic spellings independent of allocation-order IR IDs, reject or
explicitly rename C++ keywords and reserved identifiers, and detect active
macro conflicts in the actual target configuration. A macro introduced by a
consumer after the header also needs an API policy; silently changing an export
name in different translation units is not an ABI policy. See
[0015](0015-cpp-interop-comments.md) for the additional placement, lookup,
header, ODR and configuration issues of embedded modules.

Use internal IDs for bindings and target-specific fresh names for local
variables and helpers. Preserve source ranges through runtime lowering for
diagnostics and a source map. Generated includes must be at a valid file scope,
not inserted blindly into a surrounding namespace. Record the input, generated
Rocq, native output, compiler/runtime configuration and trusted foreign models
as applicable. Foreign calls need an explicit logical model or a visibly
conditional assumption; C++ signatures alone do not establish purity or the
behavior used in a proof.

The current CLI's `run` discards the IR after producing a Rocq string. A
verification-gated C++ path needs an owner whose source storage and IR stay
alive through both outputs and whose successful check is tied to that exact
snapshot. The existing `emit_cpp(core_module)` signature cannot by itself
express a successful Rocq check: either treat it as producing unverified
candidate text, or put the gate in an orchestrator with an appropriate
validated-input contract. Do not label a Rocq-accepted candidate a fully
checked Luca core while inferred types and universes have not been imported.

## Suggested implementation order and verification

1. Define the supported grammar and native representation contract, then build
   a validator and runtime IR for the Boolean/enum slice above. Integrate a
   Rocq gate using one snapshot. Diagnose every unsupported form instead of
   falling back to a guessed C++ type.
2. Test the printer and validator at the library level, including source-name
   collisions, shadowing, zero-argument definitions, direct calls, branch
   selection, proof-only declarations, unsupported higher-order and dependent
   forms, and invalid C++ enum inputs. Compile generated code as a separate
   test artifact; project guidance excludes CLI integration tests.
3. Specify bounded signed types and their overflow and division rules, then
   add their Rocq models and native lowering with independent boundary tests.
   Keep runtime uses of current unbounded `Nat`/`Z` unsupported until there is
   an explicit compatible design. Then consider payload and recursive
   inductives, polymorphism, indexed families and closures, in that order only
   when their contracts and use cases justify them.
4. Differentially execute generated Rocq and actual generated C++ on the same
   source programs, with independent expected results. Include bad proof,
   type, recursion and index cases, and mutate only C++ to ensure the native
   checks can detect a backend fault. Such checks provide evidence, not a
   proof. A stronger future goal is a verified erasure/translation or a
   validator covering the emitted C++, runtime and representation relation.

The public contract and the verification gate are prerequisites for claiming a
native artifact corresponds to a checked program. They do not remove the need
to state the compiler and toolchain as trusted components.

## Evidence and reproducibility

The new [probe](experiments/cpp-module-emission/probe.py) uses the production
Luca frontend and Rocq 9.3.1. It confirms that the dependent `Choice`,
higher-order functions and partial applications, a proof-valued `function`
and proof field, equality transport, and existential constructor are accepted.
An ill-typed function lowers to IR but fails Rocq; a false Luca `test` also
fails the current Rocq gate. The installed OCaml extractor uses `Obj.magic`
for the dependent result and equality transport and erases the proof field.
The handwritten C++ portion checks invalid enum and vector-index inputs. It is
not generated C++ and does not establish a native backend.

```sh
python3 research/experiments/cpp-module-emission/probe.py
```

It requires a built `src/b_/dev/cli/luca`, Rocq, GCC and Python. Set `LUCA_BIN`
to use another built executable and `CXX` to select the C++ compiler. Only GCC
16.2.1 was used for local native checks.

The separate [bounded-integer probe](experiments/cpp-module-emission/bounded.py)
compares a bounded Rocq model, handwritten C++ using exact-width types, and an
independent Python oracle. Rocq checked and rechecked 3,384 arithmetic
observations and six out-of-range inputs. The C++ probe agreed on 534,416
observations, including all 8-bit operand pairs and boundary and sampled
32- and 64-bit inputs, with GCC's undefined-behavior traps enabled. The Rocq
wrap-range lemma is closed under the global context. The `guarded_add`
extraction illustrates that erasing a proof does not enforce its precondition
at a foreign entry point. Run it with:

```sh
python3 research/experiments/cpp-module-emission/bounded.py
```

The [standard-library probe](experiments/cpp-module-emission/StdlibBits.v)
checks 32- and 64-bit wrapping, signed division and remainder edge cases, and
two general properties. Its proofs and four selected standard-library lemmas
report `Closed under the global context` on Rocq 9.3.1. The standard library
provides these lemmas; this does not establish the correctness of a native
mapping. To run the probe without creating build artifacts in the workspace:

```sh
mkdir -p /tmp/luca-stdlib-bits
cp research/experiments/cpp-module-emission/StdlibBits.v /tmp/luca-stdlib-bits/
(cd /tmp/luca-stdlib-bits && rocq compile -q StdlibBits.v && rocq check -silent StdlibBits)
```

The [older prototype](experiments/current-ir-backends/) emits both targets from
the candidate IR and is useful prior evidence. Its runner no longer builds
unchanged: it refers to `ir::module`, now named `ir::core_module`. In a
temporary copy, changing that type name and recompiling its driver against the
current library allowed its existing verifier to run: Rocq and C++ agreed with
an oracle on 696 observations, including 127 Boolean vectors; its boundary
probe also showed an inconsistent vector/index pair accepted by the native
interface. That historical prototype uses GMP; it is not the recommended
runtime. This used the research driver's Rocq emitter, not the production
emitter, and did not prove either translation correct. No old research files
were modified.

The probes do not compare logical representations on performance or
portability, implement the proposed runtime IR, establish general proof
erasure, or validate the textual C++ translation. Those remain open work.
