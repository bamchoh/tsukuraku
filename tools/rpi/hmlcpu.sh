#!/bin/sh
# CPU of hml_runtime (per thread), of the kernel's threads and of the whole machine, without top.
#   sh hmlcpu.sh [seconds] [process name]
SECS=${1:-5}
NAME=${2:-hml_runtime}
HZ=100   # clock ticks per second (100 on Linux almost everywhere)
T=/tmp/hmlcpu.$$

PID=""
for d in /proc/[0-9]*; do
  [ "$(cat "$d/comm" 2>/dev/null)" = "$NAME" ] && PID=${d#/proc/} && break
done
[ -n "$PID" ] || { echo "$NAME is not running"; exit 1; }

ticks() {   # utime+stime of a /proc/.../stat file
  line=""
  read -r line 2>/dev/null < "$1" || { echo 0; return; }
  rest=${line##*) }
  set -- $rest
  echo $(( ${12} + ${13} ))
}
sys() {     # "busy total user system iowait interrupts" from /proc/stat
  read -r _ u n s i w q sq st _ < /proc/stat
  echo "$((u + n + s + q + sq + st)) $((u + n + s + i + w + q + sq + st)) $((u + n)) $s $w $((q + sq))"
}
kthreads() {  # "pid ticks" of the kernel's threads (their parent is kthreadd, pid 2)
  for d in /proc/[0-9]*; do
    line=""
    read -r line 2>/dev/null < "$d/stat" || continue
    rest=${line##*) }
    set -- $rest
    [ "$2" = 2 ] && echo "${d#/proc/} $(( ${12} + ${13} ))"
  done
}
pct() { echo "$(( $1 * 1000 / $2 / 10 )).$(( $1 * 1000 / $2 % 10 ))"; }

CORES=$(grep -c '^processor' /proc/cpuinfo)
for t in /proc/$PID/task/*; do echo "${t##*/} $(ticks "$t/stat")"; done > $T.t
kthreads > $T.k
S1=$(sys); P1=$(ticks /proc/$PID/stat)
sleep "$SECS"
S2=$(sys); P2=$(ticks /proc/$PID/stat)
ONE=$((SECS * HZ))

set -- $S1; b1=$1 t1=$2 u1=$3 s1=$4 w1=$5 q1=$6
set -- $S2; b2=$1 t2=$2 u2=$3 s2=$4 w2=$5 q2=$6
dt=$((t2 - t1)); [ $dt -gt 0 ] || dt=1

echo "machine ($CORES cores), over $SECS s (100% = all cores):"
echo "  busy $(pct $((b2 - b1)) $dt)%  = user $(pct $((u2 - u1)) $dt)%  system $(pct $((s2 - s1)) $dt)%  interrupts $(pct $((q2 - q1)) $dt)%   (iowait $(pct $((w2 - w1)) $dt)%)"
echo "$NAME (pid $PID): $(pct $((P2 - P1)) $ONE)% of one core"
echo "  its threads (% of one core):"
while read -r tid before; do
  after=$(ticks /proc/$PID/task/$tid/stat)
  echo "$((after - before)) $(cat /proc/$PID/task/$tid/comm 2>/dev/null) ($tid)"
done < $T.t | sort -rn | while read -r d n; do echo "    $(pct $d $ONE)%  $n"; done
echo "  the busiest kernel threads (% of one core):"
while read -r pid before; do
  after=$(ticks /proc/$pid/stat)
  d=$((after - before)); [ $d -gt 0 ] && echo "$d $(cat /proc/$pid/comm 2>/dev/null)"
done < $T.k | sort -rn | head -5 | while read -r d n; do echo "    $(pct $d $ONE)%  $n"; done
rm -f $T.t $T.k
