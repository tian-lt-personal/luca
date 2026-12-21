From Stdlib Require Import Arith Bool NArith ZArith String Ascii.
From Stdlib.ZArith Require Import Int.

(* bool and nat support constructor patterns and dependent elimination. *)
Definition nat_case (n : nat) : nat := match n with O => 0 | S p => p end.
Example nat_ctor : nat_case (S (S O)) = 1 := eq_refl.
Example qualified_nat : Corelib.Init.Datatypes.S Corelib.Init.Datatypes.O = 1%nat := eq_refl.
Example qualified_bool : Corelib.Init.Datatypes.true = true := eq_refl.
Definition bool_motive (b : bool) : b = b :=
  match b as value return value = value with true => eq_refl | false => eq_refl end.
Example bool_ctor : bool_motive true = eq_refl := eq_refl.
Definition negate_bool (b : bool) : bool :=
  match b with true => false | false => true end.
Theorem negate_twice : forall b, negate_bool (negate_bool b) = b.
Proof. intros []; reflexivity. Qed.
Fail Definition wrong_negation : negate_bool true = true := eq_refl.
Fail Definition bool_is_proof : true = false := eq_refl.
Fail Definition bool_is_prop : Prop := bool.

(* nat and N are different types with different constructors and guard behavior. *)
Example nat_sub_saturates : Nat.sub 2 3 = 0 := eq_refl.
Example nat_div_zero : Nat.div 7 0 = 0 := eq_refl.
Example nat_mod_zero : Nat.modulo 7 0 = 7 := eq_refl.
Fixpoint add_nat (n m : nat) : nat :=
  match n with O => m | S p => S (add_nat p m) end.
Example add_nat_succ_definitional (n m : nat) :
  add_nat (S n) m = S (add_nat n m) := eq_refl.
Theorem add_nat_right_zero : forall n, add_nat n 0 = n.
Proof. induction n as [| n IH]; simpl; [reflexivity | rewrite IH; reflexivity]. Qed.
Fail Definition wrong_add_nat : add_nat 2 0 = 3 := eq_refl.
Example binary_natural : N.to_nat (N.succ 3%N) = 4%nat := eq_refl.
Fail Definition n_is_nat (x : N) : nat := x.
Fail Fixpoint n_pred_recursion (n : N) : nat :=
  match n with N0 => O | Npos _ => S (n_pred_recursion (N.pred n)) end.
Definition n_as_nat (n : N) : nat :=
  N.peano_rec (fun _ => nat) O (fun _ x => S x) n.
Example n_as_nat_literal : n_as_nat 4%N = 4%nat := eq_refl.
Fail Definition n_as_nat_succ_definitional (n : N) :
  n_as_nat (N.succ n) = S (n_as_nat n) := eq_refl.
Theorem n_as_nat_succ (n : N) : n_as_nat (N.succ n) = S (n_as_nat n).
Proof.
  unfold n_as_nat.
  exact (N.peano_rec_succ (fun _ => nat) O (fun _ x => S x) n).
Qed.
Theorem n_as_nat_correct (n : N) : n_as_nat n = N.to_nat n.
Proof.
  induction n using N.peano_ind.
  - reflexivity.
  - rewrite n_as_nat_succ, N2Nat.inj_succ, IHn. reflexivity.
Qed.

(* Z.div/modulo and Z.quot/rem differ on negative operands. *)
Example z_floor : Z.div (-7) 3 = (-3)%Z := eq_refl.
Example z_trunc : Z.quot (-7) 3 = (-2)%Z := eq_refl.
Example z_mod_floor : Z.modulo (-7) 3 = 2%Z := eq_refl.
Example z_rem_trunc : Z.rem (-7) 3 = (-1)%Z := eq_refl.
Example z_div_zero : Z.quot (-7) 0 = 0%Z := eq_refl.
Example z_rem_zero : Z.rem (-7) 0 = (-7)%Z := eq_refl.
Example int_module_is_z : Int.Z_as_Int.t = Z := eq_refl.
Example qualified_z : Corelib.Numbers.BinNums.Z = Z := eq_refl.

(* Stdlib.String is an inductive sequence of 8-bit ascii values. *)
Example string_out_of_bounds : String.get 1%nat "A"%string = None := eq_refl.
Example string_nul : String.get 0%nat (String (ascii_of_nat 0) EmptyString) = Some (ascii_of_nat 0) := eq_refl.
Example string_utf8_bytes : String.length "é"%string = 2%nat := eq_refl.
Example string_utf8_bytes_exact : "é"%string =
  String (ascii_of_nat 195) (String (ascii_of_nat 169) EmptyString) := eq_refl.
Example string_no_normalization : String.eqb "é"%string "é"%string = false := eq_refl.
Fail Definition string_normalization : "é"%string = "é"%string := eq_refl.

Print Assumptions Nat.add_comm.
Print Assumptions Z.add_comm.
Print Assumptions String.eqb_eq.
Print Assumptions Int.Z_as_Int.i2z_add.
Print Assumptions negate_twice.
Print Assumptions add_nat_right_zero.
Print Assumptions n_as_nat_succ.
Print Assumptions n_as_nat_correct.
