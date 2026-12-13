#!/bin/sh
set -eu
BIN="${1:-./build/darwinite-init}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/svc" "$TMP/cyc"

cat > "$TMP/svc/early.service" <<EOF
type = oneshot
command = echo early >> $TMP/order
restart = no
EOF

cat > "$TMP/svc/main.service" <<EOF
type = process
depends-on = early
command = sleep 0.2; echo main >> $TMP/order
restart = no
EOF

"$BIN" --service-dir "$TMP/svc" --exit-when-done --check >/dev/null
"$BIN" --service-dir "$TMP/svc" --exit-when-done

expected="$(printf 'early\nmain\n')"
actual="$(cat "$TMP/order")"
if [ "$expected" != "$actual" ]; then
  echo "order FAILED: expected [$expected] got [$actual]"
  exit 1
fi

"$BIN" --service-dir "$TMP/svc" --list | sed -n '1p' | grep -q '^early ' || {
  echo "order/--list FAILED"; exit 1; }

cat > "$TMP/cyc/a.service" <<EOF
type = process
command = sleep 5
depends-on = b
EOF
cat > "$TMP/cyc/b.service" <<EOF
type = process
command = sleep 5
depends-on = a
EOF
if "$BIN" --service-dir "$TMP/cyc" --check >/dev/null 2>&1; then
  echo "cycle detection FAILED"
  exit 1
fi

echo "darwinite-init tests passed"
