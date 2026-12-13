let is_remote s =
  Util.starts_with ~prefix:"http://" s || Util.starts_with ~prefix:"https://" s

let normalize repo =
  if Filename.basename repo = "index.toml" then Filename.dirname repo else repo

let join base rel =
  let rel = Util.strip_leading_slash rel in
  if is_remote base then begin
    let b = if Util.ends_with ~suffix:"/" base then base else base ^ "/" in
    b ^ rel
  end else
    Filename.concat base rel

let index_url base = join base "index.toml"

let fetch url dest =
  Util.mkdir_p (Filename.dirname dest);
  if is_remote url then
    Sys.command
      (Printf.sprintf "curl -fsSL %s -o %s"
         (Filename.quote url) (Filename.quote dest))
  else begin
    let p =
      if Util.starts_with ~prefix:"file://" url then
        String.sub url 7 (String.length url - 7)
      else url
    in
    try Util.copy_file p dest; 0 with _ -> 1
  end
