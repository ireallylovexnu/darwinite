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


mkdir -p "$TMP/shut"

cat > "$TMP/shut/a.service" <<SVC
type = process
command = sleep 30
stop-command = echo a >> $TMP/shutdown
restart = no
SVC

cat > "$TMP/shut/b.service" <<SVC
type = process
depends-on = a
command = sleep 30
stop-command = echo b >> $TMP/shutdown
restart = no
restart-delay = 0.05
SVC

"$BIN" --service-dir "$TMP/shut" >/dev/null 2>&1 &
spid=$!
sleep 0.4
kill -TERM "$spid" 2>/dev/null || true
wait "$spid" 2>/dev/null || true
sleep 0.2
expected="$(printf 'b\na\n')"
actual="$(cat "$TMP/shutdown" 2>/dev/null || true)"
if [ "$expected" != "$actual" ]; then
  echo "shutdown order FAILED: expected [$expected] got [$actual]"
  exit 1
fi


mkdir -p "$TMP/restart"

cat > "$TMP/restart/crash.service" <<SVC
type = process
command = printf x >> $TMP/restarts; exit 1
restart = always
restart-delay = 0.01
SVC

"$BIN" --service-dir "$TMP/restart" >/dev/null 2>&1 &
rpid=$!
sleep 0.4
kill -TERM "$rpid" 2>/dev/null || true
wait "$rpid" 2>/dev/null || true
starts="$(wc -c < "$TMP/restarts" 2>/dev/null || echo 0)"
starts="$(printf '%s' "$starts" | tr -d ' ')"
if [ "${starts:-0}" -lt 2 ]; then
  echo "restart FAILED: service started ${starts:-0} time(s)"
  exit 1
fi

echo "darwinite-init tests passed"
