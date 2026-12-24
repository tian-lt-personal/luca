# Rocq emission

`emit_v` emits a candidate module from `ir::lower`; it does not verify it.
Rocq must check types, proofs, positivity and recursion, and may infer unresolved
universes and match motives. Rocq acceptance does not prove that emission
preserves IR semantics. Theorems must have sort `Prop`; tests are Boolean
definitions and must be checked separately for `True`. `emit_cpp` is only a
declaration. The planned C++ backend emits from the LUCA IR; Rocq checking does
not verify that backend.

The emitter rejects unresolved numeric types, explicit universe levels,
contexts and instances, and references to constructors while their inductive is
being declared. Preserve these failures until their semantics can be emitted;
do not silently discard the corresponding IR information. Recorded match
parameters and indices, and unary numeric types, are enforced in Rocq output.
Opaque definitions must stay opaque to conversion.

Names are allocated by IR identity. Reserve legal source globals before
choosing fallback names, qualify references, and protect the unqualified
self-reference of the inductive or recursive definition being declared.
Pattern fields and indices use `(_ as name)`: a bare name such as `true` or
`O` may otherwise be parsed as a constructor. Elimination schemes are enabled.
The core reserves `_ind`, `_rec`, `_rect`, and `_sind` names for each user
inductive; those names are not yet LUCA globals. Rocq 9.3 also generates
`_sind`. Target-name fallbacks must avoid source globals and generated schemes.

Rocq identifiers and library paths depend on the version and imports; the
emitter has been exercised with Rocq 9.3.1.
