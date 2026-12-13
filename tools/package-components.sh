#!/bin/sh
set -eu

ROOT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
OUT="${1:-$ROOT_DIR/dist/packages}"
DPAC_BIN="${DPAC_BIN:-$ROOT_DIR/dpac/build/dpac}"
VERSION="${VERSION:-0.1.0}"

[ -x "$DPAC_BIN" ] || { echo "package-components: missing dpac at $DPAC_BIN" >&2; exit 1; }

mkdir -p "$OUT"

make_pkg() {
  name="$1"
  desc="$2"
  prefix="$3"
  shift 3
  dir="$OUT/$name"
  rm -rf "$dir"
  mkdir -p "$dir"
  cat > "$dir/package.toml" <<EOF
name = "$name"
version = "$VERSION"
description = "$desc"
license = "BSD-2-Clause"
maintainer = "ireallylovexnu"
homepage = "https://github.com/ireallylovexnu/darwinite"
arch = ["x86_64", "arm64"]
depends = []
provides = ["$name"]

[install]
prefix = "$prefix"
EOF
  for spec in "$@"; do
    src="${spec%%:*}"
    dst="${spec#*:}"
    mkdir -p "$dir/$(dirname "$dst")"
    cp "$src" "$dir/$dst"
    if [ -x "$src" ]; then chmod 755 "$dir/$dst"; fi
  done
  "$DPAC_BIN" pack "$dir" "$dir/$name-$VERSION.dpm" >/dev/null
  echo "built $dir/$name-$VERSION.dpm"
}

make_pkg dpac "Darwinite .dpm archive codec" "/usr" \
  "$ROOT_DIR/dpac/build/dpac:bin/dpac"

make_pkg dpm "Darwinite Package Management system" "/usr" \
  "$ROOT_DIR/dpm/_build/default/bin/dpm.exe:bin/dpm"

make_pkg darwinite-init "dinit-style service manager for Darwinite" "/" \
  "$ROOT_DIR/init/build/darwinite-init:sbin/darwinite-init"

make_pkg darwinite-installer "Graphical installer for Darwinite" "/usr" \
  "$ROOT_DIR/installer/build/darwinite-installer:bin/darwinite-installer" \
  "$ROOT_DIR/tools/darwinite-bootctl:sbin/darwinite-bootctl" \
  "$ROOT_DIR/tools/darwinite-config:sbin/darwinite-config"
