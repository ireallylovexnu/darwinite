type value =
  | VStr of string
  | VInt of int
  | VBool of bool
  | VArr of value list
  | VTab of (string * value) list ref

exception Error of string

let new_tab () = VTab (ref [])

let tab_get t k =
  match t with VTab r -> List.assoc_opt k !r | _ -> None

let tab_set t k v =
  match t with
  | VTab r -> r := (k, v) :: List.remove_assoc k !r
  | _ -> raise (Error "cannot set key on non-table")

let tab_get_or_create t k =
  match tab_get t k with
  | Some (VTab _ as v) -> v
  | Some _ -> raise (Error ("key '" ^ k ^ "' is not a table"))
  | None -> let v = new_tab () in tab_set t k v; v

let append_array_table t k =
  let nt = new_tab () in
  (match tab_get t k with
   | None -> tab_set t k (VArr [nt])
   | Some (VArr l) -> tab_set t k (VArr (l @ [nt]))
   | Some _ -> raise (Error ("key '" ^ k ^ "' is not an array of tables")));
  nt

let utf8_encode buf cp =
  if cp < 0x80 then Buffer.add_char buf (Char.chr cp)
  else if cp < 0x800 then begin
    Buffer.add_char buf (Char.chr (0xC0 lor (cp lsr 6)));
    Buffer.add_char buf (Char.chr (0x80 lor (cp land 0x3F)))
  end else if cp < 0x10000 then begin
    Buffer.add_char buf (Char.chr (0xE0 lor (cp lsr 12)));
    Buffer.add_char buf (Char.chr (0x80 lor ((cp lsr 6) land 0x3F)));
    Buffer.add_char buf (Char.chr (0x80 lor (cp land 0x3F)))
  end else begin
    Buffer.add_char buf (Char.chr (0xF0 lor (cp lsr 18)));
    Buffer.add_char buf (Char.chr (0x80 lor ((cp lsr 12) land 0x3F)));
    Buffer.add_char buf (Char.chr (0x80 lor ((cp lsr 6) land 0x3F)));
    Buffer.add_char buf (Char.chr (0x80 lor (cp land 0x3F)))
  end

let hex_of s i len =
  let v = ref 0 in
  for j = i to i + len - 1 do
    let c = s.[j] in
    let d =
      if c >= '0' && c <= '9' then Char.code c - Char.code '0'
      else if c >= 'a' && c <= 'f' then Char.code c - Char.code 'a' + 10
      else if c >= 'A' && c <= 'F' then Char.code c - Char.code 'A' + 10
      else raise (Error "bad hex in \\u escape")
    in
    v := (!v * 16) + d
  done;
  !v

let parse_basic_string s start =
  let n = String.length s in
  let buf = Buffer.create 16 in
  let rec loop i =
    if i >= n then raise (Error "unterminated string")
    else match s.[i] with
      | '"' -> (Buffer.contents buf, i + 1)
      | '\\' ->
          if i + 1 >= n then raise (Error "unterminated escape");
          (match s.[i + 1] with
           | '"' -> Buffer.add_char buf '"'; loop (i + 2)
           | '\\' -> Buffer.add_char buf '\\'; loop (i + 2)
           | 'n' -> Buffer.add_char buf '\n'; loop (i + 2)
           | 't' -> Buffer.add_char buf '\t'; loop (i + 2)
           | 'r' -> Buffer.add_char buf '\r'; loop (i + 2)
           | 'b' -> Buffer.add_char buf '\b'; loop (i + 2)
           | 'f' -> Buffer.add_char buf '\012'; loop (i + 2)
           | 'u' ->
               if i + 5 >= n then raise (Error "bad \\u escape");
               utf8_encode buf (hex_of s (i + 2) 4); loop (i + 6)
           | c -> Buffer.add_char buf c; loop (i + 2))
      | c -> Buffer.add_char buf c; loop (i + 1)
  in
  loop (start + 1)

let parse_literal_string s start =
  let n = String.length s in
  let buf = Buffer.create 16 in
  let rec loop i =
    if i >= n then raise (Error "unterminated literal string")
    else if s.[i] = '\'' then (Buffer.contents buf, i + 1)
    else (Buffer.add_char buf s.[i]; loop (i + 1))
  in
  loop (start + 1)

let split_top_level s =
  let n = String.length s in
  let parts = ref [] and buf = Buffer.create 16 in
  let depth = ref 0 and in_d = ref false and in_s = ref false and esc = ref false in
  for i = 0 to n - 1 do
    let c = s.[i] in
    if !in_d then begin
      Buffer.add_char buf c;
      if !esc then esc := false
      else if c = '\\' then esc := true
      else if c = '"' then in_d := false
    end else if !in_s then begin
      Buffer.add_char buf c;
      if c = '\'' then in_s := false
    end else begin
      (match c with
       | '"' -> in_d := true; Buffer.add_char buf c
       | '\'' -> in_s := true; Buffer.add_char buf c
       | '[' -> incr depth; Buffer.add_char buf c
       | ']' -> decr depth; Buffer.add_char buf c
       | ',' when !depth = 0 ->
           parts := Buffer.contents buf :: !parts; Buffer.clear buf
       | _ -> Buffer.add_char buf c)
    end
  done;
  parts := Buffer.contents buf :: !parts;
  List.rev !parts

let rec parse_value s =
  let s = String.trim s in
  let n = String.length s in
  if n = 0 then raise (Error "empty value")
  else match s.[0] with
    | '"' ->
        let v, j = parse_basic_string s 0 in
        if String.trim (String.sub s j (n - j)) <> "" then raise (Error "trailing data after string");
        VStr v
    | '\'' ->
        let v, j = parse_literal_string s 0 in
        if String.trim (String.sub s j (n - j)) <> "" then raise (Error "trailing data after string");
        VStr v
    | '[' ->
        if s.[n - 1] <> ']' then raise (Error "unterminated array");
        let inner = String.sub s 1 (n - 2) in
        let items = split_top_level inner |> List.map String.trim |> List.filter (fun x -> x <> "") in
        VArr (List.map parse_value items)
    | _ ->
        if s = "true" then VBool true
        else if s = "false" then VBool false
        else begin
          let clean = String.concat "" (String.split_on_char '_' s) in
          (try VInt (int_of_string clean) with _ -> raise (Error ("bad value: " ^ s)))
        end

let strip_comment line =
  let n = String.length line in
  let in_d = ref false and in_s = ref false and esc = ref false in
  let stop = ref n in
  (try
     for i = 0 to n - 1 do
       let c = line.[i] in
       if !in_d then begin
         if !esc then esc := false
         else if c = '\\' then esc := true
         else if c = '"' then in_d := false
       end else if !in_s then begin
         if c = '\'' then in_s := false
       end else begin
         match c with
         | '"' -> in_d := true
         | '\'' -> in_s := true
         | '#' -> stop := i; raise Exit
         | _ -> ()
       end
     done
   with Exit -> ());
  String.sub line 0 !stop

let rec descend tab = function
  | [] -> tab
  | k :: rest -> descend (tab_get_or_create tab k) rest

let parse content =
  let root = new_tab () in
  let current = ref root in
  let lines = String.split_on_char '\n' content in
  List.iter (fun raw ->
    let line = strip_comment raw |> String.trim in
    if line <> "" then begin
      let n = String.length line in
      if Util.starts_with ~prefix:"[[" line && Util.ends_with ~suffix:"]]" line then begin
        let inner = String.trim (String.sub line 2 (n - 4)) in
        let parts = String.split_on_char '.' inner |> List.map String.trim in
        match List.rev parts with
        | last :: rev_parent ->
            let parent = descend root (List.rev rev_parent) in
            current := append_array_table parent last
        | [] -> raise (Error "empty array-table header")
      end else if line.[0] = '[' then begin
        if line.[n - 1] <> ']' then raise (Error "malformed table header");
        let inner = String.trim (String.sub line 1 (n - 2)) in
        let parts = String.split_on_char '.' inner |> List.map String.trim in
        current := descend root parts
      end else begin
        match String.index_opt line '=' with
        | None -> raise (Error ("expected key = value: " ^ line))
        | Some eq ->
            let key = String.trim (String.sub line 0 eq) in
            let vs = String.trim (String.sub line (eq + 1) (n - eq - 1)) in
            tab_set !current key (parse_value vs)
      end
    end
  ) lines;
  root

let as_string = function VStr s -> Some s | _ -> None
let as_int = function VInt i -> Some i | _ -> None
let as_bool = function VBool b -> Some b | _ -> None
let as_array = function VArr l -> Some l | _ -> None
let as_table = function VTab _ as t -> Some t | _ -> None
