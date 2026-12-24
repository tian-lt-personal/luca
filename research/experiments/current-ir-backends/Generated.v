From Stdlib Require Import Arith Bool ZArith.
Module Luca.
Inductive Vec (A : Type) : forall (n : (@Corelib.Init.Datatypes.nat)), Type :=
| Nil : ((@Vec) A (@Corelib.Init.Datatypes.O))
| Cons : forall (n : (@Corelib.Init.Datatypes.nat)), forall (head : A), forall (tail : ((@Vec) A n)), ((@Vec) A ((@Corelib.Init.Datatypes.S) n))
.

Definition negate (b : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  (match b as luca_subject return (@Corelib.Init.Datatypes.bool) with | @Corelib.Init.Datatypes.false => (@Corelib.Init.Datatypes.true) | @Corelib.Init.Datatypes.true => (@Corelib.Init.Datatypes.false) end).

Fixpoint twice (n : (@Corelib.Init.Datatypes.nat)) {struct n} : (@Corelib.Init.Datatypes.nat) :=
  (match n as luca_subject return (@Corelib.Init.Datatypes.nat) with | @Corelib.Init.Datatypes.O => (@Corelib.Init.Datatypes.O) | @Corelib.Init.Datatypes.S p => ((@Corelib.Init.Datatypes.S) ((@Corelib.Init.Datatypes.S) ((@twice) p))) end).

Fixpoint flip (n : (@Corelib.Init.Datatypes.nat)) (xs : ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) n)) {struct xs} : ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) n) :=
  (match xs as ys in (Luca.Vec _ k) return ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) k) with | @Luca.Nil _ => ((@Luca.Nil) (@Corelib.Init.Datatypes.bool)) | @Luca.Cons _ m b tail => ((@Luca.Cons) (@Corelib.Init.Datatypes.bool) m ((@Luca.negate) b) ((@flip) m tail)) end).

Definition exposed_index (n : (@Corelib.Init.Datatypes.nat)) (xs : ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) n)) : (@Corelib.Init.Datatypes.nat) :=
  n.

Definition identity (A : Type) (x : A) : A :=
  x.

Definition nat_calc (a : (@Corelib.Init.Datatypes.nat)) (b : (@Corelib.Init.Datatypes.nat)) : (@Corelib.Init.Datatypes.nat) :=
  (let x : (@Corelib.Init.Datatypes.nat) := (Corelib.Init.Nat.sub a b) in (Corelib.Init.Nat.add x (Corelib.Init.Nat.mul a b))).

Definition nat_div (a : (@Corelib.Init.Datatypes.nat)) (b : (@Corelib.Init.Datatypes.nat)) : (@Corelib.Init.Datatypes.nat) :=
  (Corelib.Init.Nat.div a b).

Definition nat_rem (a : (@Corelib.Init.Datatypes.nat)) (b : (@Corelib.Init.Datatypes.nat)) : (@Corelib.Init.Datatypes.nat) :=
  (Corelib.Init.Nat.modulo a b).

Definition z_div (a : (@Corelib.Numbers.BinNums.Z)) (b : (@Corelib.Numbers.BinNums.Z)) : (@Corelib.Numbers.BinNums.Z) :=
  (Corelib.BinNums.IntDef.Z.quot a b).

Definition z_rem (a : (@Corelib.Numbers.BinNums.Z)) (b : (@Corelib.Numbers.BinNums.Z)) : (@Corelib.Numbers.BinNums.Z) :=
  (Corelib.BinNums.IntDef.Z.rem a b).

Definition z_calc (a : (@Corelib.Numbers.BinNums.Z)) (b : (@Corelib.Numbers.BinNums.Z)) : (@Corelib.Numbers.BinNums.Z) :=
  (Corelib.BinNums.IntDef.Z.sub (Corelib.BinNums.IntDef.Z.add (Corelib.BinNums.IntDef.Z.opp (Corelib.BinNums.IntDef.Z.mul a b)) a) b).

Definition negate_twice (b : (@Corelib.Init.Datatypes.bool)) : ((@Corelib.Init.Logic.eq) (@Corelib.Init.Datatypes.bool) ((@Luca.negate) ((@Luca.negate) b)) b) :=
  (match b as v return ((@Corelib.Init.Logic.eq) (@Corelib.Init.Datatypes.bool) ((@Luca.negate) ((@Luca.negate) v)) v) with | @Corelib.Init.Datatypes.false => ((@Corelib.Init.Logic.eq_refl) (@Corelib.Init.Datatypes.bool) (@Corelib.Init.Datatypes.false)) | @Corelib.Init.Datatypes.true => ((@Corelib.Init.Logic.eq_refl) (@Corelib.Init.Datatypes.bool) (@Corelib.Init.Datatypes.true)) end).

Definition flip_nil : ((@Corelib.Init.Logic.eq) ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) (@Corelib.Init.Datatypes.O)) ((@Luca.flip) (@Corelib.Init.Datatypes.O) ((@Luca.Nil) (@Corelib.Init.Datatypes.bool))) ((@Luca.Nil) (@Corelib.Init.Datatypes.bool))) :=
  ((@Corelib.Init.Logic.eq_refl) ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) (@Corelib.Init.Datatypes.O)) ((@Luca.Nil) (@Corelib.Init.Datatypes.bool))).

Fixpoint flip_twice (n : (@Corelib.Init.Datatypes.nat)) (xs : ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) n)) {struct xs} : ((@Corelib.Init.Logic.eq) ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) n) ((@Luca.flip) n ((@Luca.flip) n xs)) xs) :=
  (match xs as ys in (Luca.Vec _ k) return ((@Corelib.Init.Logic.eq) ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) k) ((@Luca.flip) k ((@Luca.flip) k ys)) ys) with | @Luca.Nil _ => ((@Corelib.Init.Logic.eq_refl) ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) (@Corelib.Init.Datatypes.O)) ((@Luca.Nil) (@Corelib.Init.Datatypes.bool))) | @Luca.Cons _ m b tail => (match b as c return ((@Corelib.Init.Logic.eq) ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) ((@Corelib.Init.Datatypes.S) m)) ((@Luca.flip) ((@Corelib.Init.Datatypes.S) m) ((@Luca.flip) ((@Corelib.Init.Datatypes.S) m) ((@Luca.Cons) (@Corelib.Init.Datatypes.bool) m c tail))) ((@Luca.Cons) (@Corelib.Init.Datatypes.bool) m c tail)) with | @Corelib.Init.Datatypes.false => ((@Corelib.Init.Logic.f_equal) ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) m) ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) ((@Corelib.Init.Datatypes.S) m)) (fun (v : ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) m)) => ((@Luca.Cons) (@Corelib.Init.Datatypes.bool) m (@Corelib.Init.Datatypes.false) v)) ((@Luca.flip) m ((@Luca.flip) m tail)) tail ((@flip_twice) m tail)) | @Corelib.Init.Datatypes.true => ((@Corelib.Init.Logic.f_equal) ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) m) ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) ((@Corelib.Init.Datatypes.S) m)) (fun (v : ((@Luca.Vec) (@Corelib.Init.Datatypes.bool) m)) => ((@Luca.Cons) (@Corelib.Init.Datatypes.bool) m (@Corelib.Init.Datatypes.true) v)) ((@Luca.flip) m ((@Luca.flip) m tail)) tail ((@flip_twice) m tail)) end) end).

Definition negative_division : ((@Corelib.Init.Logic.eq) (@Corelib.Numbers.BinNums.Z) (Corelib.BinNums.IntDef.Z.quot (Corelib.BinNums.IntDef.Z.opp (7%Z)) (3%Z)) (Corelib.BinNums.IntDef.Z.opp (2%Z))) :=
  ((@Corelib.Init.Logic.eq_refl) (@Corelib.Numbers.BinNums.Z) (Corelib.BinNums.IntDef.Z.opp (2%Z))).

Definition natural_subtraction : ((@Corelib.Init.Logic.eq) (@Corelib.Init.Datatypes.nat) (Corelib.Init.Nat.sub (2%nat) (3%nat)) (0%nat)) :=
  ((@Corelib.Init.Logic.eq_refl) (@Corelib.Init.Datatypes.nat) (0%nat)).

Definition check_negate : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca.negate) (@Corelib.Init.Datatypes.false)).

Definition check_identity : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca.identity) (@Corelib.Init.Datatypes.bool) (@Corelib.Init.Datatypes.true)).

Definition check_vector : (@Corelib.Init.Datatypes.bool) :=
  (match ((@Luca.flip) ((@Corelib.Init.Datatypes.S) (@Corelib.Init.Datatypes.O)) ((@Luca.Cons) (@Corelib.Init.Datatypes.bool) (@Corelib.Init.Datatypes.O) (@Corelib.Init.Datatypes.true) ((@Luca.Nil) (@Corelib.Init.Datatypes.bool)))) as luca_subject in (Luca.Vec _ luca_subject_1) with | @Luca.Nil _ => (@Corelib.Init.Datatypes.false) | @Luca.Cons _ m b tail => ((@Luca.negate) b) end).

End Luca.
Print Assumptions Luca.negate.
Print Assumptions Luca.twice.
Print Assumptions Luca.flip.
Print Assumptions Luca.exposed_index.
Print Assumptions Luca.identity.
Print Assumptions Luca.nat_calc.
Print Assumptions Luca.nat_div.
Print Assumptions Luca.nat_rem.
Print Assumptions Luca.z_div.
Print Assumptions Luca.z_rem.
Print Assumptions Luca.z_calc.
Print Assumptions Luca.negate_twice.
Print Assumptions Luca.flip_nil.
Print Assumptions Luca.flip_twice.
Print Assumptions Luca.negative_division.
Print Assumptions Luca.natural_subtraction.
Print Assumptions Luca.check_negate.
Print Assumptions Luca.check_identity.
Print Assumptions Luca.check_vector.
