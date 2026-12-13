# Darwinite

A modern, bootable **Darwin** system — not macOS — built on
[PureDarwin](https://puredarwin.org) (Apple's open-source Darwin + XNU), with its own
package manager, init, installer, package format and package repository.

Darwinite keeps PureDarwin's Argon desktop (the `neuswc` Wayland compositor) and its
GPU stack — `amdgpu`, `i915` and `nouveau` via `fbsdkpi` / drm-kmod — and adds the
missing system pieces. Installs target **APFS** by default (HFS+ optional) and boots
through **rEFInd** for a clean, modern boot menu.

| Piece | Name | Language | What it does |
|-------|------|----------|--------------|
| Package manager | **DPM** | OCaml | installs/removes/upgrades/verifies packages from `.dpm` archives |
| Init / service manager | **darwinite-init** | C++ | dinit-style dependency-ordered supervision |
| Archive codec | **dpac** | C++ | deduplicating, zstd-ultra `.dpm` packer |
| Installer | **darwinite-installer** | C++ / Qt6 | graphical disk + system installer (APFS/HFS+) |
| Boot manager | **rEFInd** | EFI | modern graphical boot menu on the ESP |
| Package repo | **darwinite-repo** | TOML | `index.toml` + `packages/<name>/` |

## Layout

```
dpac/        .dpm archive codec (C++, libzstd)
dpm/         DPM package manager (OCaml)
init/        darwinite-init service manager (C++)
installer/   graphical installer (C++ / Qt6)
tools/       bootctl/config + packaging helpers
docs/        architecture, formats, integration
iso/         PureDarwin image build (CI)
```

## Download

Grab the latest **Darwinite ISO** from the
[Releases](https://github.com/ireallylovexnu/darwinite/releases) page and write it to
a USB stick or boot it in a VM. No build step needed.

## Status

Early. The codec round-trips and dedups; the package manager, init and installer are
under active construction. Nothing here is endorsed by Apple or the PureDarwin
project.

## Package repository

DPM pulls from <https://github.com/ireallylovexnu/darwinite-repo>, which publishes a
single `index.toml` and per-package folders containing `package.toml` and a `.dpm`
archive.

For packaging XNU/Darwin binaries from Linux, use `tools/mkpkg.sh` (`init`, `check`,
`lipo`, `pack`). Binaries shipped to Darwinite must be Mach-O (not ELF); `check`
rejects ELF and enforces Mach-O unless `ALLOW_NON_MACHO=1` for data/meta packages.

## License

BSD-2-Clause. Darwin/XNU itself is covered by the Apple Public Source License; PureDarwin and
its components keep their own licenses. See `LICENSE`.
