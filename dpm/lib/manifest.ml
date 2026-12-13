type package = {
  name : string;
  version : string;
  description : string;
  license : string;
  maintainer : string;
  homepage : string;
  path : string;
  sha256 : string;
  size : int;
  depends : string list;
  provides : string list;
  arch : string list;
}

type index = {
  idx_version : int;
  idx_name : string;
  idx_description : string;
  packages : package list;
}

type manifest = {
  m_name : string;
  m_version : string;
  m_description : string;
  m_license : string;
  m_maintainer : string;
  m_homepage : string;
  m_arch : string list;
  m_depends : string list;
  m_provides : string list;
  m_prefix : string;
}

type record = {
  r_name : string;
  r_version : string;
  r_prefix : string;
  r_depends : string list;
  r_files : string list;
  r_hashes : string list;
}

let gstr t k d = match Toml.tab_get t k with Some (Toml.VStr s) -> s | _ -> d
let gint t k d = match Toml.tab_get t k with Some (Toml.VInt i) -> i | _ -> d

let garr t k =
  match Toml.tab_get t k with
  | Some (Toml.VArr l) -> List.filter_map (function Toml.VStr s -> Some s | _ -> None) l
  | _ -> []

let parse_pkg t =
  {
    name = gstr t "name" "";
    version = gstr t "version" "";
    description = gstr t "description" "";
    license = gstr t "license" "";
    maintainer = gstr t "maintainer" "";
    homepage = gstr t "homepage" "";
    path = gstr t "path" "";
    sha256 = gstr t "sha256" "";
    size = gint t "size" 0;
    depends = garr t "depends";
    provides = garr t "provides";
    arch = garr t "arch";
  }

let parse_index content =
  let root = Toml.parse content in
  let packages =
    match Toml.tab_get root "package" with
    | Some (Toml.VArr l) ->
        List.filter_map (function Toml.VTab _ as t -> Some (parse_pkg t) | _ -> None) l
    | _ -> []
  in
  {
    idx_version = gint root "version" 1;
    idx_name = gstr root "name" "";
    idx_description = gstr root "description" "";
    packages;
  }

let parse_manifest content =
  let root = Toml.parse content in
  let prefix =
    match Toml.tab_get root "install" with
    | Some t -> gstr t "prefix" "/usr"
    | None -> "/usr"
  in
  {
    m_name = gstr root "name" "";
    m_version = gstr root "version" "";
    m_description = gstr root "description" "";
    m_license = gstr root "license" "";
    m_maintainer = gstr root "maintainer" "";
    m_homepage = gstr root "homepage" "";
    m_arch = garr root "arch";
    m_depends = garr root "depends";
    m_provides = garr root "provides";
    m_prefix = prefix;
  }

let parse_record content =
  let root = Toml.parse content in
  {
    r_name = gstr root "name" "";
    r_version = gstr root "version" "";
    r_prefix = gstr root "prefix" "/usr";
    r_depends = garr root "depends";
    r_files = garr root "files";
    r_hashes = garr root "hashes";
  }

let q s = Printf.sprintf "\"%s\"" (String.escaped s)

let arr items = "[" ^ String.concat ", " (List.map q items) ^ "]"

let record_to_string r =
  Printf.sprintf
    "name = %s\nversion = %s\nprefix = %s\ndepends = %s\nfiles = %s\nhashes = %s\n"
    (q r.r_name) (q r.r_version) (q r.r_prefix)
    (arr r.r_depends) (arr r.r_files) (arr r.r_hashes)
