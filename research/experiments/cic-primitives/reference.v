From Stdlib Require Import ZArith String Ascii Bool.
Open Scope string_scope.

(* A proposed representation may use Rocq's bool, provided all source
   spellings resolve to the same type and constructors. *)
Definition boolean_type := bool.
Definition old_false : boolean_type := false.
Definition old_true : boolean_type := true.
Definition invert (b : boolean_type) : boolean_type :=
  match b with false => true | true => false end.
Example invert_old_false : invert old_false = old_true := eq_refl.
Definition dependent_bool_proof (b : boolean_type) : b = b :=
  match b as value return value = value with
  | false => eq_refl
  | true => eq_refl
  end.
Example dependent_bool_false : dependent_bool_proof old_false = eq_refl := eq_refl.
Fail Definition false_proof : true = false := eq_refl.

(* A separate inductive is not definitionally Rocq's bool. *)
Inductive CustomBool : Type := CFalse | CTrue.
Fail Definition mixed_bool : CustomBool := true.

(* Definitions naming constructors are not themselves constructor patterns. *)
Fail Definition match_aliases (b : bool) : bool :=
  match b with old_false => old_true | old_true => old_false end.

(* Int follows the existing unbounded Z proposal. *)
Definition integer_type := Z.
Example large_integer : (2147483648 < 2147483649)%Z := eq_refl.
Example negative_division : (Z.quot (-7) 3 = -2)%Z := eq_refl.
Fail Definition wrong_division : (Z.quot (-7) 3 = -3)%Z := eq_refl.

(* Stdlib strings contain 8-bit ascii values. Literal UTF-8 is a byte sequence. *)
Example ascii_length : String.length "abc" = 3%nat := eq_refl.
Example utf8_length : String.length "é" = 2%nat := eq_refl.
Example utf8_first_byte : String.get 0%nat "é" = Some (ascii_of_nat 195) := eq_refl.
Example utf8_second_byte : String.get 1%nat "é" = Some (ascii_of_nat 169) := eq_refl.
Example utf8_constructor_encoding : "é"%string =
  String (ascii_of_nat 195) (String (ascii_of_nat 169) EmptyString) := eq_refl.
Definition embedded_nul : string :=
  String (ascii_of_nat 65) (String (ascii_of_nat 0) (String (ascii_of_nat 66) EmptyString)).
Example embedded_nul_length : String.length embedded_nul = 3%nat := eq_refl.
Definition same_bytes : string :=
  String (ascii_of_nat 65) (String (ascii_of_nat 0) (String (ascii_of_nat 66) EmptyString)).
Example same_text : embedded_nul = same_bytes := eq_refl.
Fail Definition different_text : embedded_nul = String (ascii_of_nat 65) EmptyString := eq_refl.
Example unnormalized_inequality : String.eqb "é" "é" = false := eq_refl.
Fail Definition normalized_equality : "é"%string = "é"%string := eq_refl.

Print Assumptions dependent_bool_false.
Print Assumptions negative_division.
Print Assumptions same_text.
