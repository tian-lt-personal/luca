From Stdlib Require Import ZArith String Uint63 Sint63.
From Corelib Require Import PrimString PrimFloat.

(* The same 63-bit type has signed and unsigned operations. *)
Example same_word : (1%uint63 : PrimInt63.int) = 1%sint63 := eq_refl.
Example uint_wrap : PrimInt63.add 9223372036854775807%uint63 1%uint63 = 0%uint63 := eq_refl.
Example uint_div_zero : PrimInt63.div 17%uint63 0%uint63 = 0%uint63 := eq_refl.
Example uint_mod_zero : PrimInt63.mod 17%uint63 0%uint63 = 17%uint63 := eq_refl.
Example uint_shift : PrimInt63.lsl 1%uint63 63%uint63 = 0%uint63 := eq_refl.
Example sint_quot : PrimInt63.divs (-7)%sint63 3%sint63 = (-2)%sint63 := eq_refl.
Example sint_rem : PrimInt63.mods (-7)%sint63 3%sint63 = (-1)%sint63 := eq_refl.
Example sint_overflow : PrimInt63.divs (-4611686018427387904)%sint63 (-1)%sint63 =
                        (-4611686018427387904)%sint63 := eq_refl.
Example signed_less : PrimInt63.ltsb (-1)%sint63 1%uint63 = true := eq_refl.
Example unsigned_less : PrimInt63.ltb (-1)%sint63 1%uint63 = false := eq_refl.
Fail Check (9223372036854775808%uint63).
Fail Check (-4611686018427387905)%sint63.
Fail Definition z_is_word : PrimInt63.int := 3%Z.

(* Primitive strings are separate from inductive Stdlib strings. *)
Example prim_utf8_bytes : PrimString.length "é"%pstring = 2%uint63 := eq_refl.
Example prim_out_of_bounds : PrimString.get "A"%pstring 1%uint63 = 0%uint63 := eq_refl.
Example prim_nul : PrimString.get (PrimString.make 1%uint63 0%uint63) 0%uint63 = 0%uint63 := eq_refl.
Example prim_byte_clip : PrimString.get (PrimString.make 1%uint63 511%uint63) 0%uint63 = 255%uint63 := eq_refl.
Example prim_invalid_utf8 : PrimString.get (PrimString.make 1%uint63 255%uint63) 0%uint63 = 255%uint63 := eq_refl.
Fail Definition stdlib_is_prim : PrimString.string := "abc"%string.

(* Primitive float has IEEE and Leibniz equality tests with different results. *)
Example nan_ieee : PrimFloat.eqb PrimFloat.nan PrimFloat.nan = false := eq_refl.
Example nan_leibniz : PrimFloat.Leibniz.eqb PrimFloat.nan PrimFloat.nan = true := eq_refl.
Example zeros_ieee : PrimFloat.eqb (PrimFloat.opp PrimFloat.zero) PrimFloat.zero = true := eq_refl.
Example zeros_leibniz : PrimFloat.Leibniz.eqb (PrimFloat.opp PrimFloat.zero) PrimFloat.zero = false := eq_refl.

Eval cbv in PrimString.max_length.
Print Assumptions uint_wrap.
Print Assumptions prim_utf8_bytes.
Print Assumptions nan_ieee.
