# Darwinite ISO

The installable image is a **PureDarwin** image (Apple's open-source Darwin + XNU, made
bootable by the PureDarwin project) with Darwinite's components added. It is built in
CI and published on the
[Releases](https://github.com/ireallylovexnu/darwinite/releases) page — download it,
write it to a USB stick or boot it in a VM.

## Flavors

- `default` — firmware framebuffer; `amdgpu`, `i915`, `nouveau` through drm-kmod.
- `nvidia` — PureDarwin's `image-nvidia` with NVIDIA's proprietary **580** driver
  (`PDNVLoader`), for Maxwell / Pascal / Volta cards.

## How CI builds it

`.github/workflows/iso.yml` installs Nix, runs `iso/build.sh`, and attaches the image
to the release. `iso/build.sh`:

1. builds `dpac`, `dpm`, `darwinite-init`, `darwinite-installer` (`make components`);
2. builds the chosen PureDarwin image flavor with
   `nix build "$PUREDARWIN_FLAKE#image-$FLAVOR"`;
3. copies the resulting image to `dist/darwinite-$FLAVOR.iso` and stages the components
   in `dist/bin`.

Environment overrides: `FLAVOR`, `PUREDARWIN_FLAKE`, `OUT`, `DIST`.

The PureDarwin flake is a moving target; if an output attribute is renamed, set
`PUREDARWIN_FLAKE`/`FLAVOR` accordingly.
