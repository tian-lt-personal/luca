From Stdlib Require Import ZArith.
Set Universe Polymorphism.
Inductive g0  : Type :=
| g1  : (@g0)
| g2 (v0 : (@g0)) : (@g0).
Inductive g3  : Type :=
| g4  : (@g3)
| g5  : (@g3).
Inductive g6 (v1 : Type) : (forall (v2 : (@g0)), Type) :=
| g7  : ((@g6) v1 (@g1))
| g8 (v3 : (@g0)) (v4 : v1) (v5 : ((@g6) v1 v3)) : ((@g6) v1 ((@g2) v3)).
Definition g9 (v6 : (@g3)) : (@g3) := (match v6 as v7 return (@g3) with | g4 => (@g5) | g5 => (@g4) end).
Fixpoint g10 (v8 : (@g0)) (v9 : ((@g6) (@g3) v8)) {struct v9} : ((@g6) (@g3) v8) := (match v9 as v13 in g6 _ v14 return ((@g6) (@g3) v14) with | g7 _ => ((@g7) (@g3)) | g8 _ v10 v11 v12 => ((@g8) (@g3) v10 ((@g9) v11) ((@g10) v10 v12)) end).
Definition g11 (v15 : (@g0)) (v16 : ((@g6) (@g3) v15)) : (@g0) := v15.
Definition g12 (v17 : (@g3)) : ((@eq) (@g3) ((@g9) ((@g9) v17)) v17) := (match v17 as v18 return ((@eq) (@g3) ((@g9) ((@g9) v18)) v18) with | g4 => ((@eq_refl) (@g3) (@g4)) | g5 => ((@eq_refl) (@g3) (@g5)) end).
Definition g13  : ((@eq) ((@g6) (@g3) (@g1)) ((@g10) (@g1) ((@g7) (@g3))) ((@g7) (@g3))) := ((@eq_refl) ((@g6) (@g3) (@g1)) ((@g7) (@g3))).
Definition g14 (v19 : (@g0)) (v20 : (@g3)) (v21 : ((@g6) (@g3) v19)) : ((@eq) ((@g6) (@g3) ((@g2) v19)) ((@g10) ((@g2) v19) ((@g8) (@g3) v19 v20 v21)) ((@g8) (@g3) v19 ((@g9) v20) ((@g10) v19 v21))) := ((@eq_refl) ((@g6) (@g3) ((@g2) v19)) ((@g8) (@g3) v19 ((@g9) v20) ((@g10) v19 v21))).
Fixpoint g15 (v22 : (@g0)) (v23 : ((@g6) (@g3) v22)) {struct v23} : ((@eq) ((@g6) (@g3) v22) ((@g10) v22 ((@g10) v22 v23)) v23) := (match v23 as v30 in g6 _ v31 return ((@eq) ((@g6) (@g3) v31) ((@g10) v31 ((@g10) v31 v30)) v30) with | g7 _ => ((@eq_refl) ((@g6) (@g3) (@g1)) ((@g7) (@g3))) | g8 _ v24 v25 v26 => (match v25 as v29 return ((@eq) ((@g6) (@g3) ((@g2) v24)) ((@g10) ((@g2) v24) ((@g10) ((@g2) v24) ((@g8) (@g3) v24 v29 v26))) ((@g8) (@g3) v24 v29 v26)) with | g4 => ((@f_equal) ((@g6) (@g3) v24) ((@g6) (@g3) ((@g2) v24)) (fun (v27 : ((@g6) (@g3) v24)) => ((@g8) (@g3) v24 (@g4) v27)) ((@g10) v24 ((@g10) v24 v26)) v26 ((@g15) v24 v26)) | g5 => ((@f_equal) ((@g6) (@g3) v24) ((@g6) (@g3) ((@g2) v24)) (fun (v28 : ((@g6) (@g3) v24)) => ((@g8) (@g3) v24 (@g5) v28)) ((@g10) v24 ((@g10) v24 v26)) v26 ((@g15) v24 v26)) end) end).
Definition g16 (v32 : (@g3)) : (@g3) := v32.
Definition g17 : @g3 := (match ((@g10) ((@g2) (@g1)) ((@g8) (@g3) (@g1) (@g5) ((@g7) (@g3)))) as v36 in g6 _ v37 return (@g3) with | g7 _ => (@g4) | g8 _ v33 v34 v35 => ((@g9) v34) end).
Definition g18 : @g3 := (match ((@g11) ((@g2) (@g1)) ((@g8) (@g3) (@g1) (@g5) ((@g7) (@g3)))) as v39 return (@g3) with | g1 => (@g4) | g2 v38 => ((@g16) (@g5)) end).
Definition g19 (v40 : (@nat)) : (@nat) := ((@Nat.add) (1%nat) v40).
Definition g20  : (@nat) := ((@Nat.add) (2%nat) ((@Nat.mul) (3%nat) (4%nat))).
Definition g21  : (@Z) := ((@Z.quot) ((@Z.opp) (7%Z)) (3%Z)).
Definition g22  : (@nat) := ((@Nat.sub) (2%nat) (3%nat)).
Definition g23 (v42 : (forall (v41 : (@g3)), (@g3))) (v43 : (@g3)) : (@g3) := (v42 v43).
Definition g24 (v44 : (@g3)) : (@g3) := (let v45 : (@g3) := v44 in v45).
Definition g25 (v46 : (@nat)) : ((@eq) (@nat) ((@Nat.add) (0%nat) v46) v46) := ((@eq_refl) (@nat) v46).
Definition g26  : ((@eq) (@nat) (@g20) (14%nat)) := ((@eq_refl) (@nat) (14%nat)).
Definition g27  : ((@eq) (@Z) (@g21) ((@Z.opp) (2%Z))) := ((@eq_refl) (@Z) ((@Z.opp) (2%Z))).
Definition g28  : ((@eq) (@nat) (@g22) (0%nat)) := ((@eq_refl) (@nat) (0%nat)).
Definition g29 : @g3 := ((@g23) (fun (v47 : (@g3)) => v47) (@g5)).
Definition g30 : @g3 := ((@g23) (fun (v48 : (@g3)) => (match v48 as v49 return (@g3) with | g4 => (@g4) | g5 => (@g5) end)) (@g5)).
Definition g31 : @g3 := ((@g24) (@g5)).
Print Assumptions g9.
Print Assumptions g10.
Print Assumptions g11.
Print Assumptions g12.
Print Assumptions g13.
Print Assumptions g14.
Print Assumptions g15.
Print Assumptions g16.
Print Assumptions g17.
Print Assumptions g18.
Print Assumptions g19.
Print Assumptions g20.
Print Assumptions g21.
Print Assumptions g22.
Print Assumptions g23.
Print Assumptions g24.
Print Assumptions g25.
Print Assumptions g26.
Print Assumptions g27.
Print Assumptions g28.
Print Assumptions g29.
Print Assumptions g30.
Print Assumptions g31.
