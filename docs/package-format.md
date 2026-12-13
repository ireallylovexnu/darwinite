# Packages: `index.toml`, `package.toml`, `.dpm`

A package repository has **one** `index.toml` and **one folder per package**. Each
folder holds the package's `package.toml` and its `.dpm` archive.

```
darwinite-repo/
  index.toml
  packages/
    hello/
      package.toml
      hello-1.0.0.dpm
    welcome/
      package.toml
      welcome-1.0.0.dpm
```

## `index.toml` (repository root)

The index lists every package, where its archive is, and its hash. DPM reads it on
`DPM update`.

```toml
version = 1
name = "darwinite"
description = "Darwinite package repository"

[[package]]
name = "hello"
version = "1.0.0"
description = "Tiny hello-world program for Darwinite"
license = "BSD-2-Clause"
maintainer = "ireallylovexnu"
homepage = "https://github.com/ireallylovexnu/darwinite-repo"
path = "packages/hello/hello-1.0.0.dpm"
sha256 = "…"
size = 233
depends = []
provides = ["hello"]
arch = ["x86_64", "arm64"]
```

It is generated from the package folders by `tools/build-index.py`; CI fails if it is
stale.

## `package.toml` (one per package)

Lives next to the `.dpm` in the package's folder. It carries the manifest DPM and the
installer read.

```toml
name = "hello"
version = "1.0.0"
description = "Tiny hello-world program for Darwinite"
license = "BSD-2-Clause"
maintainer = "ireallylovexnu"
homepage = "https://github.com/ireallylovexnu/darwinite-repo"
arch = ["x86_64", "arm64"]
depends = []
provides = ["hello"]

[install]
prefix = "/usr"
```

`[install].prefix` is where the archive's tree is rooted (default `/usr`).

## `.dpm` archives

Built by `dpac pack <tree> <name>-<version>.dpm`. The archive stores the package's
file tree (`bin/`, `share/`, …). Format: `dpa-format.md`.

## DPM commands

```
DPM update
DPM search <terms>
DPM info <name>
DPM list [installed]
DPM install <name>...
DPM remove <name>...
DPM upgrade
DPM files <name>
DPM verify [name]...
DPM build <dir>
```

Global options: `--root`, `--db`, `--cache`, `--repo`, `--force`, `--yes`.

`DPM install` resolves `depends` transitively, installs in dependency order, verifies
each archive's `sha256`, and records the installed files and their hashes under
`<root>/var/lib/dpm`. `DPM remove` deletes exactly those files (refusing to remove a
package another package still depends on), and `DPM verify` re-hashes installed files
to detect tampering or drift.
