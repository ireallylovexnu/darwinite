#!/bin/sh
set -eu
FLAVOR="${FLAVOR:-default}"
FLAKE="${PUREDARWIN_FLAKE:-github:PureDarwin/PureDarwin}"
OUT="${OUT:-darwinite-$FLAVOR.iso}"
DIST="${DIST:-dist}"

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
cd "$ROOT"

make components

command -v nix >/dev/null 2>&1 || {
  echo "iso: nix is required to build the PureDarwin image" >&2
  exit 1
}

mkdir -p "$DIST"
nix build "$FLAKE#image-$FLAVOR" -o result-puredarwin

IMG="$(find -L result-puredarwin -maxdepth 3 -type f \( -name '*.iso' -o -name '*.img' -o -name '*.raw' \) | head -n 1)"
if [ -z "$IMG" ]; then
  echo "iso: no image found in the PureDarwin build output" >&2
  exit 1
fi

cp "$IMG" "$DIST/$OUT"

mkdir -p "$DIST/bin"
cp dpac/build/dpac "$DIST/bin/dpac"
cp init/build/darwinite-init "$DIST/bin/darwinite-init"
cp installer/build/darwinite-installer "$DIST/bin/darwinite-installer"
cp dpm/_build/default/bin/dpm.exe "$DIST/bin/dpm"

echo "iso: wrote $DIST/$OUT (flavor: $FLAVOR)"
echo "iso: components in $DIST/bin"
