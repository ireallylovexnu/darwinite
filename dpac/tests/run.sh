#!/bin/sh
set -eu
DPAC="${1:-./build/dpac}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

mkdir -p "$TMP/src/bin" "$TMP/src/share" "$TMP/src/share2"
printf '#!/bin/sh\necho hello from darwinite\n' > "$TMP/src/bin/hello"
chmod +x "$TMP/src/bin/hello"
ln -s hello "$TMP/src/bin/hello-link"
longname="this-is-a-very-long-file-name-that-exceeds-one-hundred-characters-in-total-and-forces-the-longname-path-encoder-to-be-used.txt"
printf "long name payload\n" > "$TMP/src/share/$longname"
i=0
while [ "$i" -lt 200 ]; do
  printf 'repeated-payload-block-%03d-aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n' "$i" >> "$TMP/src/share/data.txt"
  i=$((i + 1))
done
cp "$TMP/src/share/data.txt" "$TMP/src/share2/data-copy.txt"
head -c 262144 /dev/urandom > "$TMP/src/share/base.bin"
cp "$TMP/src/share/base.bin" "$TMP/src/share2/base-copy.bin"
head -c 20000 /dev/urandom > "$TMP/src/share/rand.bin"

"$DPAC" pack "$TMP/src" "$TMP/pkg.dpm" >/dev/null 2>&1
"$DPAC" verify "$TMP/pkg.dpm" >/dev/null
"$DPAC" list "$TMP/pkg.dpm" | grep -q 'bin/hello'
"$DPAC" unpack "$TMP/pkg.dpm" "$TMP/out" >/dev/null 2>&1
diff -r "$TMP/src" "$TMP/out"
test -L "$TMP/out/bin/hello-link"
test "$(readlink "$TMP/out/bin/hello-link")" = "hello"
test -f "$TMP/out/share/$longname"

mode() { stat -c%a "$1" 2>/dev/null || stat -f%Lp "$1"; }
test "$(mode "$TMP/out/bin/hello")" = "$(mode "$TMP/src/bin/hello")"

"$DPAC" pack "$TMP/src" "$TMP/pkg2.dpm" >/dev/null 2>&1
cmp "$TMP/pkg.dpm" "$TMP/pkg2.dpm"

ddr="$("$DPAC" info "$TMP/pkg.dpm" | awk -F': *' '/dedup_ratio/{print $2}' | tr -d 'x')"
awk -v r="$ddr" 'BEGIN { if (r <= 1.0) { print "dedup FAILED: " r; exit 1 } else { print "dedup ok: " r "x" } }'

echo "dpac tests passed"
