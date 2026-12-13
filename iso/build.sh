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
export DPAC_LEVEL="${DPAC_LEVEL:-12}"

if [ -n "${PACKAGES:-}" ]; then
  "$DPM_BIN" --root "$SYSROOT" --repo "$REPO_DEST/index.toml" --yes update
  "$DPM_BIN" --root "$SYSROOT" --repo "$REPO_DEST/index.toml" --yes install $PACKAGES
fi

mkdir -p "$DIST"
ESP_IMG=""
REFIND_X64="$SYSROOT/boot/efi/EFI/refind/refind_x64.efi"
REFIND_AA64="$SYSROOT/boot/efi/EFI/refind/refind_aa64.efi"
if [ -f "$REFIND_X64" ] && command -v mkfs.vfat >/dev/null 2>&1 && command -v mcopy >/dev/null 2>&1 && command -v mmd >/dev/null 2>&1; then
  ESP_IMG="$DIST/efi.img"
  dd if=/dev/zero of="$ESP_IMG" bs=1M count=64 status=none
  mkfs.vfat -F 32 -n DARWINITE "$ESP_IMG" >/dev/null
  mmd -i "$ESP_IMG" ::/EFI ::/EFI/BOOT ::/EFI/refind
  mcopy -i "$ESP_IMG" "$REFIND_X64" ::/EFI/BOOT/BOOTX64.EFI
  mcopy -i "$ESP_IMG" "$REFIND_X64" ::/EFI/refind/refind_x64.efi
  if [ -f "$REFIND_AA64" ]; then mcopy -i "$ESP_IMG" "$REFIND_AA64" ::/EFI/refind/refind_aa64.efi; fi
  if [ -d "$SYSROOT/boot/efi/EFI/refind/icons" ]; then mcopy -si "$ESP_IMG" "$SYSROOT/boot/efi/EFI/refind/icons" ::/EFI/refind/icons; fi
  if [ -d "$SYSROOT/boot/efi/EFI/refind/drivers_x64" ]; then mcopy -si "$ESP_IMG" "$SYSROOT/boot/efi/EFI/refind/drivers_x64" ::/EFI/refind/drivers_x64; fi
  if [ -d "$SYSROOT/boot/efi/EFI/refind/drivers_aa64" ]; then mcopy -si "$ESP_IMG" "$SYSROOT/boot/efi/EFI/refind/drivers_aa64" ::/EFI/refind/drivers_aa64; fi
  if [ -f "$SYSROOT/boot/efi/EFI/refind/refind.conf" ]; then mcopy -i "$ESP_IMG" "$SYSROOT/boot/efi/EFI/refind/refind.conf" ::/EFI/refind/refind.conf; fi
  if [ -f "$SYSROOT/boot/efi/EFI/refind/banner.png" ]; then mcopy -i "$ESP_IMG" "$SYSROOT/boot/efi/EFI/refind/banner.png" ::/EFI/refind/banner.png; fi
  echo "iso: built EFI boot image ($ESP_IMG)"
fi

if command -v xorriso >/dev/null 2>&1; then
  if [ -n "$ESP_IMG" ]; then
    xorriso -as mkisofs -R -J -V DARWINITE       -e efi.img -no-emul-boot -isohybrid-gpt-basdat       -o "$DIST/$OUT" "$STAGE" "$ESP_IMG"
  else
    xorriso -as mkisofs -R -J -V DARWINITE -o "$DIST/$OUT" "$STAGE"
  fi
  echo "iso: wrote $DIST/$OUT (flavor: $FLAVOR)"
else
  "$DPM_DPAC" pack "$STAGE" "$DIST/$OUT.dpm"
  echo "iso: xorriso not found; packed the image tree with dpac -> $DIST/$OUT.dpm" >&2
fi
