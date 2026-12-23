Set Universe Polymorphism.
Module LucaGenerated.
Inductive N  : Type :=
| Z  : ((@N))
| S (pred : (@N)) : ((@N)).
Inductive Bit  : Type :=
| Off  : ((@Bit))
| On  : ((@Bit)).
Inductive Vec (A : Type) : (forall (n : (@LucaGenerated.N)), Type) :=
| Nil  : ((@Vec) A (@LucaGenerated.Z))
| Cons (n : (@LucaGenerated.N)) (head : A) (tail : ((@Vec) A n)) : ((@Vec) A ((@LucaGenerated.S) n)).
Definition negate (b : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := (match b as motive_subject return (@LucaGenerated.Bit) with | LucaGenerated.Off => (@LucaGenerated.On) | LucaGenerated.On => (@LucaGenerated.Off) end).
Fixpoint flip (n : (@LucaGenerated.N)) (xs : ((@LucaGenerated.Vec) (@LucaGenerated.Bit) n)) {struct xs} : ((@LucaGenerated.Vec) (@LucaGenerated.Bit) n) := (match xs as ys in LucaGenerated.Vec _ k return ((@LucaGenerated.Vec) (@LucaGenerated.Bit) k) with | LucaGenerated.Nil _ => ((@LucaGenerated.Nil) (@LucaGenerated.Bit)) | LucaGenerated.Cons _ m b tail => ((@LucaGenerated.Cons) (@LucaGenerated.Bit) m ((@LucaGenerated.negate) b) ((@flip) m tail)) end).
Definition exposed_index (n : (@LucaGenerated.N)) (xs : ((@LucaGenerated.Vec) (@LucaGenerated.Bit) n)) : (@LucaGenerated.N) := n.
Definition flip_nil  : ((@Corelib.Init.Logic.eq) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) (@LucaGenerated.Z)) ((@LucaGenerated.flip) (@LucaGenerated.Z) ((@LucaGenerated.Nil) (@LucaGenerated.Bit))) ((@LucaGenerated.Nil) (@LucaGenerated.Bit))) := ((@Corelib.Init.Logic.eq_refl) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) (@LucaGenerated.Z)) ((@LucaGenerated.Nil) (@LucaGenerated.Bit))).
Definition flip_cons (n : (@LucaGenerated.N)) (b : (@LucaGenerated.Bit)) (tail : ((@LucaGenerated.Vec) (@LucaGenerated.Bit) n)) : ((@Corelib.Init.Logic.eq) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) ((@LucaGenerated.S) n)) ((@LucaGenerated.flip) ((@LucaGenerated.S) n) ((@LucaGenerated.Cons) (@LucaGenerated.Bit) n b tail)) ((@LucaGenerated.Cons) (@LucaGenerated.Bit) n ((@LucaGenerated.negate) b) ((@LucaGenerated.flip) n tail))) := ((@Corelib.Init.Logic.eq_refl) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) ((@LucaGenerated.S) n)) ((@LucaGenerated.Cons) (@LucaGenerated.Bit) n ((@LucaGenerated.negate) b) ((@LucaGenerated.flip) n tail))).
Fixpoint flip_twice (n : (@LucaGenerated.N)) (xs : ((@LucaGenerated.Vec) (@LucaGenerated.Bit) n)) {struct xs} : ((@Corelib.Init.Logic.eq) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) n) ((@LucaGenerated.flip) n ((@LucaGenerated.flip) n xs)) xs) := (match xs as ys in LucaGenerated.Vec _ k return ((@Corelib.Init.Logic.eq) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) k) ((@LucaGenerated.flip) k ((@LucaGenerated.flip) k ys)) ys) with | LucaGenerated.Nil _ => ((@Corelib.Init.Logic.eq_refl) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) (@LucaGenerated.Z)) ((@LucaGenerated.Nil) (@LucaGenerated.Bit))) | LucaGenerated.Cons _ m b tail => (match b as c return ((@Corelib.Init.Logic.eq) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) ((@LucaGenerated.S) m)) ((@LucaGenerated.flip) ((@LucaGenerated.S) m) ((@LucaGenerated.flip) ((@LucaGenerated.S) m) ((@LucaGenerated.Cons) (@LucaGenerated.Bit) m c tail))) ((@LucaGenerated.Cons) (@LucaGenerated.Bit) m c tail)) with | LucaGenerated.Off => ((@Corelib.Init.Logic.f_equal) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) m) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) ((@LucaGenerated.S) m)) (fun (v : ((@LucaGenerated.Vec) (@LucaGenerated.Bit) m)) => ((@LucaGenerated.Cons) (@LucaGenerated.Bit) m (@LucaGenerated.Off) v)) ((@LucaGenerated.flip) m ((@LucaGenerated.flip) m tail)) tail ((@flip_twice) m tail)) | LucaGenerated.On => ((@Corelib.Init.Logic.f_equal) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) m) ((@LucaGenerated.Vec) (@LucaGenerated.Bit) ((@LucaGenerated.S) m)) (fun (v : ((@LucaGenerated.Vec) (@LucaGenerated.Bit) m)) => ((@LucaGenerated.Cons) (@LucaGenerated.Bit) m (@LucaGenerated.On) v)) ((@LucaGenerated.flip) m ((@LucaGenerated.flip) m tail)) tail ((@flip_twice) m tail)) end) end).
Definition class (luca_underscore : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := luca_underscore.
Definition flip_on : @LucaGenerated.Bit := (match ((@LucaGenerated.flip) ((@LucaGenerated.S) (@LucaGenerated.Z)) ((@LucaGenerated.Cons) (@LucaGenerated.Bit) (@LucaGenerated.Z) (@LucaGenerated.On) ((@LucaGenerated.Nil) (@LucaGenerated.Bit)))) as ys in LucaGenerated.Vec _ k return (@LucaGenerated.Bit) with | LucaGenerated.Nil _ => (@LucaGenerated.Off) | LucaGenerated.Cons _ m b tail => ((@LucaGenerated.negate) b) end).
Definition index_observed : @LucaGenerated.Bit := (match ((@LucaGenerated.exposed_index) ((@LucaGenerated.S) (@LucaGenerated.Z)) ((@LucaGenerated.Cons) (@LucaGenerated.Bit) (@LucaGenerated.Z) (@LucaGenerated.On) ((@LucaGenerated.Nil) (@LucaGenerated.Bit)))) as motive_subject return (@LucaGenerated.Bit) with | LucaGenerated.Z => (@LucaGenerated.Off) | LucaGenerated.S pred => ((@LucaGenerated.class) (@LucaGenerated.On)) end).
Definition class_luca (luca_underscore : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := luca_underscore.
Definition call_class (class_luca_1 : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := ((@LucaGenerated.class) class_luca_1).
Definition fix_luca (b : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := b.
Definition fix_luca_1 (luca_underscore : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := luca_underscore.
Definition cofix_luca (b : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := b.
Fixpoint cofix_luca_1 (cofix_luca_1_luca : (@LucaGenerated.Bit)) (n : (@LucaGenerated.N)) {struct n} : (@LucaGenerated.Bit) := (match n as motive_subject return (@LucaGenerated.Bit) with | LucaGenerated.Z => cofix_luca_1_luca | LucaGenerated.S pred => ((@cofix_luca_1) cofix_luca_1_luca pred) end).
Definition EOF (matched : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := matched.
Definition Value (Value : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := Value.
Definition main (b : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := b.
Definition two__under (_Var : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := _Var.
Definition _entry (_arg : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := _arg.
Definition matched (b : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := b.
Definition luca_match (b : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := b.
Definition bool (b : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := b.
Definition eq (b : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := b.
Definition eq_refl (b : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := b.
Definition f_equal (b : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := b.
Definition Corelib (b : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := b.
Definition std (std : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := std.
Definition import (module : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := module.
Definition final (override : (@LucaGenerated.Bit)) : (@LucaGenerated.Bit) := override.
Definition library_names_after_shadow  : ((@Corelib.Init.Logic.eq) (@LucaGenerated.Bit) ((@LucaGenerated.eq) (@LucaGenerated.On)) (@LucaGenerated.On)) := ((@Corelib.Init.Logic.f_equal) (@LucaGenerated.Bit) (@LucaGenerated.Bit) (fun (v : (@LucaGenerated.Bit)) => ((@LucaGenerated.eq) v)) (@LucaGenerated.On) (@LucaGenerated.On) ((@Corelib.Init.Logic.eq_refl) (@LucaGenerated.Bit) (@LucaGenerated.On))).
Definition shadowed (outer : (@LucaGenerated.Bit)) (n : (@LucaGenerated.N)) (xs : ((@LucaGenerated.Vec) (@LucaGenerated.Bit) n)) : (@LucaGenerated.Bit) := (match xs as outer in LucaGenerated.Vec _ k return (@LucaGenerated.Bit) with | LucaGenerated.Nil _ => outer | LucaGenerated.Cons _ n outer tail => outer end).
Definition collision_check : @LucaGenerated.Bit := ((@LucaGenerated.call_class) (@LucaGenerated.On)).
Definition rocq_keyword_check : @LucaGenerated.Bit := ((@LucaGenerated.fix_luca_1) (@LucaGenerated.On)).
Definition recursive_keyword_check : @LucaGenerated.Bit := ((@LucaGenerated.cofix_luca_1) (@LucaGenerated.On) ((@LucaGenerated.S) (@LucaGenerated.Z))).
Definition macro_check : @LucaGenerated.Bit := ((@LucaGenerated.EOF) (@LucaGenerated.On)).
Definition runtime_type_check : @LucaGenerated.Bit := ((@LucaGenerated.Value) (@LucaGenerated.On)).
Definition reserved_name_check : @LucaGenerated.Bit := ((@LucaGenerated._entry) ((@LucaGenerated.two__under) (@LucaGenerated.On))).
Definition shadow_nil : @LucaGenerated.Bit := ((@LucaGenerated.shadowed) (@LucaGenerated.On) (@LucaGenerated.Z) ((@LucaGenerated.Nil) (@LucaGenerated.Bit))).
Definition shadow_cons : @LucaGenerated.Bit := ((@LucaGenerated.shadowed) (@LucaGenerated.Off) ((@LucaGenerated.S) (@LucaGenerated.Z)) ((@LucaGenerated.Cons) (@LucaGenerated.Bit) (@LucaGenerated.Z) (@LucaGenerated.On) ((@LucaGenerated.Nil) (@LucaGenerated.Bit)))).
Definition helpers_check : @LucaGenerated.Bit := ((@LucaGenerated.luca_match) ((@LucaGenerated.matched) ((@LucaGenerated.main) ((@LucaGenerated.bool) ((@LucaGenerated.eq) ((@LucaGenerated.Corelib) (@LucaGenerated.On))))))).
Definition library_shadow_check : @LucaGenerated.Bit := ((@LucaGenerated.f_equal) ((@LucaGenerated.eq_refl) (@LucaGenerated.On))).
Definition standard_namespace_check : @LucaGenerated.Bit := ((@LucaGenerated.std) (@LucaGenerated.On)).
Definition contextual_identifier_check : @LucaGenerated.Bit := ((@LucaGenerated.final) ((@LucaGenerated.import) (@LucaGenerated.On))).
Print Assumptions LucaGenerated.negate.
Print Assumptions LucaGenerated.flip.
Print Assumptions LucaGenerated.exposed_index.
Print Assumptions LucaGenerated.flip_nil.
Print Assumptions LucaGenerated.flip_cons.
Print Assumptions LucaGenerated.flip_twice.
Print Assumptions LucaGenerated.class.
Print Assumptions LucaGenerated.flip_on.
Print Assumptions LucaGenerated.index_observed.
Print Assumptions LucaGenerated.class_luca.
Print Assumptions LucaGenerated.call_class.
Print Assumptions LucaGenerated.fix_luca.
Print Assumptions LucaGenerated.fix_luca_1.
Print Assumptions LucaGenerated.cofix_luca.
Print Assumptions LucaGenerated.cofix_luca_1.
Print Assumptions LucaGenerated.EOF.
Print Assumptions LucaGenerated.Value.
Print Assumptions LucaGenerated.main.
Print Assumptions LucaGenerated.two__under.
Print Assumptions LucaGenerated._entry.
Print Assumptions LucaGenerated.matched.
Print Assumptions LucaGenerated.luca_match.
Print Assumptions LucaGenerated.bool.
Print Assumptions LucaGenerated.eq.
Print Assumptions LucaGenerated.eq_refl.
Print Assumptions LucaGenerated.f_equal.
Print Assumptions LucaGenerated.Corelib.
Print Assumptions LucaGenerated.std.
Print Assumptions LucaGenerated.import.
Print Assumptions LucaGenerated.final.
Print Assumptions LucaGenerated.library_names_after_shadow.
Print Assumptions LucaGenerated.shadowed.
Print Assumptions LucaGenerated.collision_check.
Print Assumptions LucaGenerated.rocq_keyword_check.
Print Assumptions LucaGenerated.recursive_keyword_check.
Print Assumptions LucaGenerated.macro_check.
Print Assumptions LucaGenerated.runtime_type_check.
Print Assumptions LucaGenerated.reserved_name_check.
Print Assumptions LucaGenerated.shadow_nil.
Print Assumptions LucaGenerated.shadow_cons.
Print Assumptions LucaGenerated.helpers_check.
Print Assumptions LucaGenerated.library_shadow_check.
Print Assumptions LucaGenerated.standard_namespace_check.
Print Assumptions LucaGenerated.contextual_identifier_check.
End LucaGenerated.
