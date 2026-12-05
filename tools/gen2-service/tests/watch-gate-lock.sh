#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
#
# Mock "hardware" for the gate_locked test: emulates a fused/GSP-held
# XP3G gate that REJECTS the host's re-open attempt — on real silicon
# the write to 0x8e1b0 simply does not land and a readback returns the
# old value. A plain-file mmap always lets writes stick, so here we
# poll the fake resource0 and rewrite the gate word back to 0x00000000
# whenever it is not: the tool's immediate readback may transiently see
# its own write (page cache), but the settle re-read it trusts after
# GEN2_GATE_REOPEN_SETTLE_MS (default 200 ms >> this 20 ms cycle) sees
# the rejection — exactly the outcome that must produce
# result=skip_gate_locked with zero writes to any other word.
#
# Usage: watch-gate-lock.sh RESOURCE0 [TIMEOUT_S]
set -u

r0=$1
deadline=$(( $(date +%s) + ${2:-10} ))

GATE=0x8e1b0   # little-endian 0xffffffff expected when open

read_bytes() { # file off count
	od -An -j "$2" -N"$3" -tx1 "$1" | tr -d ' \n'
}

while [ "$(date +%s)" -lt "$deadline" ]; do
	v=$(read_bytes "$r0" $((GATE)) 4)
	if [ "$v" != "00000000" ]; then
		printf '\0\0\0\0' |
			dd of="$r0" bs=1 seek=$((GATE)) count=4 conv=notrunc status=none
	fi
	sleep 0.02
done
