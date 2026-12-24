#!/bin/bash
# D1 micro-repro heaptrack session driver.
# usage: run_micro.sh <label> <reconnect_cycles> <steady_seconds> [arena1]
# Starts one heaptrack'd pokox_host, drives the adapted soak probe against it,
# samples host RSS every 5 s, then SIGTERMs the host so heaptrack finalizes via g_stop.
set -u
cd /home/user/work/pokox
label=$1; rcyc=$2; steady=$3; arena1=${4:-no}
out=$PWD/artifacts/heaptrack-d1-20261223
work=/home/user/work/d1
mkdir -p "$out" "$work"
rm -f "$out/$label-host"*.gz "$work/$label-rss.csv" "$work/$label-probe.log" "$work/$label-host.log"
exec >> "$work/$label-driver.log" 2>&1
echo "=== run $label start $(date -u +%H:%M:%S) reconnects=$rcyc steady=$steady arena1=$arena1"

secret=$(openssl rand -hex 32)
if [ "$arena1" = "arena1" ]; then
  MALLOC_ARENA_MAX=1 heaptrack -o "$out/$label-host" ./build-prof/pokox_host --ws-port 18787 --port 0 --secret "$secret" --slots 1 --tick-hz 30 --stats-interval-sec 2 --firebase-project test-project --firebase-certs "$work/smoke/firebase-certs.json" > "$work/$label-host.log" 2>&1 &
else
  heaptrack -o "$out/$label-host" ./build-prof/pokox_host --ws-port 18787 --port 0 --secret "$secret" --slots 1 --tick-hz 30 --stats-interval-sec 2 --firebase-project test-project --firebase-certs "$work/smoke/firebase-certs.json" > "$work/$label-host.log" 2>&1 &
fi

host_pid=""
for i in $(seq 1 40); do
  sleep 0.5
  host_pid=$(pgrep -x pokox_host | head -1)
  if [ -n "$host_pid" ] && grep -q "listening on ws" "$work/$label-host.log"; then break; fi
done
echo "host_pid=$host_pid"
if [ -z "$host_pid" ]; then echo "HOST NEVER LISTENED; aborting"; kill -9 %1 2>/dev/null; exit 1; fi

(
  while kill -0 "$host_pid" 2>/dev/null; do
    ts=$(date +%s.%N)
    rss=$(awk '/VmRSS/{print $2*1024}' "/proc/$host_pid/status" 2>/dev/null)
    echo "$ts,$rss" >> "$work/$label-rss.csv"
    sleep 5
  done
) &
sampler=$!

if [ "$arena1" = "arena1" ]; then
  (
    while kill -0 "$host_pid" 2>/dev/null; do
      sleep 30
      kill -0 "$host_pid" 2>/dev/null || break
      gdb -p "$host_pid" -batch -ex 'call (int)malloc_trim(0)' >/dev/null 2>&1
    done
  ) &
  trimmer=$!
fi

./build-prof/soak_probe_d1 18787 3 "$rcyc" "$steady" 5 > "$work/$label-probe.log" 2>&1
echo "probe_exit=$?"

kill -TERM "$host_pid"
for i in $(seq 1 30); do kill -0 "$host_pid" 2>/dev/null || break; sleep 2; done
if kill -0 "$host_pid" 2>/dev/null; then kill -KILL "$host_pid"; echo "had to SIGKILL"; fi
wait "$sampler" 2>/dev/null
[ -n "${trimmer:-}" ] && kill "$trimmer" 2>/dev/null

echo "--- profile files:"
ls -la "$out/" | grep "$label" || echo "NO PROFILE PRODUCED"
echo "--- host log tail:"
tail -2 "$work/$label-host.log"
echo "--- probe log:"
cat "$work/$label-probe.log"
echo "=== run $label done $(date -u +%H:%M:%S)"
