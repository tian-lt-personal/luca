From Stdlib Require Import Uint63.
From Corelib Require Import PrimStringAxioms.

(* These exported facts use the library's explicit specifications as assumptions. *)
Definition word_add_spec := Uint63Axioms.add_spec.
Definition word_add_comm := Uint63.add_comm.
Definition primitive_string_length_spec := PrimStringAxioms.length_spec.

Print Assumptions word_add_spec.
Print Assumptions word_add_comm.
Print Assumptions primitive_string_length_spec.
