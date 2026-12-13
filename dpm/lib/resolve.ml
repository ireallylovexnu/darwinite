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

let provider_map (idx : Manifest.index) =
  let tbl = Hashtbl.create 64 in
  let add key (p : Manifest.package) =
    match Hashtbl.find_opt tbl key with
    | None -> Hashtbl.replace tbl key p
    | Some q ->
        if compare_versions p.version q.version > 0 then Hashtbl.replace tbl key p
  in
  List.iter
    (fun (p : Manifest.package) ->
      add p.name p;
      List.iter (fun pr -> add pr p) p.provides)
    idx.packages;
  tbl

let latest tbl name = Hashtbl.find_opt tbl name

let resolve (idx : Manifest.index) roots
    ~(installed : (string, string) Hashtbl.t) ~force =
  let providers = provider_map idx in
  let visited = Hashtbl.create 64 in
  let visiting = Hashtbl.create 64 in
  let order = ref [] in
  let rec visit name =
    match Hashtbl.find_opt providers name with
    | None -> failwith ("unknown package '" ^ name ^ "'")
    | Some p ->
        let actual = p.name in
        if (not force) && Hashtbl.mem installed actual then ()
        else if Hashtbl.mem visited actual then ()
        else begin
          if Hashtbl.mem visiting actual then
            failwith ("dependency cycle at '" ^ actual ^ "'");
          Hashtbl.replace visiting actual ();
          List.iter visit p.depends;
          Hashtbl.remove visiting actual;
          Hashtbl.replace visited actual ();
          order := p :: !order
        end
  in
  List.iter visit roots;
  List.rev !order
