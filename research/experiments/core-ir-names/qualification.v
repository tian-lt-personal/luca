(* Rocq does not install a definition under its module path until it closes. *)
Module Pending.
Fail Inductive item : Type := mk : Pending.item.
Inductive item : Type := mk : item.

Fail Fixpoint walk (n : nat) : nat :=
  match n with 0 => 0 | S p => S (Pending.walk p) end.
Fixpoint walk (n : nat) : nat :=
  match n with 0 => 0 | S p => S (walk p) end.
End Pending.

Print Assumptions Pending.walk.
