#!/bin/sh
set -eu

usage() {
  echo "usage: mkpkg.sh <init|check|lipo|pack> ..." >&2
  exit 2
}

die() { echo "mkpkg: $*" >&2; exit 1; }

need() { command -v "$1" >/dev/null 2>&1 || die "missing $1"; }

cmd_init() {
  dir="${1:?dir}"; name="${2:?name}"; ver="${3:?version}"
  mkdir -p "$dir/bin" "$dir/share/$name"
  cat > "$dir/package.toml" <<EOF
name = "$name"
version = "$ver"
description = ""
license = ""
maintainer = "ireallylovexnu"
homepage = ""
arch = ["x86_64", "arm64"]
depends = []
provides = ["$name"]

[install]
prefix = "/usr"
EOF
  echo "$dir"
}

cmd_check() {
  dir="${1:?dir}"
  [ -d "$dir" ] || die "not a directory: $dir"
  [ -f "$dir/package.toml" ] || die "missing $dir/package.toml"
  bad=0
  found=0
  for f in $(find "$dir" -type f | sort); do
    case "$f" in *.dpm|*/package.toml) continue ;; esac
    info=$(file -b "$f" 2>/dev/null || true)
    case "$info" in
      *ELF* )
        echo "ELF (XNU packages must be Mach-O): $f" >&2
        bad=1
        ;;
      *Mach-O* )
        found=1
        ;;
    esac
  done
  [ "$bad" -eq 0 ] || die "package contains ELF binaries"
  if [ -d "$dir/bin" ] && [ "$found" -eq 0 ]; then
    if [ "${ALLOW_NON_MACHO:-}" = "1" ]; then
      echo "warn: no Mach-O binaries found (ALLOW_NON_MACHO=1)" >&2
    else
      die "no Mach-O binaries found under $dir (expected XNU/Darwin binaries; set ALLOW_NON_MACHO=1 for data/meta packages)"
    fi
  fi
  echo "ok"
}

cmd_lipo() {
  out="${1:?out}"
  shift
  [ $# -ge 2 ] || die "lipo needs <out> <inputs...>"
  lipo="${LIPO:-}"
  if [ -z "$lipo" ]; then
    for c in llvm-lipo /usr/lib/llvm-21/bin/llvm-lipo /usr/lib/llvm-20/bin/llvm-lipo /usr/lib/llvm-18/bin/llvm-lipo lipo; do
      if command -v "$c" >/dev/null 2>&1; then lipo="$c"; break; fi
    done
  fi
  [ -n "$lipo" ] || die "no llvm-lipo/lipo found (set LIPO=...)"
  "$lipo" -create -output "$out" "$@"
  chmod 755 "$out"
  file -b "$out"
}

cmd_pack() {
  dir="${1:?dir}"
  out="${2:-}"
  dpac="${DPAC_BIN:-$(command -v dpac 2>/dev/null || echo /home/keru/darwinite/dpac/build/dpac)}"
  [ -x "$dpac" ] || die "dpac not found (set DPAC_BIN)"
  cmd_check "$dir" >/dev/null
  name=$(grep '^name' "$dir/package.toml" | head -1 | sed 's/.*= *"\(.*\)"/\1/')
  ver=$(grep '^version' "$dir/package.toml" | head -1 | sed 's/.*= *"\(.*\)"/\1/')
  [ -n "$name" ] && [ -n "$ver" ] || die "package.toml missing name/version"
  [ -n "$out" ] || out="$dir/$name-$ver.dpm"
  DPAC_LEVEL="${DPAC_LEVEL:-12}" "$dpac" pack "$dir" "$out"
}

[ $# -ge 1 ] || usage
cmd="$1"; shift
case "$cmd" in
  init) cmd_init "$@" ;;
  check) cmd_check "$@" ;;
  lipo) cmd_lipo "$@" ;;
  pack) cmd_pack "$@" ;;
  *) usage ;;
esac
