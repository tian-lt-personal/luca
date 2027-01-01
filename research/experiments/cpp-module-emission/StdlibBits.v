From Stdlib Require Import ZArith Zmod.Bits Lia.
Open Scope Z_scope.

Definition I32 := bits 32.
Definition I64 := bits 64.
Definition i32 (z : Z) : I32 := bits.of_Z 32 z.
Definition i64 (z : Z) : I64 := bits.of_Z 64 z.
Definition add32 (a b : I32) : I32 := Zmod.add a b.

Lemma signed_range32 (x : I32) : -2147483648 <= Zmod.signed x < 2147483648.
Proof. apply (bits.signed_range' x); lia. Qed.

Lemma add32_in_range (a b : I32)
    (range : -2147483648 <= Zmod.signed a + Zmod.signed b < 2147483648) :
    Zmod.signed (add32 a b) = Zmod.signed a + Zmod.signed b.
Proof.
  unfold add32.
  rewrite bits.signed_add.
  apply Z.smod_small.
  change (-4294967296 <= 2 * (Zmod.signed a + Zmod.signed b) - 0 < 4294967296).
  lia.
Qed.

Example wrap32 : Zmod.signed (add32 (i32 2147483647) (i32 1)) = -2147483648.
Proof. vm_compute. reflexivity. Qed.

Example wrap64 : Zmod.signed (Zmod.add (i64 9223372036854775807) (i64 1)) = -9223372036854775808.
Proof. vm_compute. reflexivity. Qed.

Example literal_wrap : Zmod.signed (i32 2147483648) = -2147483648.
Proof. vm_compute. reflexivity. Qed.

Example signed_quot : Zmod.signed (Zmod.squot (i32 (-7)) (i32 3)) = -2.
Proof. vm_compute. reflexivity. Qed.

Example signed_rem : Zmod.signed (Zmod.srem (i32 (-7)) (i32 3)) = -1.
Proof. vm_compute. reflexivity. Qed.

Example div_zero : Zmod.signed (Zmod.squot (i32 7) (i32 0)) = -1.
Proof. vm_compute. reflexivity. Qed.

Example rem_zero : Zmod.signed (Zmod.srem (i32 7) (i32 0)) = 7.
Proof. vm_compute. reflexivity. Qed.

Example div_overflow :
    Zmod.signed (Zmod.squot (i64 (-9223372036854775808)) (i64 (-1))) = -9223372036854775808.
Proof. vm_compute. reflexivity. Qed.

Example rem_overflow : Zmod.signed (Zmod.srem (i64 (-9223372036854775808)) (i64 (-1))) = 0.
Proof. vm_compute. reflexivity. Qed.

Print Assumptions signed_range32.
Print Assumptions add32_in_range.
Print Assumptions bits.signed_range'.
Print Assumptions bits.signed_add.
Print Assumptions bits.signed_mul.
Print Assumptions bits.signed_squot.
