(* This probes Rocq 9.3.1's OCaml API; it is not a general proof checker. *)
let () =
  let open Constr in
  let binder = Context.anonR in
  let environment = Environ.empty_env in
  (* fun (P : Prop) (p : P) => p *)
  let proof = mkLambda (binder, mkProp, mkLambda (binder, mkRel 1, mkRel 1)) in
  (* forall P : Prop, P -> P *)
  let expected = mkProd (binder, mkProp, mkProd (binder, mkRel 1, mkRel 2)) in
  let expected_judgment = Typeops.infer_type environment expected in
  let judgment = Typeops.infer environment proof in
  Typeops.check_cast environment judgment DEFAULTcast expected_judgment;
  print_endline "PASS: kernel checked proof of forall P : Prop, P -> P";

  (* This is a well-typed term, but not a proof of the expected proposition. *)
  let wrong = mkLambda (binder, mkProp, mkLambda (binder, mkRel 1, mkRel 2)) in
  let wrong_judgment = Typeops.infer environment wrong in
  let wrong_rejected =
    try
      Typeops.check_cast environment wrong_judgment DEFAULTcast expected_judgment;
      false
    with Type_errors.TypeError _ -> true
  in
  if not wrong_rejected then failwith "wrong proof matched the expected type";
  print_endline "PASS: kernel rejected wrong proof type";

  let invalid = mkApp (mkProp, [| mkProp |]) in
  let rejected =
    try
      ignore (Typeops.infer environment invalid);
      false
    with Type_errors.TypeError _ -> true
  in
  if not rejected then failwith "ill-typed application was accepted";
  print_endline "PASS: ill-typed application rejected"
