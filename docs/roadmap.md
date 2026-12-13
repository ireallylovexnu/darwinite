# Roadmap

## Done

- `.dpm` codec (`dpac`): CDC dedup + zstd-ultra, verify, round-trip tests.
- DPM: TOML index/manifest parsing, dependency resolution, install/remove/upgrade,
  sha256 verification, `.dpm` unpack through `dpac`, dependency-aware removal, and a
  self-contained end-to-end test against a generated local repository.
- darwinite-init: service parsing, dependency graph, supervision, restart policy,
  ordered start and clean shutdown.
- darwinite-installer: Qt6 wizard, disk/user/driver/desktop pages, dry-run and real
  step execution, NVIDIA 580 -> `image-nvidia`.
- `darwinite-repo`: single `index.toml`, per-package folders, CI index check.
- ISO pipeline wired to PureDarwin image flavors; CI build + release assets.

## Next

- Fuse DPM/dpac/init/installer into a bootable image with the DPM-driven `iso/` build.
- Ship real driver meta-packages (`gpu-amdgpu`, `gpu-i915`, `gpu-nouveau`,
  `nvidia-580`) that pull the correct kexts/firmware.
- Argon autologin + first-boot dinit service set.
- Reproducible `.dpm` (already deterministic tar; expose a `--reproducible` check).
- Delta packages: reuse the chunk table across versions to download only changed
  chunks.
- `DPM verify` to re-check installed file hashes against the database.
- Signed `index.toml` and per-archive signatures.
