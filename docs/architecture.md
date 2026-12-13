# Architecture

Darwinite is PureDarwin (Apple's open-source Darwin + XNU, made bootable and usable by
the PureDarwin project) with Darwinite's system layer on top. It is **not** macOS and
ships no Apple-proprietary binaries.

```
+-------------------------------------------------------------+
|  Argon desktop (neuswc Wayland)        Xorg + Mesa          |
+-------------------------------------------------------------+
|  DPM  (OCaml)  ·  darwinite-init (C++)  ·  darwinite-installer (Qt6)
+-------------------------------------------------------------+
|  fbsdkpi  ·  drm-kmod  ->  amdgpu / i915 / nouveau           |
|  PDNVLoader -> NVIDIA 580 (image-nvidia)                     |
+-------------------------------------------------------------+
|  PureDarwin: XNU kernel, BSD userland, launchd/XPC, IOKit    |
+-------------------------------------------------------------+
```

## Components

- **dpac** (C++): packs a package tree into a `.dpm` archive using content-defined
  chunking, deduplication and zstd `-22 --long=27`. See `dpa-format.md`.
- **DPM** (OCaml): reads `index.toml`, resolves dependencies, downloads and verifies
  `.dpm` archives, unpacks them with `dpac`, and tracks installed files so removal is
  clean. See `package-format.md`.
- **darwinite-init** (C++): a dinit-style service manager. Parses
  `/etc/dinit.d/*.service`, builds a dependency graph, starts services in order,
  supervises them, restarts per policy with exponential backoff (`restart-delay`),
  and shuts down in reverse order, running each stop hook before signalling.
- **darwinite-installer** (Qt6/C++): partitions a disk, then installs the base system,
  components and chosen GPU driver with DPM from the repository carried on the ISO.
  NVIDIA 580 selects the `nvidia` flavor + `nvidia-580` package.

## Boot and install flow

1. Boot the Darwinite ISO (a PureDarwin image; `image-nvidia` for NVIDIA 580).
2. `darwinite-installer` partitions the target disk, then installs `darwinite-base`,
   the components and the selected driver with DPM from the on-image repository.
3. On first boot `darwinite-init` starts the Darwinite service set (networking, the
   desktop session, etc.); launchd keeps serving the Darwin frameworks that expect it.
4. `DPM update` / `DPM install` manage packages from `darwinite-repo`.

## GPU support

`amdgpu`, `i915` and `nouveau` are Linux/FreeBSD DRM drivers carried onto XNU through
PureDarwin's `fbsdkpi` compatibility layer and drm-kmod — they are not native Apple
drivers. NVIDIA's proprietary 580 driver is loaded through `PDNVLoader` from the
`image-nvidia` image on Maxwell, Pascal and Volta cards.
