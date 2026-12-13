# The `.dpm` archive format (DPA1)

A `.dpm` file is a **Darwinite Package Archive**. It carries a tar stream of the
package tree, split into content-defined chunks, deduplicated, and compressed as a
single zstd frame. Little-endian throughout.

## Layout

```
+--------------------+  offset 0
| Header (48 bytes)  |
+--------------------+
| Logical chunk ids  |  chunk_count * u32
+--------------------+
| Unique blob table  |  unique_count * 20 bytes
+--------------------+
| Payload            |  zstd frame (or stored raw)
+--------------------+
```

### Header (48 bytes)

| off | size | field             | notes                                   |
|----:|-----:|-------------------|-----------------------------------------|
| 0   | 4    | magic             | `"DPA1"`                                |
| 4   | 2    | version           | `1`                                     |
| 6   | 2    | flags             | bit 0 = payload stored uncompressed     |
| 8   | 8    | chunk_count       | number of logical chunks (tar order)    |
| 16  | 8    | unique_count      | number of distinct blobs                |
| 24  | 8    | original_size     | tar stream size in bytes                |
| 32  | 8    | payload_raw_size  | size of decompressed unique-blob stream |
| 40  | 8    | payload_size      | stored payload size in bytes            |

### Logical chunk ids

`chunk_count` unsigned 32-bit blob ids, in tar order. To rebuild the tar stream,
concatenate the referenced unique blobs in this order.

### Unique blob table

`unique_count` entries of `{ u32 raw_size; u8 hash[16]; }` where `hash` is the
first 16 bytes of the SHA-256 of the blob's raw bytes. Offsets into the
decompressed payload are the prefix sums of `raw_size`.

### Payload

The unique blobs concatenated in blob-id order, compressed as one zstd frame with:

- compression level 22
- window log 27
- long-distance matching enabled
- content-size + checksum flags

If compression does not shrink the stream, `flags` bit 0 is set and the payload is
the raw unique-blob stream.

## Packing

1. Write a deterministic ustar stream of the package dir with dpac's built-in writer (sorted names, mtime 0, uid/gid 0, no external tar).
2. FastCDC-split the tar with min/avg/max = 2 KiB / 8 KiB / 64 KiB.
3. Hash each chunk (SHA-256 → 128 bit); if unseen, append to the unique stream and
   record its size/hash; either way record the blob id in the logical table.
4. zstd-compress the unique stream (or store raw if not smaller).
5. Emit header, logical table, unique table, payload.

## Unpacking / verifying

Decompress the payload, rebuild the unique-blob offsets, replay the logical ids into
one tar stream, then extract. `dpac verify` independently re-hashes every unique blob
and checks the reconstructed size. A 128-bit chunk hash is used for identity; it is
not a cryptographic authenticity check on the whole archive — DPM additionally checks
the archive's SHA-256 from `index.toml`.

## Determinism & dedup

Because the tar metadata and chunking are deterministic, two builds of the same tree
produce identical chunks. Identical chunks across files, package versions and even
unrelated packages are stored once, which is why `.dpm` files get much smaller than a
plain `.tar.zst` when packages share content.
