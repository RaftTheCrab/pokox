#!/bin/bash
# D1 fleet-shaped heaptrack confirmation session.
# One host (run-6 shape: 20 bots, 1 slot, 30 Hz, 1800 s steady) reached through a
# wrapper host_exe so the fleet spawns it under heaptrack. The fleet SIGKILLs the
# wrapper pid on exit (orphaning the real host, per art_jViNgsPX section 5), so this
# driver SIGTERMs the surviving host afterwards so the profile finalizes via g_stop.
# Reconnect budget 150/bot finishes at ~1080 s, leaving a ~720 s steady-only tail
# for the slope-to-zero falsifier.
set -u
cd /home/user/work/pokox
out=$PWD/artifacts/heaptrack-d1-20261223
work=/home/user/work/d1
label=fleet
mkdir -p "$out" "$work/fleet-logs"
rm -f "$out/$label-host"*.gz "$work/$label-rss.csv"
exec >> "$work/$label-driver.log" 2>&1
echo "=== fleet session start $(date -u +%H:%M:%S)"

cat > "$out/host-ht.sh" <<EOF
#!/bin/sh
exec heaptrack -o "$out/$label-host" /home/user/work/pokox/build-prof/pokox_host "\$@"
EOF
chmod +x "$out/host-ht.sh"

# Sample the host's RSS every 5 s for as long as it lives.
(
  while true; do
    hpid=$(pgrep -x pokox_host | head -1)
    [ -z "$hpid" ] && break
    ts=$(date +%s.%N)
    rss=$(awk '/VmRSS/{print $2*1024}' "/proc/$hpid/status" 2>/dev/null)
    echo "$ts,$rss" >> "$work/$label-rss.csv"
    sleep 5
  done
) &
sampler=$!

./build-prof/pokox_load_bots "$out/host-ht.sh" \
  --bots 20 --hosts 1 --steady-seconds 1800 --reconnects 150 --tick-hz 30 \
  --slots-per-host 1 --log-dir "$work/fleet-logs" > "$work/fleet-bots.log" 2>&1
echo "fleet_exit=$?"
kill "$sampler" 2>/dev/null

# The fleet SIGKILLed the wrapper scripts; the real hosts survive. Shut them
# down gracefully so heaptrack can flush.
for i in $(seq 1 30); do
  pgrep -x pokox_host >/dev/null || break
  pgrep -x pokox_host | xargs -r kill -TERM
  sleep 3
done
pgrep -x pokox_host | xargs -r kill -9

echo "--- profile files:"
ls -la "$out/" | grep "$label" || echo "NO PROFILE PRODUCED"
echo "--- host log tail:"
tail -2 "$work/fleet-logs/host_0.log" 2>/dev/null
echo "--- fleet summary:"
tail -12 "$work/fleet-bots.log"
echo "=== fleet session done $(date -u +%H:%M:%S)"
