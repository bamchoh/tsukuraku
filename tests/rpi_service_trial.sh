#!/bin/sh
# The runtime trial of tools/rpi/hml.service, run as systemd would run it (ctest, Linux): its ExecStartPre counts the
# starts of a runtime on trial (hml_runtime.trial) and on the 4th puts hml_runtime.prev back. ("$$" in a unit is the
# shell's "$": systemd reads "$" itself.)
#   sh tests/rpi_service_trial.sh <tools/rpi/hml.service>
set -e
unit="$1"
dir="$(mktemp -d)"
trap 'rm -rf "$dir"' EXIT
pre="$(sed -n 's/^ExecStartPre=\/bin\/sh -c //p' "$unit" | sed "s/^'//; s/'\$//; s/\\\$\\\$/\$/g; s|@HML@|$dir|g")"
[ -n "$pre" ] || { echo "no ExecStartPre in $unit"; exit 1; }
fail() { echo "FAIL: $*"; exit 1; }

# no trial: nothing happens
echo new > "$dir/hml_runtime"; echo old > "$dir/hml_runtime.prev"
sh -c "$pre" || fail "the pre-step failed without a trial"
[ "$(cat "$dir/hml_runtime")" = new ] || fail "changed without a trial"

# on trial: starts 1 to 3 are counted, the 4th puts the one before back
echo 0 > "$dir/hml_runtime.trial"
for n in 1 2 3; do
    sh -c "$pre" 2>/dev/null || fail "the pre-step failed at start $n"
    [ "$(cat "$dir/hml_runtime.trial")" = "$n" ] || fail "start $n counted as $(cat "$dir/hml_runtime.trial")"
    [ "$(cat "$dir/hml_runtime")" = new ] || fail "put back too early, at start $n"
done
sh -c "$pre" 2>/dev/null || fail "the pre-step failed at start 4"
[ "$(cat "$dir/hml_runtime")" = old ] || fail "not put back at start 4"
[ ! -e "$dir/hml_runtime.trial" ] || fail "the trial is left after putting back"
[ ! -e "$dir/hml_runtime.prev" ] || fail ".prev is left after putting back"

# on trial without a runtime before: counts on, never fails the start
echo 5 > "$dir/hml_runtime.trial"
sh -c "$pre" 2>/dev/null || fail "the pre-step failed without a .prev"
echo "ok: the runtime trial of $unit"
