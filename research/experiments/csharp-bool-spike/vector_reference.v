(* Handwritten Rocq reference for the planned dependent slice.
   This is independent of the C# spike and has no C++ translation. *)
Inductive vec : nat -> Type :=
| vnil : vec 0
| vcons : forall n, bool -> vec n -> vec (S n).
Arguments vcons {n} _ _.

Fixpoint flip_vec n (xs : vec n) : vec n :=
  match xs in vec k return vec k with
  | vnil => vnil
  | vcons b tail => vcons (negb b) (flip_vec _ tail)
  end.

Theorem flip_vec_twice : forall n (xs : vec n), flip_vec n (flip_vec n xs) = xs.
Proof.
  intros n xs. induction xs as [| n b tail IH].
  - reflexivity.
  - simpl. destruct b; simpl; now rewrite IH.
Qed.
Print Assumptions flip_vec_twice.
