let starts_with ~prefix s =
  let lp = String.length prefix in
  String.length s >= lp && String.sub s 0 lp = prefix

let ends_with ~suffix s =
  let ls = String.length suffix and n = String.length s in
  n >= ls && String.sub s (n - ls) ls = suffix

let trim = String.trim

let rec mkdir_p dir =
  if dir = "" || dir = "/" || dir = "." then ()
  else if Sys.file_exists dir then ()
  else begin
    mkdir_p (Filename.dirname dir);
    try Unix.mkdir dir 0o755 with Unix.Unix_error (Unix.EEXIST, _, _) -> ()
  end

let read_file path =
  let ic = open_in_bin path in
  Fun.protect ~finally:(fun () -> close_in_noerr ic) (fun () ->
    let n = in_channel_length ic in
    really_input_string ic n)

let write_file path data =
  mkdir_p (Filename.dirname path);
  let oc = open_out_bin path in
  Fun.protect ~finally:(fun () -> close_out_noerr oc) (fun () ->
    output_string oc data)

let copy_file src dst =
  mkdir_p (Filename.dirname dst);
  let ic = open_in_bin src in
  let n = in_channel_length ic in
  let data = really_input_string ic n in
  close_in_noerr ic;
  let oc = open_out_bin dst in
  output_string oc data;
  close_out_noerr oc;
  (try Unix.chmod dst (Unix.stat src).Unix.st_perm with _ -> ())

let rec copy_tree src dst =
  match (Unix.lstat src).Unix.st_kind with
  | Unix.S_DIR ->
      mkdir_p dst;
      let entries = Sys.readdir src in
      Array.sort compare entries;
      Array.iter (fun e -> copy_tree (Filename.concat src e) (Filename.concat dst e)) entries
  | Unix.S_LNK ->
      let target = Unix.readlink src in
      mkdir_p (Filename.dirname dst);
      (try Unix.symlink target dst with _ -> ())
  | Unix.S_REG -> copy_file src dst
  | _ -> ()

let rec rm_rf path =
  match (try Some (Unix.lstat path) with _ -> None) with
  | None -> ()
  | Some st ->
      (match st.Unix.st_kind with
       | Unix.S_DIR ->
           let entries = try Sys.readdir path with _ -> [||] in
           Array.iter (fun e -> rm_rf (Filename.concat path e)) entries;
           (try Unix.rmdir path with _ -> ())
       | _ -> (try Unix.unlink path with _ -> ()))

let split_ws s =
  String.split_on_char ' ' (String.map (fun c -> if c = '\t' then ' ' else c) s)
  |> List.filter (fun x -> x <> "")

let sha256_file path =
  let cmds = [
    Printf.sprintf "sha256sum %s 2>/dev/null" (Filename.quote path);
    Printf.sprintf "shasum -a 256 %s 2>/dev/null" (Filename.quote path);
    Printf.sprintf "openssl dgst -sha256 -r %s 2>/dev/null" (Filename.quote path);
  ] in
  let run cmd =
    let ic = Unix.open_process_in cmd in
    let line = try input_line ic with End_of_file -> "" in
    ignore (Unix.close_process_in ic);
    match split_ws (String.trim line) with
    | tok :: _ when String.length tok = 64 -> Some (String.lowercase_ascii tok)
    | _ -> None
  in
  let rec go = function
    | [] -> failwith "sha256: no working sha256 tool found"
    | c :: rest -> (match run c with Some h -> h | None -> go rest)
  in
  go cmds

let strip_leading_slash p =
  let rec f i = if i < String.length p && p.[i] = '/' then f (i + 1) else i in
  let i = f 0 in
  String.sub p i (String.length p - i)

let contains ~needle hay =
  let ln = String.length needle and lh = String.length hay in
  if ln = 0 then true
  else
    let rec go i =
      if i + ln > lh then false
      else if String.sub hay i ln = needle then true
      else go (i + 1)
    in
    go 0
