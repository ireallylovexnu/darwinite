open Dpm_lib

let version = "DPM 0.1.0 (Darwinite Package Management)"

let default_repo =
  "https://raw.githubusercontent.com/ireallylovexnu/darwinite-repo/main/index.toml"

let print_help () =
  Printf.printf
    "DPM - Darwinite Package Management\n\
     usage: DPM <command> [options] [args]\n\n\
     commands:\n\
     \  update                 refresh index.toml from the repository\n\
     \  search <terms>         search the index\n\
     \  info <name>            show package details\n\
     \  list [installed]       list available (or installed) packages\n\
     \  install <name>...      install packages and dependencies\n\
     \  remove <name>...       remove installed packages\n\
     \  upgrade                upgrade all installed packages\n\
     \  files <name>           list files owned by an installed package\n\
     \  owns <path>            show which installed package owns a path\n\
     \  provides <name>        show package that provides a name\n\
     \  verify [name]...       check installed files against recorded hashes\n\
     \  build <dir>            pack a package directory into a .dpm\n\
     \  doctor                 check dpac/curl and database paths\n\
     \  version                print version\n\n\
     options:\n\
     \  --root <dir>           install root (default /)\n\
     \  --db <dir>             database dir (default <root>/var/lib/dpm)\n\
     \  --cache <dir>          cache dir (default <root>/var/cache/dpm)\n\
     \  --repo <url|path>      repository or index.toml (default GitHub)\n\
     \  --force, -f            reinstall even if present\n\
     \  --yes, -y              assume yes\n"

let () =
  let root = ref "/" in
  let db_opt = ref None in
  let cache_opt = ref None in
  let repo = ref default_repo in
  let force = ref false in
  let yes = ref false in
  let pos = ref [] in

  let set_prefixed a pat setter =
    let lp = String.length pat in
    if Util.starts_with ~prefix:pat a then begin
      setter (String.sub a lp (String.length a - lp));
      true
    end else false
  in

  let rec parse = function
    | [] -> ()
    | "--root" :: v :: rest -> root := v; parse rest
    | "--db" :: v :: rest -> db_opt := Some v; parse rest
    | "--cache" :: v :: rest -> cache_opt := Some v; parse rest
    | "--repo" :: v :: rest -> repo := v; parse rest
    | ("--force" | "-f") :: rest -> force := true; parse rest
    | ("--yes" | "-y") :: rest -> yes := true; parse rest
    | ("--help" | "-h") :: _ -> print_help (); exit 0
    | "--version" :: _ -> print_endline version; exit 0
    | a :: rest when set_prefixed a "--root=" (fun v -> root := v) -> parse rest
    | a :: rest when set_prefixed a "--db=" (fun v -> db_opt := Some v) -> parse rest
    | a :: rest when set_prefixed a "--cache=" (fun v -> cache_opt := Some v) -> parse rest
    | a :: rest when set_prefixed a "--repo=" (fun v -> repo := v) -> parse rest
    | a :: _ when String.length a > 0 && a.[0] = '-' ->
        Printf.eprintf "DPM: unknown option %s\n" a; exit 2
    | a :: rest -> pos := a :: !pos; parse rest
  in
  parse (Array.to_list Sys.argv |> List.tl);
  let pos = List.rev !pos in

  let db = match !db_opt with Some d -> d | None -> Filename.concat !root "var/lib/dpm" in
  let cache =
    match !cache_opt with Some c -> c | None -> Filename.concat !root "var/cache/dpm"
  in
  let base = Repo.normalize !repo in
  let ctx : Install.ctx =
    { root = !root; db; cache; base; force = !force }
  in

  let load_index () =
    let p = Filename.concat db "index.toml" in
    if not (Sys.file_exists p) then begin
      Printf.eprintf "DPM: no index at %s. Run 'DPM update' first.\n" p;
      exit 1
    end;
    Manifest.parse_index (Util.read_file p)
  in

  let installed () = Install.installed_table ctx in

  let cmd_update () =
    Util.mkdir_p db;
    let dest = Filename.concat db "index.toml" in
    let url = Repo.index_url base in
    Printf.printf "fetching %s\n" url;
    if Repo.fetch url dest <> 0 then begin
      Printf.eprintf "DPM: failed to fetch index\n"; exit 1
    end;
    let idx = Manifest.parse_index (Util.read_file dest) in
    Printf.printf "updated: %d package(s)\n" (List.length idx.packages)
  in

  let sorted_best idx =
    let best = Resolve.best_map idx in
    Hashtbl.to_seq best |> List.of_seq
    |> List.sort (fun (a, _) (b, _) -> compare a b)
    |> List.map snd
  in

  let cmd_install names =
    let idx = load_index () in
    let inst = installed () in
    let pkgs = Resolve.resolve idx names ~installed:inst ~force:!force in
    if pkgs = [] then print_endline "nothing to do (already installed; use --force)"
    else begin
      List.iter
        (fun (p : Manifest.package) -> Printf.printf "plan: %s %s\n" p.name p.version)
        pkgs;
      List.iter (fun p -> Install.install_pkg ctx p) pkgs
    end
  in

  let cmd_upgrade () =
    let idx = load_index () in
    let best = Resolve.best_map idx in
    let inst = installed () in
    let outdated =
      Hashtbl.fold
        (fun name ver acc ->
          match Resolve.latest best name with
          | Some p when Resolve.compare_versions p.version ver > 0 -> name :: acc
          | _ -> acc)
        inst []
    in
    if outdated = [] then print_endline "everything is up to date"
    else begin
      let inst' = Hashtbl.copy inst in
      List.iter (fun n -> Hashtbl.remove inst' n) outdated;
      let pkgs = Resolve.resolve idx outdated ~installed:inst' ~force:false in
      List.iter (fun p -> Install.install_pkg ctx p) pkgs
    end
  in

  let run () =
    match pos with
    | [] -> print_help ()
    | ("help" | "--help") :: _ -> print_help ()
    | ("version" | "--version") :: _ -> print_endline version
    | "doctor" :: _ ->
        let dpac = Install.dpac_cmd () in
        let dpac_ok = Sys.command (Printf.sprintf "command -v %s >/dev/null 2>&1" (Filename.quote dpac)) = 0 in
        let curl_ok = Sys.command "command -v curl >/dev/null 2>&1" = 0 in
        Printf.printf "dpac:  %s (%s)\n" (if dpac_ok then "ok" else "missing") dpac;
        Printf.printf "curl:  %s\n" (if curl_ok then "ok" else "missing");
        Printf.printf "root:  %s\n" ctx.root;
        Printf.printf "db:    %s\n" ctx.db;
        Printf.printf "cache: %s\n" ctx.cache;
        Printf.printf "repo:  %s\n" ctx.base;
        if not dpac_ok || not curl_ok then exit 1
    | "update" :: _ -> cmd_update ()
    | "search" :: terms ->
        let idx = load_index () in
        let needle = String.lowercase_ascii (String.concat " " terms) in
        List.iter
          (fun (p : Manifest.package) ->
            let hay = String.lowercase_ascii (p.name ^ " " ^ p.description ^ " " ^ String.concat " " p.provides) in
            if Util.contains ~needle hay
            then Printf.printf "%-20s %-10s %s\n" p.name p.version p.description)
          (sorted_best idx)
    | "info" :: name :: _ ->
        let idx = load_index () in
        (match Resolve.latest (Resolve.provider_map idx) name with
         | None -> Printf.eprintf "DPM: no such package: %s\n" name; exit 1
         | Some (p : Manifest.package) ->
             Printf.printf "name:        %s\n" p.name;
             Printf.printf "version:     %s\n" p.version;
             Printf.printf "description: %s\n" p.description;
             Printf.printf "license:     %s\n" p.license;
             Printf.printf "maintainer:  %s\n" p.maintainer;
             Printf.printf "homepage:    %s\n" p.homepage;
             Printf.printf "arch:        %s\n" (String.concat " " p.arch);
             Printf.printf "depends:     %s\n" (String.concat " " p.depends);
             let inst = installed () in
             (match Hashtbl.find_opt inst p.name with
              | Some v -> Printf.printf "installed:   %s\n" v
              | None -> Printf.printf "installed:   no\n"))
    | "list" :: rest ->
        if List.mem "installed" rest || List.mem "--installed" rest then begin
          let inst = installed () in
          Hashtbl.to_seq inst |> List.of_seq |> List.sort compare
          |> List.iter (fun (n, v) -> Printf.printf "%-20s %s\n" n v)
        end else begin
          let idx = load_index () in
          List.iter
            (fun (p : Manifest.package) ->
              Printf.printf "%-20s %-10s %s\n" p.name p.version p.description)
            (sorted_best idx)
        end
    | "install" :: names -> cmd_install names
    | ("remove" | "uninstall") :: names ->
        List.iter (fun n -> Install.remove_pkg ctx n) names
    | "upgrade" :: _ -> cmd_upgrade ()
    | "provides" :: name :: _ ->
        let idx = load_index () in
        (match Resolve.latest (Resolve.provider_map idx) name with
         | None -> Printf.eprintf "DPM: no provider for %s\n" name; exit 1
         | Some p -> Printf.printf "%s %s\n" p.name p.version)
    | "files" :: name :: _ ->
        (match Install.files_of ctx name with
         | None -> Printf.eprintf "DPM: %s is not installed\n" name; exit 1
         | Some r -> List.iter print_endline r.Manifest.r_files)
    | "owns" :: path :: _ ->
        (match Install.package_owner ctx path with
         | Some n -> print_endline n
         | None -> Printf.eprintf "DPM: no owner for %s\n" path; exit 1)
    | "owns" :: [] ->
        Printf.eprintf "DPM: owns requires a path\n"; exit 2
    | "verify" :: names ->
        let inst = installed () in
        let targets =
          if names = [] then Hashtbl.to_seq_keys inst |> List.of_seq else names
        in
        let ok =
          List.fold_left
            (fun acc n ->
              let good = Install.verify_pkg ctx n in
              good && acc)
            true targets
        in
        if not ok then exit 1
    | "build" :: dir :: _ ->
        let m =
          Manifest.parse_manifest (Util.read_file (Filename.concat dir "package.toml"))
        in
        if m.m_name = "" || m.m_version = "" then begin
          Printf.eprintf "DPM: package.toml needs name and version\n"; exit 1
        end;
        let out = Filename.concat dir (m.m_name ^ "-" ^ m.m_version ^ ".dpm") in
        let cmd =
          Printf.sprintf "%s pack %s %s" (Filename.quote (Install.dpac_cmd ()))
            (Filename.quote dir) (Filename.quote out)
        in
        if Sys.command cmd <> 0 then begin
          Printf.eprintf "DPM: dpac failed\n"; exit 1
        end;
        Printf.printf "built %s\n" out
    | cmd :: _ ->
        Printf.eprintf "DPM: unknown command '%s'\n" cmd;
        print_help ();
        exit 2
  in

  try run () with
  | Failure msg -> Printf.eprintf "DPM: %s\n" msg; exit 1
  | Toml.Error msg -> Printf.eprintf "DPM: TOML error: %s\n" msg; exit 1
  | Sys_error msg -> Printf.eprintf "DPM: %s\n" msg; exit 1
