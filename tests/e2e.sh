#!/bin/sh
set -eu

DPAC="${1:-dpac/build/dpac}"
DPM="${2:-dpm/_build/default/bin/dpm.exe}"
ROOT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
cd "$ROOT_DIR"

[ -x "$DPAC" ] || { echo "e2e: missing dpac at $DPAC" >&2; exit 1; }
[ -x "$DPM" ] || { echo "e2e: missing dpm at $DPM" >&2; exit 1; }

DPAC_ABS="$ROOT_DIR/$DPAC"
DPM_ABS="$ROOT_DIR/$DPM"
export DPM_DPAC="$DPAC_ABS"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

REPO="$TMP/repo"
mkdir -p "$REPO/packages/libfoo/lib"
mkdir -p "$REPO/packages/app/bin" "$REPO/packages/app/share/app"

printf 'libfoo payload\n' > "$REPO/packages/libfoo/lib/libfoo.txt"
cat > "$REPO/packages/libfoo/package.toml" <<'EOF'
name = "libfoo"
version = "1.0.0"
description = "e2e library"
license = "BSD-2-Clause"
depends = []
provides = ["libfoo"]

[install]
prefix = "/usr"
EOF

printf '#!/bin/sh\necho app\n' > "$REPO/packages/app/bin/app"
chmod +x "$REPO/packages/app/bin/app"
printf 'app readme\n' > "$REPO/packages/app/share/app/README"
cat > "$REPO/packages/app/package.toml" <<'EOF'
name = "app"
version = "1.0.0"
description = "e2e application depending on libfoo"
license = "BSD-2-Clause"
depends = ["libfoo"]
provides = ["app"]

[install]
prefix = "/usr"
EOF

sha() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | cut -d' ' -f1
  else
    shasum -a 256 "$1" | cut -d' ' -f1
  fi
}

fsize() {
  if stat -c%s "$1" >/dev/null 2>&1; then
    stat -c%s "$1"
  else
    stat -f%z "$1"
  fi
}

"$DPAC_ABS" pack "$REPO/packages/libfoo" "$REPO/packages/libfoo/libfoo-1.0.0.dpm" >/dev/null 2>&1
"$DPAC_ABS" pack "$REPO/packages/app" "$REPO/packages/app/app-1.0.0.dpm" >/dev/null 2>&1

write_entry() {
  name="$1"; ver="$2"; desc="$3"; dep="$4"
  rel="packages/$name/$name-$ver.dpm"
  printf '[[package]]\n'
  printf 'name = "%s"\n' "$name"
  printf 'version = "%s"\n' "$ver"
  printf 'description = "%s"\n' "$desc"
  printf 'license = "BSD-2-Clause"\n'
  printf 'path = "%s"\n' "$rel"
  printf 'sha256 = "%s"\n' "$(sha "$REPO/$rel")"
  printf 'size = %s\n' "$(fsize "$REPO/$rel")"
  printf 'depends = %s\n' "$dep"
  printf 'provides = ["%s"]\n' "$name"
  printf 'arch = ["x86_64", "arm64"]\n\n'
}

{
  printf 'version = 1\nname = "e2e"\ndescription = "e2e repository"\n\n'
  write_entry libfoo 1.0.0 "e2e library" "[]"
  write_entry app 1.0.0 "e2e application" '["libfoo"]'
} > "$REPO/index.toml"

RUN_ROOT="$TMP/root"
dpm() { "$DPM_ABS" --root "$RUN_ROOT" --repo "$REPO/index.toml" --yes "$@"; }

dpm update >/dev/null
dpm install app >/dev/null

test -f "$RUN_ROOT/usr/bin/app"
test -f "$RUN_ROOT/usr/lib/libfoo.txt"
test -f "$RUN_ROOT/usr/share/app/README"

dpm list installed | grep -q app
dpm list installed | grep -q libfoo
dpm files libfoo | grep -q 'usr/lib/libfoo.txt'
dpm owns usr/lib/libfoo.txt | grep -q '^libfoo$'
dpm owns /usr/lib/libfoo.txt | grep -q '^libfoo$'
dpm verify app libfoo >/dev/null

printf 'tampered\n' > "$RUN_ROOT/usr/share/app/README"
if dpm verify app >/dev/null 2>&1; then
  echo "e2e: verify should have detected the modified file" >&2
  exit 1
fi
printf 'app readme\n' > "$RUN_ROOT/usr/share/app/README"
dpm verify app >/dev/null

if dpm remove libfoo >/dev/null 2>&1; then
  echo "e2e: removing a required package should have failed" >&2
  exit 1
fi
test -f "$RUN_ROOT/usr/lib/libfoo.txt"

dpm remove app >/dev/null
test ! -e "$RUN_ROOT/usr/bin/app"
test -f "$RUN_ROOT/usr/lib/libfoo.txt"

dpm remove libfoo >/dev/null
test ! -e "$RUN_ROOT/usr/lib/libfoo.txt"
test ! -e "$RUN_ROOT/usr/lib"
test ! -e "$RUN_ROOT/usr/bin"
test ! -e "$RUN_ROOT/usr/share/app"

dpm install app >/dev/null
test -f "$RUN_ROOT/usr/lib/libfoo.txt"

printf 'libfoo payload v2\n' > "$REPO/packages/libfoo/lib/libfoo.txt"
cat > "$REPO/packages/libfoo/package.toml" <<'EOF'
name = "libfoo"
version = "1.1.0"
description = "e2e library"
license = "BSD-2-Clause"
depends = []
provides = ["libfoo"]

[install]
prefix = "/usr"
EOF
"$DPAC_ABS" pack "$REPO/packages/libfoo" "$REPO/packages/libfoo/libfoo-1.1.0.dpm" >/dev/null 2>&1

{
  printf 'version = 1\nname = "e2e"\ndescription = "e2e repository"\n\n'
  write_entry libfoo 1.1.0 "e2e library" "[]"
  write_entry app 1.0.0 "e2e application" '["libfoo"]'
} > "$REPO/index.toml"

dpm update >/dev/null
dpm upgrade >/dev/null
dpm list installed | grep -q 'libfoo'
grep -q 'v2' "$RUN_ROOT/usr/lib/libfoo.txt"
dpm verify libfoo >/dev/null

echo "e2e tests passed"
