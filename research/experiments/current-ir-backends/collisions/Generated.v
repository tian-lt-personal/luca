From Stdlib Require Import Arith Bool ZArith.
Module Luca_1.
Inductive cofix_luca : Type :=
| Marker : (@cofix_luca)
.

Inductive cofix_luca_1 (cofix_luca_1_luca : Type) : Type :=
| Wrap : forall (value : cofix_luca_1_luca), ((@cofix_luca_1) cofix_luca_1_luca)
.

Definition class (luca_underscore : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  luca_underscore.

Definition class_luca (value : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  value.

Definition call_class (class_luca_1 : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.class) class_luca_1).

Definition fix_luca (value : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  value.

Fixpoint fix_luca_1 (fix_luca_1_luca : (@Corelib.Init.Datatypes.bool)) (n : (@Corelib.Init.Datatypes.nat)) {struct n} : (@Corelib.Init.Datatypes.bool) :=
  (match n as luca_subject return (@Corelib.Init.Datatypes.bool) with | @Corelib.Init.Datatypes.O => fix_luca_1_luca | @Corelib.Init.Datatypes.S p => ((@fix_luca_1) fix_luca_1_luca p) end).

Definition EOF (EOF : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  EOF.

Definition V (V : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  V.

Definition number (number : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  number.

Definition truth (truth : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  truth.

Definition Luca (Luca : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  Luca.

Definition Generated (Generated : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  Generated.

Definition module_capture (Luca_1 : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.class) Luca_1).

Definition luca_runtime (luca_runtime : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  luca_runtime.

Definition luca_match (luca_match : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  (match luca_match as luca_subject return (@Corelib.Init.Datatypes.bool) with | @Corelib.Init.Datatypes.false => (@Corelib.Init.Datatypes.true) | @Corelib.Init.Datatypes.true => luca_match end).

Definition std (std : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  std.

Definition Corelib (Corelib : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  Corelib.

Definition bool (bool : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  bool.

Definition eq (eq : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  eq.

Definition false (false : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  false.

Definition nat_collision (n : (@Corelib.Init.Datatypes.nat)) : (@Corelib.Init.Datatypes.nat) :=
  (Corelib.Init.Nat.add n (1%nat)).

Definition z_collision (z : (@Corelib.Numbers.BinNums.Z)) : (@Corelib.Numbers.BinNums.Z) :=
  (Corelib.BinNums.IntDef.Z.add (Corelib.BinNums.IntDef.Z.mul (Corelib.BinNums.IntDef.Z.opp z) (2%Z)) (1%Z)).

Definition import (module : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  module.

Definition two__under (_Var : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  _Var.

Definition _entry (_arg : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  _arg.

Definition shadow_let (x : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=
  (let x : (@Corelib.Init.Datatypes.bool) := x in x).

Definition shadow_branch (b : (@Corelib.Init.Datatypes.bool)) (n : (@Corelib.Init.Datatypes.nat)) : (@Corelib.Init.Datatypes.bool) :=
  (match n as luca_subject return (@Corelib.Init.Datatypes.bool) with | @Corelib.Init.Datatypes.O => b | @Corelib.Init.Datatypes.S b => (match b as luca_subject return (@Corelib.Init.Datatypes.bool) with | @Corelib.Init.Datatypes.O => (@Corelib.Init.Datatypes.true) | @Corelib.Init.Datatypes.S p => (@Corelib.Init.Datatypes.false) end) end).

Definition nat_collision_proof : ((@Corelib.Init.Logic.eq) (@Corelib.Init.Datatypes.nat) ((@Luca_1.nat_collision) (2%nat)) (3%nat)) :=
  ((@Corelib.Init.Logic.eq_refl) (@Corelib.Init.Datatypes.nat) (3%nat)).

Definition z_collision_proof : ((@Corelib.Init.Logic.eq) (@Corelib.Numbers.BinNums.Z) ((@Luca_1.z_collision) (Corelib.BinNums.IntDef.Z.opp (3%Z))) (7%Z)) :=
  ((@Corelib.Init.Logic.eq_refl) (@Corelib.Numbers.BinNums.Z) (7%Z)).

Definition library_names_after_shadow : ((@Corelib.Init.Logic.eq) (@Corelib.Init.Datatypes.bool) ((@Luca_1.eq) (@Corelib.Init.Datatypes.true)) (@Corelib.Init.Datatypes.true)) :=
  ((@Corelib.Init.Logic.f_equal) (@Corelib.Init.Datatypes.bool) (@Corelib.Init.Datatypes.bool) (fun (v : (@Corelib.Init.Datatypes.bool)) => ((@Luca_1.eq) v)) (@Corelib.Init.Datatypes.true) (@Corelib.Init.Datatypes.true) ((@Corelib.Init.Logic.eq_refl) (@Corelib.Init.Datatypes.bool) (@Corelib.Init.Datatypes.true))).

Definition class_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.call_class) (@Corelib.Init.Datatypes.true)).

Definition inductive_check : (@Corelib.Init.Datatypes.bool) :=
  (match ((@Luca_1.Wrap) (@Corelib.Init.Datatypes.bool) (@Corelib.Init.Datatypes.true)) as luca_subject return (@Corelib.Init.Datatypes.bool) with | @Luca_1.Wrap _ value => value end).

Definition module_capture_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.module_capture) (@Corelib.Init.Datatypes.true)).

Definition recursion_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.fix_luca_1) (@Corelib.Init.Datatypes.true) ((@Corelib.Init.Datatypes.S) (@Corelib.Init.Datatypes.O))).

Definition macro_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.EOF) (@Corelib.Init.Datatypes.true)).

Definition helpers_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.V) ((@Luca_1.number) ((@Luca_1.truth) ((@Luca_1.luca_runtime) ((@Luca_1.luca_match) (@Corelib.Init.Datatypes.true)))))).

Definition modules_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.Luca) ((@Luca_1.Generated) ((@Luca_1.Corelib) ((@Luca_1.std) (@Corelib.Init.Datatypes.true))))).

Definition keywords_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.bool) ((@Luca_1.import) ((@Luca_1.eq) (@Corelib.Init.Datatypes.true)))).

Definition false_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.false) (@Corelib.Init.Datatypes.true)).

Definition underscore_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1._entry) ((@Luca_1.two__under) (@Corelib.Init.Datatypes.true))).

Definition let_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.shadow_let) (@Corelib.Init.Datatypes.true)).

Definition branch_zero_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.shadow_branch) (@Corelib.Init.Datatypes.true) (@Corelib.Init.Datatypes.O)).

Definition branch_succ_check : (@Corelib.Init.Datatypes.bool) :=
  ((@Luca_1.shadow_branch) (@Corelib.Init.Datatypes.false) ((@Corelib.Init.Datatypes.S) (@Corelib.Init.Datatypes.O))).

End Luca_1.
Print Assumptions Luca_1.class.
Print Assumptions Luca_1.class_luca.
Print Assumptions Luca_1.call_class.
Print Assumptions Luca_1.fix_luca.
Print Assumptions Luca_1.fix_luca_1.
Print Assumptions Luca_1.EOF.
Print Assumptions Luca_1.V.
Print Assumptions Luca_1.number.
Print Assumptions Luca_1.truth.
Print Assumptions Luca_1.Luca.
Print Assumptions Luca_1.Generated.
Print Assumptions Luca_1.module_capture.
Print Assumptions Luca_1.luca_runtime.
Print Assumptions Luca_1.luca_match.
Print Assumptions Luca_1.std.
Print Assumptions Luca_1.Corelib.
Print Assumptions Luca_1.bool.
Print Assumptions Luca_1.eq.
Print Assumptions Luca_1.false.
Print Assumptions Luca_1.nat_collision.
Print Assumptions Luca_1.z_collision.
Print Assumptions Luca_1.import.
Print Assumptions Luca_1.two__under.
Print Assumptions Luca_1._entry.
Print Assumptions Luca_1.shadow_let.
Print Assumptions Luca_1.shadow_branch.
Print Assumptions Luca_1.nat_collision_proof.
Print Assumptions Luca_1.z_collision_proof.
Print Assumptions Luca_1.library_names_after_shadow.
Print Assumptions Luca_1.class_check.
Print Assumptions Luca_1.inductive_check.
Print Assumptions Luca_1.module_capture_check.
Print Assumptions Luca_1.recursion_check.
Print Assumptions Luca_1.macro_check.
Print Assumptions Luca_1.helpers_check.
Print Assumptions Luca_1.modules_check.
Print Assumptions Luca_1.keywords_check.
Print Assumptions Luca_1.false_check.
Print Assumptions Luca_1.underscore_check.
Print Assumptions Luca_1.let_check.
Print Assumptions Luca_1.branch_zero_check.
Print Assumptions Luca_1.branch_succ_check.
