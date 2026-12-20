Set Universe Polymorphism.

Inductive Nat : Type :=
| Zero : Nat
| Succ : Nat -> Nat.

Inductive Bool : Type :=
| BFalse : Bool
| BTrue : Bool.

Polymorphic Inductive Vec (A : Type) : Nat -> Type :=
| Nil : Vec A Zero
| Cons : forall n, A -> Vec A n -> Vec A (Succ n).

Definition negate (b : Bool) : Bool :=
  match b with
  | BFalse => BTrue
  | BTrue => BFalse
  end.

Fixpoint flip (n : Nat) (xs : Vec Bool n) {struct xs} : Vec Bool n :=
  match xs in Vec _ k return Vec Bool k with
  | Nil _ => Nil Bool
  | Cons _ m b tail => Cons Bool m (negate b) (flip m tail)
  end.

Polymorphic Definition cong (A B : Type) (f : A -> B) (x y : A) (p : x = y)
  : f x = f y :=
  match p with eq_refl => eq_refl end.

Definition flip_nil : flip Zero (Nil Bool) = Nil Bool := eq_refl.

Definition flip_cons (n : Nat) (b : Bool) (tail : Vec Bool n)
  : flip (Succ n) (Cons Bool n b tail) = Cons Bool n (negate b) (flip n tail)
  := eq_refl.

Fixpoint flip_twice (n : Nat) (xs : Vec Bool n) {struct xs}
  : flip n (flip n xs) = xs :=
  match xs as ys in Vec _ k return flip k (flip k ys) = ys with
  | Nil _ => eq_refl
  | Cons _ m b tail =>
      match b as c return
        flip (Succ m) (flip (Succ m) (Cons Bool m c tail)) = Cons Bool m c tail
      with
      | BFalse =>
          cong (Vec Bool m) (Vec Bool (Succ m)) (fun v => Cons Bool m BFalse v)
            (flip m (flip m tail)) tail (flip_twice m tail)
      | BTrue =>
          cong (Vec Bool m) (Vec Bool (Succ m)) (fun v => Cons Bool m BTrue v)
            (flip m (flip m tail)) tail (flip_twice m tail)
      end
  end.

Definition test_flip_true : Bool :=
  match flip (Succ Zero) (Cons Bool Zero BTrue (Nil Bool)) with
  | Nil _ => BFalse
  | Cons _ _ b _ => negate b
  end.

Example test_in_rocq : test_flip_true = BTrue := eq_refl.

Print Assumptions flip_nil.
Print Assumptions flip_cons.
Print Assumptions flip_twice.
Print Assumptions test_in_rocq.

Fail Definition wrong_length : Vec Bool Zero := Cons Bool Zero BTrue (Nil Bool).
Fail Definition wrong_proof :
  flip (Succ Zero) (Cons Bool Zero BTrue (Nil Bool)) = Cons Bool Zero BTrue (Nil Bool)
  := eq_refl.
Fail Fixpoint diverge (n : Nat) {struct n} : Nat := diverge n.
Fail Inductive Bad : Type := bad : (Bad -> Nat) -> Bad.

Inductive Choice : Prop := left_choice | right_choice.
Fail Definition prop_to_bool (p : Choice) : Bool :=
  match p with left_choice => BFalse | right_choice => BTrue end.

Monomorphic Universe u.
Fail Definition type_in_type : Type@{u} := Type@{u}.
