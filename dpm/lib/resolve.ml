let version_parts v = String.split_on_char '.' v

let rec cmp_parts a b =
  match a, b with
  | [], [] -> 0
  | [], _ -> -1
  | _, [] -> 1
  | x :: xs, y :: ys ->
      let c =
        try compare (int_of_string x) (int_of_string y)
        with _ -> compare x y
      in
      if c = 0 then cmp_parts xs ys else c

let compare_versions a b = cmp_parts (version_parts a) (version_parts b)

let best_map (idx : Manifest.index) =
  let tbl = Hashtbl.create 64 in
  List.iter
    (fun (p : Manifest.package) ->
      match Hashtbl.find_opt tbl p.name with
      | None -> Hashtbl.replace tbl p.name p
      | Some q ->
          if compare_versions p.version q.version > 0 then
            Hashtbl.replace tbl p.name p)
    idx.packages;
  tbl

let latest tbl name = Hashtbl.find_opt tbl name

let resolve (idx : Manifest.index) roots
    ~(installed : (string, string) Hashtbl.t) ~force =
  let best = best_map idx in
  let visited = Hashtbl.create 64 in
  let visiting = Hashtbl.create 64 in
  let order = ref [] in
  let rec visit name =
    if (not force) && Hashtbl.mem installed name then ()
    else if Hashtbl.mem visited name then ()
    else begin
      if Hashtbl.mem visiting name then
        failwith ("dependency cycle at '" ^ name ^ "'");
      match Hashtbl.find_opt best name with
      | None -> failwith ("unknown package '" ^ name ^ "'")
      | Some p ->
          Hashtbl.replace visiting name ();
          List.iter visit p.depends;
          Hashtbl.remove visiting name;
          Hashtbl.replace visited name ();
          order := p :: !order
    end
  in
  List.iter visit roots;
  List.rev !order
