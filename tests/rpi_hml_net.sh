#!/bin/sh
# tools/rpi/hml-net (what root runs for System > Network > Apply), with an nmcli that only writes down what it is
# given (ctest, Linux): the values it lets through reach nmcli as they are, anything else reaches nmcli not at all.
#   sh tests/rpi_hml_net.sh <tools/rpi/hml-net>
set -e
helper="$1"
dir="$(mktemp -d)"
trap 'rm -rf "$dir"' EXIT
fail() { echo "FAIL: $*"; exit 1; }

# the stub: one line per call, every argument in [ ]
cat > "$dir/nmcli" <<'EOF'
#!/bin/sh
line=""
for a in "$@"; do line="$line[$a]"; done
echo "$line" >> "$(dirname "$0")/calls"
[ ! -f "$(dirname "$0")/fail_$2" ] || exit 4
exit 0
EOF
chmod +x "$dir/nmcli"
grep -q '^NMCLI=/usr/bin/nmcli$' "$helper" || fail "the helper does not name /usr/bin/nmcli in the line the test replaces"
sed "s|^NMCLI=/usr/bin/nmcli\$|NMCLI=$dir/nmcli|" "$helper" > "$dir/hml-net"

ok() {      # ok <what nmcli must get for 'modify'> <args...>
    want="$1"; shift
    rm -f "$dir/calls"
    sh "$dir/hml-net" "$@" 2> "$dir/err" || fail "refused: $* ($(cat "$dir/err"))"
    [ "$(sed -n 1p "$dir/calls")" = "$want" ] || fail "for: $* - nmcli got $(sed -n 1p "$dir/calls"), not $want"
    [ "$(sed -n 2p "$dir/calls")" = "[connection][up][id][$1]" ] || fail "for: $* - the second call is $(sed -n 2p "$dir/calls")"
    [ "$(wc -l < "$dir/calls")" -eq 2 ] || fail "for: $* - nmcli was called $(wc -l < "$dir/calls") times"
}
no() {      # no <args...>: refused, and nmcli is not called
    rm -f "$dir/calls"
    if sh "$dir/hml-net" "$@" 2> "$dir/err"; then fail "allowed: $*"; fi
    [ ! -e "$dir/calls" ] || fail "nmcli was called for: $* ($(cat "$dir/calls"))"
    [ -s "$dir/err" ] || fail "no message for: $*"
}

# ---- what the runtime sends
ok "[connection][modify][id][netplan-eth0][ipv4.method][manual][ipv4.addresses][192.168.0.200/24][ipv4.gateway][192.168.0.1][ipv4.dns][192.168.0.1]" \
    netplan-eth0 manual 192.168.0.200/24 192.168.0.1 192.168.0.1
ok "[connection][modify][id][Wired connection 1][ipv4.method][manual][ipv4.addresses][10.0.0.8/8][ipv4.gateway][][ipv4.dns][]" \
    "Wired connection 1" manual 10.0.0.8/8 "" ""
ok "[connection][modify][id][eth0][ipv4.method][manual][ipv4.addresses][192.168.0.8/24][ipv4.gateway][192.168.0.1][ipv4.dns][192.168.0.1,8.8.8.8]" \
    eth0 manual 192.168.0.8/24 192.168.0.1 "192.168.0.1, 8.8.8.8"
ok "[connection][modify][id][eth0][ipv4.method][auto][ipv4.addresses][][ipv4.gateway][][ipv4.dns][]" eth0 auto "" "" ""
ok "[connection][modify][id][eth0][ipv4.method][auto][ipv4.addresses][][ipv4.gateway][][ipv4.dns][]" eth0 auto

# ---- more than the five values: the further settings a rule on nmcli itself let through
no eth0 manual 192.168.0.8/24 192.168.0.1 192.168.0.1 connection.autoconnect no
no eth0 manual 192.168.0.8/24 192.168.0.1 "192.168.0.1 connection.autoconnect no"
no eth0 manual 192.168.0.8/24 192.168.0.1 192.168.0.1 ifname wlan0
no eth0 auto "" "" "" connection.autoconnect no
no eth0 auto 192.168.0.8/24 "" ""
no eth0 auto x
no eth0 manual 192.168.0.8/24 192.168.0.1
no eth0 manual
no eth0
no

# ---- the name: no option, nothing a shell or nmcli reads
for name in "" "-h" "--help" "eth0;id" 'eth0$(id)' 'eth0`id`' "eth0|x" "eth0
x" "a\"b" "a'b" "a*" "a\\b" "$(printf 'a%0100d' 0)"; do
    no "$name" manual 192.168.0.8/24 192.168.0.1 192.168.0.1
    no "$name" auto
done

# ---- the method
for method in "" static dhcp shared link-local disabled "manual " AUTO "auto ipv4.dns"; do no eth0 "$method" 192.168.0.8/24 192.168.0.1 192.168.0.1; done

# ---- the address, the gateway, DNS
for address in "" 192.168.0.8 192.168.0.8/ /24 192.168.0.8/0 192.168.0.8/33 192.168.0.8/024 192.168.0.8/24/1 192.168.0.256/24 192.168.0/24 192.168.0.8.1/24 \
               192.168.00.8/24 192.168..8/24 .168.0.8/24 "192.168.0.8/24,10.0.0.1/8" "192.168.0.8/24 10.0.0.1/8" fe80::1/64 a.b.c.d/24 "192.168.0.8/24 ipv4.dns 1.1.1.1" -1.2.3.4/24 "*"; do
    no eth0 manual "$address" 192.168.0.1 192.168.0.1
done
for gateway in 192.168.0 192.168.0.256 192.168.0.1/24 "192.168.0.1 192.168.0.2" gw "192.168.0.1 ipv6.method disabled" -; do
    no eth0 manual 192.168.0.8/24 "$gateway" 192.168.0.1
done
for dns in 192.168.0 1.2.3.256 example.com "1.1.1.1;id" "1.1.1.1 ipv4.dns-search x" "1.1.1.1,2.2.2.2,3.3.3.3,4.4.4.4,5.5.5.5" "1.1.1.1/24" "*"; do
    no eth0 manual 192.168.0.8/24 192.168.0.1 "$dns"
done

# ---- nmcli fails: the helper fails, and does not bring up what it could not set
touch "$dir/fail_modify"; rm -f "$dir/calls"
if sh "$dir/hml-net" eth0 auto 2>/dev/null; then fail "ok although 'modify' failed"; fi
[ "$(wc -l < "$dir/calls")" -eq 1 ] || fail "'up' ran after 'modify' failed"
rm -f "$dir/fail_modify"; touch "$dir/fail_up"
if sh "$dir/hml-net" eth0 auto 2>/dev/null; then fail "ok although 'up' failed"; fi

echo "ok: $helper"
