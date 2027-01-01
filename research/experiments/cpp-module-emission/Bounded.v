From Stdlib Require Import ZArith Lia.
Open Scope Z_scope.

Definition signed (half : Z) := { value : Z | -half <= value < half }.

Definition try_signed (half value : Z) : option (signed half).
Proof.
  destruct (Z_le_dec (-half) value) as [lower | lower].
  - destruct (Z_lt_dec value half) as [upper | upper].
    + exact (Some (exist _ value (conj lower upper))).
    + exact None.
  - exact None.
Defined.

Definition wrap (half value : Z) : Z :=
  (value + half) mod (2 * half) - half.

Lemma wrap_bounds half value : 0 < half -> -half <= wrap half value < half.
Proof.
  intros positive.
  unfold wrap.
  pose proof (Z.mod_pos_bound (value + half) (2 * half) ltac:(lia)).
  lia.
Qed.

Definition wrap_signed (half : Z) (positive : 0 < half) (value : Z) : signed half :=
  exist _ (wrap half value) (wrap_bounds half value positive).

Definition guarded_add (half : Z) (a b : signed half)
    (proof : -half <= proj1_sig a + proj1_sig b < half) : signed half :=
  exist _ (proj1_sig a + proj1_sig b) proof.

Inductive operation := checked_add | checked_sub | checked_mul | checked_div | checked_rem
                     | wrap_add | wrap_sub | wrap_mul.

Definition observe (half : Z) (positive : 0 < half) (op : operation) (x y : Z) : option Z :=
  match try_signed half x, try_signed half y with
  | Some a, Some b =>
      let x := proj1_sig a in
      let y := proj1_sig b in
      match op with
      | checked_add => option_map (@proj1_sig Z _) (try_signed half (x + y))
      | checked_sub => option_map (@proj1_sig Z _) (try_signed half (x - y))
      | checked_mul => option_map (@proj1_sig Z _) (try_signed half (x * y))
      | checked_div =>
          if (Z.eqb y 0 || (Z.eqb x (-half) && Z.eqb y (-1)))%bool then None
          else option_map (@proj1_sig Z _) (try_signed half (Z.quot x y))
      | checked_rem =>
          if (Z.eqb y 0 || (Z.eqb x (-half) && Z.eqb y (-1)))%bool then None
          else option_map (@proj1_sig Z _) (try_signed half (Z.rem x y))
      | wrap_add => Some (proj1_sig (wrap_signed half positive (x + y)))
      | wrap_sub => Some (proj1_sig (wrap_signed half positive (x - y)))
      | wrap_mul => Some (proj1_sig (wrap_signed half positive (x * y)))
      end
  | _, _ => None
  end.

Definition half8 : Z := 128.
Definition half32 : Z := 2147483648.
Definition half64 : Z := 9223372036854775808.
Lemma half8_positive : 0 < half8. Proof. vm_compute. reflexivity. Qed.
Lemma half32_positive : 0 < half32. Proof. vm_compute. reflexivity. Qed.
Lemma half64_positive : 0 < half64. Proof. vm_compute. reflexivity. Qed.

Print Assumptions wrap_bounds.
