#!/bin/sh
# tools/vm.sh <name> <secs> [host args...]: copy the farm build to the test VM,
# run it there headless and muted under the machine's netlab lock
# (tools/vmrun.ps1), and fetch its log and screenshots into work/runs/.
#   tools/vm.sh boot 90 --watchdog 80 --shot 60 menu.bmp
# A --shot file is a bare name: it lands in the VM's run folder and comes back.
# NETLAB (the recomp-netlab checkout), VM (ssh target), VMDIR override.
set -e
name=$1 secs=$2; shift 2
NETLAB=${NETLAB:-/f/projects/tools/recomp-netlab}
VM=${VM:?set VM to the test VM, as user@host}          # testbox3
BOX=${BOX:-testbox3}
VMDIR=${VMDIR:-C:/netlab/sof-run}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$ROOT/work/runs; mkdir -p "$OUT"
args=
for a in "$@"; do
  case $a in *.bmp|*.wav) a="$(echo "$VMDIR" | sed 's|/|\\|g')\\$a" ;; esac
  args="$args $a"
done
printf '%s\n' "$args" > "$OUT/$name.args"
timeout -k 5 120 scp -q "$ROOT/build-farm-sof/sof.exe" "$ROOT/tools/vmrun.ps1" "$OUT/$name.args" "$VM:$VMDIR/"
NETLAB_LOCK_TIMEOUT=60 timeout -k 10 $((secs + 60)) "$NETLAB/netlab" lock "$BOX" -- \
  ssh "$VM" "powershell -NoProfile -ExecutionPolicy Bypass -File $VMDIR/vmrun.ps1 -Name $name -Secs $secs" \
  > "$OUT/$name.ssh.txt" 2>&1 || echo "[vm.sh] ssh/lock exit $?"
timeout -k 5 120 scp -q "$VM:$VMDIR/$name.log" "$VM:$VMDIR/$name.log.err" "$OUT/" || true
for a in "$@"; do
  case $a in *.bmp|*.wav) timeout -k 5 120 scp -q "$VM:$VMDIR/$a" "$OUT/" || echo "[vm.sh] no $a" ;; esac
done
