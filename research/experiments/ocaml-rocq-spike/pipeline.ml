(* A tiny integration experiment, not a LUCA front end or verifier. *)
type expr = Input | Literal of bool | If of expr * expr * expr
type mode = Good | Bad_proof | Bad_ir | Assumption | Bad_cpp

let parse_mode = function
  | "good" -> Some Good
  | "bad-proof" -> Some Bad_proof
  | "bad-ir" -> Some Bad_ir
  | "assumption" -> Some Assumption
  | "bad-cpp" -> Some Bad_cpp
  | _ -> None

let rec emit_rocq = function
  | Input -> "b"
  | Literal value -> string_of_bool value
  | If (condition, yes, no) ->
      Printf.sprintf "(if %s then %s else %s)" (emit_rocq condition)
        (emit_rocq yes) (emit_rocq no)

let rec emit_cpp = function
  | Input -> "b"
  | Literal value -> string_of_bool value
  | If (condition, yes, no) ->
      Printf.sprintf "(%s ? %s : %s)" (emit_cpp condition) (emit_cpp yes)
        (emit_cpp no)

let create_directory () =
  let rec attempt n =
    if n = 1000 then failwith "could not create temporary directory";
    let path =
      Filename.concat (Filename.get_temp_dir_name ())
        (Printf.sprintf "luca-ocaml-spike-%d-%d" (Unix.getpid ()) n)
    in
    try
      Unix.mkdir path 0o700;
      path
    with Unix.Unix_error (Unix.EEXIST, _, _) -> attempt (n + 1)
  in
  attempt 0

let write_file path contents =
  Out_channel.with_open_text path (fun channel ->
      Out_channel.output_string channel contents)

let read_file path = In_channel.with_open_text path In_channel.input_all

(* Files avoid pipe deadlocks in this small synchronous experiment. *)
let run directory label executable arguments =
  let output_path = Filename.concat directory (label ^ ".stdout") in
  let error_path = Filename.concat directory (label ^ ".stderr") in
  let with_fd path flags action =
    let fd = Unix.openfile path flags 0o600 in
    Fun.protect ~finally:(fun () -> Unix.close fd) (fun () -> action fd)
  in
  let pid =
    with_fd "/dev/null" [ Unix.O_RDONLY ] (fun input ->
        with_fd output_path [ Unix.O_WRONLY; Unix.O_CREAT; Unix.O_TRUNC ]
          (fun output ->
            with_fd error_path [ Unix.O_WRONLY; Unix.O_CREAT; Unix.O_TRUNC ]
              (fun error ->
                Unix.create_process executable
                  (Array.of_list (executable :: arguments)) input output error)))
  in
  let _, status = Unix.waitpid [] pid in
  let output = read_file output_path in
  let error = read_file error_path in
  print_string output;
  prerr_string error;
  (status, output)

let tool env_var default =
  match Sys.getenv_opt env_var with Some value -> value | None -> default

let fail message =
  prerr_endline ("FAIL: " ^ message);
  1

let pipeline mode =
  let flip =
    match mode with
    | Bad_ir -> If (Input, Literal true, Literal true)
    | Good | Bad_proof | Assumption | Bad_cpp ->
        If (Input, Literal false, Literal true)
  in
  (* Deliberately corrupt only the C++ path in this negative control. *)
  let cpp_flip =
    match mode with Bad_cpp -> If (Input, Literal true, Literal true) | _ -> flip
  in
  let assumption, proof =
    match mode with
    | Bad_proof -> ("", "Proof. intros []; exact I. Qed.")
    | Assumption ->
        ( "Lemma flip_twice_claim : forall b : bool, flip (flip b) = b. Admitted.\n\
           Lemma inherited_claim : forall b : bool, flip (flip b) = b. Proof. exact flip_twice_claim. Qed.\n",
          "Proof. exact inherited_claim. Qed." )
    | Good | Bad_ir | Bad_cpp -> ("", "Proof. intros []; reflexivity. Qed.")
  in
  let directory = create_directory () in
  let rocq_file = Filename.concat directory "slice.v" in
  let cpp_file = Filename.concat directory "slice.cpp" in
  let executable = Filename.concat directory "slice" in
  let rocq_source =
    Printf.sprintf
      "Definition flip (b : bool) : bool := %s.\n%sTheorem flip_twice : forall b : bool, flip (flip b) = b.\n%s\nPrint Assumptions flip_twice.\n"
      (emit_rocq flip) assumption proof
  in
  let cpp_source =
    Printf.sprintf
      "#include <initializer_list>\nbool flip(bool b) { return %s; }\nint main() {\n  for (bool b : {false, true}) {\n    if (flip(b) != !b || flip(flip(b)) != b) return 1;\n  }\n  return 0;\n}\n"
      (emit_cpp cpp_flip)
  in
  write_file rocq_file rocq_source;
  write_file cpp_file cpp_source;
  Printf.printf "Artifacts: %s\n%!" directory;
  let status, output =
    run directory "rocq" (tool "LUCA_SPIKE_ROCQ" "rocq")
      [ "compile"; "-native-compiler"; "no"; rocq_file ]
  in
  if status <> Unix.WEXITED 0 then fail "Rocq compilation failed"
  (* Exact output is only a fail-closed check for this fixed experiment. *)
  else if String.trim output <> "Closed under the global context" then
    fail "assumptions audit failed"
  else
    let status, _ =
      run directory "cxx" (tool "LUCA_SPIKE_CXX" "c++")
        [ "-std=c++23"; "-Wall"; "-Wextra"; "-Werror"; cpp_file; "-o"; executable ]
    in
    if status <> Unix.WEXITED 0 then fail "C++ compilation failed"
    else
      let status, _ = run directory "program" executable [] in
      if status <> Unix.WEXITED 0 then fail "generated program failed"
      else (
        print_endline "PASS: Rocq theorem and C++ examples";
        0)

let () =
  let mode = if Array.length Sys.argv = 2 then parse_mode Sys.argv.(1) else None in
  match mode with
  | None ->
      prerr_endline "Usage: pipeline good|bad-proof|bad-ir|assumption|bad-cpp";
      exit 2
  | Some mode -> (
      try exit (pipeline mode) with
      | Unix.Unix_error (error, operation, argument) ->
          exit (fail (Printf.sprintf "%s: %s: %s" operation argument (Unix.error_message error)))
      | Sys_error message -> exit (fail message))
