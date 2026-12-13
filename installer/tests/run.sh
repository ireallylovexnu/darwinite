#!/bin/sh
set -eu

BIN="${1:-installer/build/darwinite-installer}"

[ -x "$BIN" ] || { echo "installer: missing $BIN" >&2; exit 1; }

plan() { "$BIN" --plan "$1"; }

nv="$(plan nvidia580)"
printf '%s\n' "$nv" | grep -q 'Image flavor:    nvidia'
printf '%s\n' "$nv" | grep -q 'Filesystem:      APFS'
printf '%s\n' "$nv" | grep -q 'Format EFI (FAT32)'
printf '%s\n' "$nv" | grep -q 'Format root (APFS)'
printf '%s\n' "$nv" | grep -q 'Mount root (APFS)'
printf '%s\n' "$nv" | grep -q 'Install Darwinite base system'
printf '%s\n' "$nv" | grep -q 'Install GPU driver nvidia-580'
printf '%s\n' "$nv" | grep -q 'Install rEFInd'
printf '%s\n' "$nv" | grep -q 'Install Argon desktop'
printf '%s\n' "$nv" | grep -q '\[destructive\] Wipe partition table'

amd="$(plan amd)"
printf '%s\n' "$amd" | grep -q 'Image flavor:    default'
printf '%s\n' "$amd" | grep -q 'Install GPU driver gpu-amdgpu'

auto="$(plan auto)"
printf '%s\n' "$auto" | grep -q 'Image flavor:    default'
if printf '%s\n' "$auto" | grep -q 'Install GPU driver'; then
  echo "installer: auto should not select a GPU driver package" >&2
  exit 1
fi

hfs="$("$BIN" --plan amd --fs hfs+)"
printf '%s\n' "$hfs" | grep -q 'Filesystem:      HFS+'
printf '%s\n' "$hfs" | grep -q 'Format root (HFS+)'
printf '%s\n' "$hfs" | grep -q 'Mount root (HFS+)'

echo "installer tests passed"
