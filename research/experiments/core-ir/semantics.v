(* Separate Rocq probes: these are not generated from LUCA. *)
Theorem theorem_can_return_data : bool.
Proof. exact true. Qed.

Definition proof_transparent : True := I.
Theorem proof_opaque : True. Proof. exact I. Qed.
Definition transparent_convertible : proof_transparent = I := eq_refl.
Fail Definition opaque_convertible : proof_opaque = I := eq_refl.

Definition transport {A : Type} (P : A -> Type) {x y : A}
    (e : x = y) (value : P x) : P y :=
  match e in _ = z return P z with eq_refl => value end.

Inductive Choice : Prop := left_choice | right_choice.
Fail Definition inspect_choice (p : Choice) : bool :=
  match p with left_choice => false | right_choice => true end.

Monomorphic Universe u.
Fail Definition type_in_itself : Type@{u} := Type@{u}.

Print Assumptions theorem_can_return_data.
Print Assumptions transport.
