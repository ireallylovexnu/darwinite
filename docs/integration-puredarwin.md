# PureDarwin integration

Darwinite extends PureDarwin rather than Apple's Darwin releases directly. PureDarwin
already provides the bootloader, XNU kernel, BSD userland, launchd/XPC, IOKit,
filesystems (ext4/HFS+/APFS), networking and the Argon Wayland desktop. Darwinite adds
DPM, dpac, the darwinite-init service manager and its installer, and leans on
PureDarwin's driver work.

## Image flavors

PureDarwin builds several images. Darwinite picks one at install time:

| Flavor | Used for |
|--------|----------|
| `default` | firmware framebuffer; `amdgpu`, `i915`, `nouveau` via drm-kmod |
| `nvidia` (`image-nvidia`) | NVIDIA's proprietary **580** driver through `PDNVLoader` |

## Root filesystem

The installer defaults to **APFS** (GPT type `af0a`, formatted with `newfs_apfs` /
`mkfs.apfs`) to match PureDarwin's APFS support; HFS+ is selectable as an alternative.

## Bootloader

Darwinite uses **rEFInd** as the default boot manager (UEFI). The installer installs
the `refind` package (config/themes) via DPM and then runs `darwinite-bootctl --bootloader refind`
to place the loader on the ESP and point it at the selected root filesystem.

## GPU drivers

| Selection | Backing | Notes |
|-----------|---------|-------|
| AMD — amdgpu | `PDDRMamdgpu` on `fbsdkpi` + drm-kmod | radeonsi OpenGL |
| Intel — i915 | `PDDRMi915` on `fbsdkpi` + drm-kmod | Gen9 / Gemini Lake work; newer varies |
| NVIDIA — nouveau | `PDDRMnouveau` on `fbsdkpi` + drm-kmod | OpenGL |
| NVIDIA 580 | `image-nvidia` + `PDNVLoader` | Maxwell, Pascal, Volta only |

These DRM drivers are Linux/FreeBSD drivers carried onto XNU through PureDarwin's
FreeBSD-compatibility layer (`fbsdkpi`); they are not native Apple drivers, and XNU has
no built-in `amdgpu`/`i915`/`nouveau`.

## Desktops and display

- **Argon** — PureDarwin's `neuswc` Wayland compositor, kept as the default desktop.
- **Xorg** — installed as an option (`xorg-server`, `mesa`); PureDarwin's status lists
  Xorg as working.

## Init

PureDarwin boots with launchd, and its Darwin frameworks (XPC, configd, etc.) expect
it. Darwinite's `darwinite-init` supervises the Darwinite service set in a dinit-style
dependency-ordered model. Integration must keep launchd available for the Darwin
layers; `darwinite-init` manages the services Darwinite owns rather than pretending
XNU is a Linux system.

## What this repo adds on top of a PureDarwin image

- `/usr/bin/dpm`, `/usr/bin/dpac`, `/sbin/darwinite-init`
- `/etc/dinit.d/*.service` service definitions
- the Argon desktop and Xorg selections
- the chosen GPU driver package and, for NVIDIA 580, the `image-nvidia` base

The `iso/` build and `.github/workflows/iso.yml` assemble the image tree with DPM: the
base system, desktop and GPU drivers are installed from `darwinite-repo`, with no
external build system involved.
