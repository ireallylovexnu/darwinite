open Dpm_lib

let () =
  let index_src =
    "version = 1\n\
     name = \"t\"\n\
     [[package]]\n\
     name = \"a\"\nversion = \"1.0\"\ndepends = [\"b\"]\ndescription = \"A\"\n\
     [[package]]\n\
     name = \"b\"\nversion = \"2.0\"\ndepends = []\ndescription = \"B\"\n"
  in
  let idx = Manifest.parse_index index_src in
  assert (List.length idx.packages = 2);
  assert (Resolve.compare_versions "1.10.0" "1.9.0" > 0);
  assert (Resolve.compare_versions "2.0" "2.0" = 0);
  let inst = Hashtbl.create 1 in
  let order = Resolve.resolve idx ["a"] ~installed:inst ~force:false in
  let names = List.map (fun (p : Manifest.package) -> p.name) order in
  assert (names = ["b"; "a"]);
  let m = Manifest.parse_manifest "name=\"x\"\nversion=\"1\"\n[install]\nprefix=\"/opt/x\"\n" in
  assert (m.m_prefix = "/opt/x");
  print_endline "dpm tests passed"
