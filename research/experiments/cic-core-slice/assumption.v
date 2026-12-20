Axiom assumed : forall P : Prop, P.

Definition indirect (P : Prop) : P := assumed P.

Print Assumptions indirect.
