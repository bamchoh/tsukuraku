#!/bin/sh
# A runtime sent over SSH by the designer (review 4, SEC31): tools/designer/host/runtime_swap.sh, as the designer
# sends it (one command line), in a folder like the target's. The new runtime is checked before anything changes, the
# one in use stays as hml_runtime.prev, the new one is on trial - and the service's own step (ExecStartPre of
# tools/rpi/hml.service) puts the one before back after 3 starts.
#   sh tests/ssh_runtime_swap.sh <tools/designer/host/runtime_swap.sh> <tools/rpi/hml.service>
set -e
script="$1"; unit="$2"
dir="$(mktemp -d)"
trap 'rm -rf "$dir"' EXIT
fail() { echo "FAIL: $*"; exit 1; }

# as CMake puts it into the designer: the lines that are not comments, "; " between them
line="$(grep -v '^#' "$script" | grep -v '^[[:space:]]*$' | sed 's/$/; /' | tr -d '\n')"
case "$line" in *hml_rt_check*hml_rt_swap*) ;; *) fail "the functions are not in $script" ;; esac
# the command of a deploy: check, (the project is unpacked here), swap
run() { ( cd "$dir" && sh -c "$line cd . && hml_rt_check && echo unpacked > project && hml_rt_swap && echo HML_INSTALLED" ); }

runtime() {     # runtime <file> <what it prints> <exit code of --help> [knows the trial]
    printf '#!/bin/sh\n# %s\n[ "$1" = --help ] && exit %s\necho %s\n' "${4:-hml_runtime.trial}" "$3" "$2" > "$dir/$1"
}

# ---- a good runtime over one in use
runtime hml_runtime old 0; chmod +x "$dir/hml_runtime"
runtime hml_runtime.new new 0
out="$(run)" || fail "a good runtime was refused: $out"
[ "$out" = HML_INSTALLED ] || fail "said: $out"
[ "$("$dir/hml_runtime")" = new ] || fail "the new runtime is not in place"
[ "$(sh "$dir/hml_runtime.prev")" = old ] || fail "the one before is not kept as hml_runtime.prev"
[ "$(cat "$dir/hml_runtime.trial")" = 0 ] || fail "the new runtime is not on trial"
[ ! -e "$dir/hml_runtime.new" ] || fail "hml_runtime.new is left"

# ---- the service: 3 starts are counted, the 4th puts the one before back (the unit's own shell)
pre="$(sed -n 's/^ExecStartPre=\/bin\/sh -c //p' "$unit" | sed "s/^'//; s/'\$//; s/\\\$\\\$/\$/g; s|@HML@|$dir|g")"
[ -n "$pre" ] || fail "no ExecStartPre in $unit"
for n in 1 2 3; do sh -c "$pre" 2>/dev/null; [ "$("$dir/hml_runtime")" = new ] || fail "put back too early, at start $n"; done
sh -c "$pre" 2>/dev/null
[ "$("$dir/hml_runtime")" = old ] || fail "the service did not put the one before back at the 4th start"
[ ! -e "$dir/hml_runtime.trial" ] || fail "the trial is left after putting back"

# ---- a runtime that does not start here: nothing changes, not even the project
runtime hml_runtime.new broken 126
rm -f "$dir/project" "$dir/hml_runtime.prev"
if out="$(run)"; then fail "a runtime that does not start was installed"; fi
[ "$out" = HML_RUNTIME_BAD ] || fail "a runtime that does not start: said '$out'"
[ "$("$dir/hml_runtime")" = old ] || fail "the runtime in use was changed"
[ ! -e "$dir/project" ] || fail "the project was unpacked although the runtime was refused"
[ ! -e "$dir/hml_runtime.new" ] || fail "the refused runtime is left"
[ ! -e "$dir/hml_runtime.trial" ] && [ ! -e "$dir/hml_runtime.prev" ] || fail "a trial or a .prev although nothing was installed"
# (not a program at all)
echo "not a program" > "$dir/hml_runtime.new"
if out="$(run 2>/dev/null)"; then fail "a file that is not a program was installed"; fi
[ "$("$dir/hml_runtime")" = old ] || fail "the runtime in use was changed"

# ---- the first runtime of a device: nothing to keep, so no trial (nothing could be put back)
rm -f "$dir/hml_runtime" "$dir/project"; echo 2 > "$dir/hml_runtime.trial"
runtime hml_runtime.new first 0
out="$(run)" || fail "the first runtime was refused: $out"
[ "$("$dir/hml_runtime")" = first ] || fail "the first runtime is not in place"
[ ! -e "$dir/hml_runtime.prev" ] && [ ! -e "$dir/hml_runtime.trial" ] || fail "a .prev or a trial without a runtime before"

# ---- a runtime of before the trial (it never ends one): kept as .prev, but not on trial
runtime hml_runtime.new older 0 "an old one"
out="$(run)" || fail "an older runtime was refused: $out"
[ "$("$dir/hml_runtime")" = older ] || fail "the older runtime is not in place"
[ "$(sh "$dir/hml_runtime.prev")" = first ] || fail "the one before is not kept"
[ ! -e "$dir/hml_runtime.trial" ] || fail "a runtime that does not know the trial is on trial"

# ---- an older .prev is replaced by the one in use now
runtime hml_runtime.new newest 0
run >/dev/null || fail "refused"
[ "$(sh "$dir/hml_runtime.prev")" = older ] || fail ".prev is not the one that was in use"
echo "ok: $script"
