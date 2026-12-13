type ctx = {
  root : string;
  db : string;
  cache : string;
  base : string;
  force : bool;
}

let installed_dir ctx = Filename.concat ctx.db "installed"
let record_path ctx name = Filename.concat (installed_dir ctx) (name ^ ".toml")

let ensure ctx =
  Util.mkdir_p (installed_dir ctx);
  Util.mkdir_p ctx.cache

let installed_table ctx =
  let tbl = Hashtbl.create 32 in
  let d = installed_dir ctx in
  if Sys.file_exists d then
    Array.iter
      (fun f ->
        if Filename.check_suffix f ".toml" then
          try
            let r = Manifest.parse_record (Util.read_file (Filename.concat d f)) in
            Hashtbl.replace tbl r.r_name r.r_version
          with _ -> ())
      (Sys.readdir d);
  tbl

let installed_records ctx =
  let d = installed_dir ctx in
  if not (Sys.file_exists d) then []
  else
    Array.to_list (Sys.readdir d)
    |> List.filter (fun f -> Filename.check_suffix f ".toml")
    |> List.filter_map (fun f ->
           try Some (Manifest.parse_record (Util.read_file (Filename.concat d f)))
           with _ -> None)

let prune_empty ctx rel =
  let rec up dir =
    if dir <> ctx.root && Util.starts_with ~prefix:ctx.root dir then
      try
        Unix.rmdir dir;
        up (Filename.dirname dir)
      with _ -> ()
  in
  up (Filename.dirname (Filename.concat ctx.root rel))

let dpac_cmd () = try Sys.getenv "DPM_DPAC" with Not_found -> "dpac"

let fetch_package_toml ctx (pkg : Manifest.package) =
  let rel = Filename.concat (Filename.dirname pkg.path) "package.toml" in
  let dest = Filename.concat ctx.cache (pkg.name ^ ".package.toml") in
  try
    if Repo.fetch (Repo.join ctx.base rel) dest = 0 then
      Some (Manifest.parse_manifest (Util.read_file dest))
    else None
  with _ -> None

let install_pkg ctx (pkg : Manifest.package) =
  ensure ctx;
  let archive = Filename.concat ctx.cache (Filename.basename pkg.path) in
  let need_download =
    (not (Sys.file_exists archive))
    || (try Util.sha256_file archive <> String.lowercase_ascii pkg.sha256
        with _ -> true)
  in
  if need_download then begin
    let url = Repo.join ctx.base pkg.path in
    Printf.printf "  fetch %s\n" url;
    if Repo.fetch url archive <> 0 then failwith ("download failed: " ^ url)
  end;
  if pkg.sha256 <> "" then begin
    let got = Util.sha256_file archive in
    if got <> String.lowercase_ascii pkg.sha256 then
      failwith (Printf.sprintf "sha256 mismatch for %s (%s)" pkg.name got)
  end;
  let prefix =
    match fetch_package_toml ctx pkg with
    | Some m when m.m_prefix <> "" -> m.m_prefix
    | _ -> "/usr"
  in
  let tmp = Filename.concat ctx.cache (pkg.name ^ ".unpack") in
  Util.rm_rf tmp;
  Util.mkdir_p tmp;
  let cmd =
    Printf.sprintf "%s unpack %s %s" (Filename.quote (dpac_cmd ()))
      (Filename.quote archive) (Filename.quote tmp)
  in
  if Sys.command cmd <> 0 then failwith ("dpac unpack failed for " ^ pkg.name);
  let prefix_rel = Util.strip_leading_slash prefix in
  let destroot =
    if prefix_rel = "" then ctx.root else Filename.concat ctx.root prefix_rel
  in
  Util.mkdir_p destroot;
  let files = ref [] in
  let rec walk rel =
    let dir = if rel = "" then tmp else Filename.concat tmp rel in
    let entries = Sys.readdir dir in
    Array.sort compare entries;
    Array.iter
      (fun e ->
        let rel2 = if rel = "" then e else Filename.concat rel e in
        let s = Filename.concat tmp rel2 in
        let st = Unix.lstat s in
        match st.Unix.st_kind with
        | Unix.S_DIR ->
            Util.mkdir_p (Filename.concat destroot rel2);
            walk rel2
        | _ ->
            if rel2 <> "package.toml" then begin
              let dst = Filename.concat destroot rel2 in
              Util.copy_tree s dst;
              let relroot =
                if prefix_rel = "" then rel2 else Filename.concat prefix_rel rel2
              in
              let h = try Util.sha256_file dst with _ -> "" in
              files := (relroot, h) :: !files
            end)
      entries
  in
  walk "";
  let entries = List.rev !files in
  let rec_ =
    {
      Manifest.r_name = pkg.name;
      r_version = pkg.version;
      r_prefix = prefix;
      r_depends = pkg.depends;
      r_files = List.map fst entries;
      r_hashes = List.map snd entries;
    }
  in
  Util.write_file (record_path ctx pkg.name) (Manifest.record_to_string rec_);
  Util.rm_rf tmp;
  Printf.printf "installed %s %s (%d files)\n" pkg.name pkg.version
    (List.length rec_.r_files)

let remove_pkg ctx name =
  let path = record_path ctx name in
  if not (Sys.file_exists path) then Printf.printf "%s is not installed\n" name
  else begin
    let dependents =
      installed_records ctx
      |> List.filter (fun r -> r.Manifest.r_name <> name && List.mem name r.r_depends)
    in
    if dependents <> [] && not ctx.force then
      failwith
        (Printf.sprintf "%s is required by %s (use --force)" name
           (String.concat ", " (List.map (fun r -> r.Manifest.r_name) dependents)));
    let r = Manifest.parse_record (Util.read_file path) in
    List.iter
      (fun rel ->
        Util.rm_rf (Filename.concat ctx.root rel);
        prune_empty ctx rel)
      (List.rev r.r_files);
    Util.rm_rf path;
    Printf.printf "removed %s %s\n" r.r_name r.r_version
  end

let files_of ctx name =
  let path = record_path ctx name in
  if not (Sys.file_exists path) then None
  else Some (Manifest.parse_record (Util.read_file path))

let package_owner ctx relpath =
  let needle = Util.strip_leading_slash relpath in
  let found = ref None in
  List.iter
    (fun (r : Manifest.record) ->
      if !found = None && List.exists (fun f -> f = needle) r.r_files then
        found := Some r.r_name)
    (installed_records ctx);
  !found

let verify_pkg ctx name =
  match files_of ctx name with
  | None ->
      Printf.printf "%s is not installed\n" name;
      false
  | Some r ->
      let rec check ok files hashes =
        match files, hashes with
        | f :: fs, h :: hs ->
            let path = Filename.concat ctx.root f in
            if not (Sys.file_exists path) then begin
              Printf.printf "missing: %s\n" f;
              check false fs hs
            end
            else begin
              let got = try Util.sha256_file path with _ -> "" in
              if h <> "" && got <> h then begin
                Printf.printf "changed: %s\n" f;
                check false fs hs
              end
              else check ok fs hs
            end
        | _ -> ok
      in
      let ok = check true r.Manifest.r_files r.r_hashes in
      if ok then Printf.printf "%s %s: ok\n" r.r_name r.r_version;
      ok
