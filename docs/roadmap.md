# Roadmap

## Done

- `.dpm` codec (`dpac`): built-in deterministic ustar writer/reader (no external tar), CDC dedup + zstd-ultra, verify, symlink/long-name/permission round-trip and byte-identical rebuild tests.
- DPM: TOML index/manifest parsing, dependency resolution, install/remove/upgrade,
  sha256 verification, `.dpm` unpack through `dpac`, dependency-aware removal,
  `verify` against recorded file hashes, and a self-contained end-to-end test against
  a generated local repository.
- darwinite-init: service parsing, dependency graph, supervision, restart policy with
  exponential backoff (`restart-delay`), ordered start and reverse-order shutdown
  with stop hooks.
- darwinite-installer: Qt6 wizard, disk/user/driver/desktop pages, dry-run and real
  step execution, plan tests, DPM-installed base/desktop/drivers, and an installed
  `DPM` alias, NVIDIA 580 -> `nvidia-580`.
- `darwinite-repo`: single `index.toml`, per-package folders, CI index check.
- ISO pipeline wired to PureDarwin image flavors; CI build + release assets.

## Next

- Fuse DPM/dpac/init/installer into a bootable image with the DPM-driven `iso/` build.
- Ship real driver meta-packages (`gpu-amdgpu`, `gpu-i915`, `gpu-nouveau`,
  `nvidia-580`) that pull the correct kexts/firmware.
- Argon autologin + first-boot dinit service set.
- Optional `dpac pack --check-reproducible` self-check (rebuild and compare).
- Delta packages: reuse the chunk table across versions to download only changed
  chunks.
- Signed `index.toml` and per-archive signatures.
