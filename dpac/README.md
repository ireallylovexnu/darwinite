# dpac — Darwinite Package Archive Codec

`dpac` packs a package directory into a `.dpm` file and unpacks it byte-for-byte.
It is the archive engine used by **DPM** (the Darwinite Package Management system)
and by the Darwinite package repository.

`.dpm` is not a plain tarball. It is a content-defined, deduplicated, zstd-ultra
container. Same idea as a "super compressed" package format: identical chunks are
stored once, then the unique stream is compressed with zstd level 22 + long-distance
matching (window log 27).

## Commands

```
dpac pack   <dir>     <out.dpm>    # tar a dir and compress it into a .dpm
dpac unpack <in.dpm>  <dir>        # decompress and extract
dpac info   <in.dpm>               # sizes, ratios, chunk counts
dpac list   <in.dpm>               # list contents
dpac verify <in.dpm>               # hash-check every unique chunk + replay
```

## Why it compresses well

1. **Content-defined chunking (FastCDC, 2K/8K/64K)** — chunk boundaries follow
   content, so inserting a byte does not shift every later chunk.
2. **Deduplication** — identical chunks (across files, across versions, across
   packages) are stored once; the chunk table just references a blob id.
3. **zstd `-22 --long=27`** — maximum ratio with long-distance matching over the
   whole unique-chunk stream. Set `DPAC_LEVEL=1..22` to trade ratio for speed
   (useful for very large binaries).
4. A deterministic built-in ustar writer (sorted names, mtime 0, uid/gid 0)
   makes archives reproducible, so rebuilt packages dedup against old ones.

`dpac info` reports `total_ratio`, `zstd_ratio` and `dedup_ratio`.

## Build

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
sudo cmake --install build
```

Requires `libzstd` (dev headers). No system `tar` needed (built-in deterministic ustar).

See `../docs/dpa-format.md` for the byte layout.
