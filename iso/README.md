# Darwinite ISO

The installable image is built entirely with **DPM** — no Nix, no external package
build system. It is built in CI and published on the
[Releases](https://github.com/ireallylovexnu/darwinite/releases) page.

## Flavors

- `default` — `amdgpu`, `i915`, `nouveau` via drm-kmod.
- `nvidia` — NVIDIA's proprietary **580** driver (`PDNVLoader`), Maxwell / Pascal /
  Volta.

## What the image contains

`iso/build.sh` builds the components, then lays out:

```
/run/darwinite/bin/dpm
/run/darwinite/bin/dpac
/run/darwinite/bin/darwinite-init
/run/darwinite/bin/darwinite-installer
/run/darwinite/repo/index.toml
/run/darwinite/repo/packages/...
```

The installer reads `/run/darwinite/repo` and installs `darwinite-base` plus the
desktop and GPU packages with DPM, straight from the image — so the target system is
assembled by DPM, not by a build system.

## How CI builds it

`.github/workflows/iso.yml` checks out `darwinite-repo`, installs the C++/OCaml
toolchains and `xorriso`, and runs `iso/build.sh`. Optional `PACKAGES` pre-installs
packages into `/run/darwinite/sysroot` for images that should carry a prefilled base.

Environment overrides: `FLAVOR`, `REPO_DIR`, `PACKAGES`, `OUT`, `DIST`, `DPM_BIN`.

If `xorriso` is unavailable the tree is packed with `dpac` instead, so the pipeline has
no hard dependency beyond the tools already used by DPM.
