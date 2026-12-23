From Stdlib Require Import Arith.PeanoNat.

Definition zero_left_by_conversion (n : nat) : Nat.add 0 n = n := eq_refl.
Definition one_left_by_conversion (n : nat) : Nat.add 1 n = S n := eq_refl.
Fail Definition zero_right_by_conversion (n : nat) : Nat.add n 0 = n := eq_refl.
Definition zero_right_by_proof (n : nat) : Nat.add n 0 = n := Nat.add_0_r n.

Print Assumptions zero_left_by_conversion.
Print Assumptions one_left_by_conversion.
Print Assumptions zero_right_by_proof.
