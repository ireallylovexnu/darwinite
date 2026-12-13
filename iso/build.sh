#!/bin/sh
set -eu
FLAVOR="${FLAVOR:-default}"
DIST="${DIST:-dist}"
OUT="${OUT:-darwinite-$FLAVOR.iso}"
REPO_DIR="${REPO_DIR:-../darwinite-repo}"
DPM_BIN="${DPM_BIN:-dpm/_build/default/bin/dpm.exe}"

ROOT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
cd "$ROOT_DIR"

make components

if [ ! -f "$REPO_DIR/index.toml" ]; then
  echo "iso: no repository at $REPO_DIR (set REPO_DIR)" >&2
  exit 1
fi

STAGE="$DIST/iso"
SYSROOT="$STAGE/run/darwinite/sysroot"
REPO_DEST="$STAGE/run/darwinite/repo"
BIN_DEST="$STAGE/run/darwinite/bin"

rm -rf "$STAGE"
mkdir -p "$SYSROOT" "$REPO_DEST" "$BIN_DEST"

cp -R "$REPO_DIR/." "$REPO_DEST/"

cp dpac/build/dpac "$BIN_DEST/dpac"
cp init/build/darwinite-init "$BIN_DEST/darwinite-init"
cp installer/build/darwinite-installer "$BIN_DEST/darwinite-installer"
cp "$DPM_BIN" "$BIN_DEST/dpm"
cp tools/darwinite-bootctl "$BIN_DEST/darwinite-bootctl"
cp tools/darwinite-config "$BIN_DEST/darwinite-config"
chmod +x "$BIN_DEST/dpac" "$BIN_DEST/darwinite-init" "$BIN_DEST/darwinite-installer" "$BIN_DEST/dpm" "$BIN_DEST/darwinite-bootctl" "$BIN_DEST/darwinite-config"

export DPM_DPAC="$ROOT_DIR/dpac/build/dpac"

if [ -n "${PACKAGES:-}" ]; then
  "$DPM_BIN" --root "$SYSROOT" --repo "$REPO_DEST/index.toml" --yes update
  "$DPM_BIN" --root "$SYSROOT" --repo "$REPO_DEST/index.toml" --yes install $PACKAGES
fi

mkdir -p "$DIST"
if command -v xorriso >/dev/null 2>&1; then
  xorriso -as mkisofs -o "$DIST/$OUT" -R -J "$STAGE"
  echo "iso: wrote $DIST/$OUT (flavor: $FLAVOR)"
else
  "$DPM_DPAC" pack "$STAGE" "$DIST/$OUT.dpm"
  echo "iso: xorriso not found; packed the image tree with dpac -> $DIST/$OUT.dpm" >&2
fi
