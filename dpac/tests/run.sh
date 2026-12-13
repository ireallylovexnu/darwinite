#!/bin/sh
# dpac round-trip + dedup test. Usage: ./run.sh [path-to-dpac]
set -eu
DPAC="${1:-./build/dpac}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

mkdir -p "$TMP/src/bin" "$TMP/src/share" "$TMP/src/share2"
printf '#!/bin/sh\necho hello from darwinite\n' > "$TMP/src/bin/hello"
chmod +x "$TMP/src/bin/hello"
i=0
while [ "$i" -lt 200 ]; do
  printf 'repeated-payload-block-%03d-aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n' "$i" >> "$TMP/src/share/data.txt"
  i=$((i + 1))
done
# a fully duplicated file must dedup to near-zero extra cost
cp "$TMP/src/share/data.txt" "$TMP/src/share2/data-copy.txt"
head -c 20000 /dev/urandom > "$TMP/src/share/rand.bin"

"$DPAC" pack "$TMP/src" "$TMP/pkg.dpm" >/dev/null 2>&1
"$DPAC" verify "$TMP/pkg.dpm" >/dev/null

"$DPAC" unpack "$TMP/pkg.dpm" "$TMP/out" >/dev/null 2>&1
diff -r "$TMP/src" "$TMP/out"

# dedup_ratio must be > 1 because data-copy.txt duplicates data.txt
ddr="$("$DPAC" info "$TMP/pkg.dpm" | awk -F': *' '/dedup_ratio/{print $2}' | tr -d 'x')"
awk -v r="$ddr" 'BEGIN { if (r <= 1.0) { print "dedup FAILED: " r; exit 1 } else { print "dedup ok: " r "x" } }'

echo "dpac tests passed"
