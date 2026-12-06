#!/bin/sh
# tools/farm.sh [cmake args...]: build on the netlab farm in the sof slot, on
# the builder that holds the slot's lift (src/recomp/gen and work/ live there,
# never here). The exe comes back to build-farm-sof/. Fails on a compile error.
NETLAB=${NETLAB:-/f/projects/tools/recomp-netlab}
BUILDER=${BUILDER:-root@builder-clangcl-140} timeout -k 10 590 "$NETLAB/netlab" build sof-recomp --slot sof -- "$@" \
  > /tmp/sof-farm.log 2>&1
rc=$?
grep -E "error|build wall|->" /tmp/sof-farm.log | grep -v "warning" | tail -15
grep -q "error:\|errors generated\|FAILED" /tmp/sof-farm.log && exit 1
exit $rc
