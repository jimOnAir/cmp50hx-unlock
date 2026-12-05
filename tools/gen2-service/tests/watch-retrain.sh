#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
#
# Mock "hardware" for the happy-path retrain test: on real silicon the
# LTSSM re-trains to LNKCTL2.TLS after the bridge asserts Retrain Link.
# Here we poll the bridge's fake config space; when LNKCTL.RL (bit 5)
# appears we flip LNKSTA current speed to Gen2 (0b0010) on BOTH sides,
# preserving the width field — exactly what lspci would show afterwards.
#
# Assumes the capability layout built by mkfake.sh (PCIe cap at 0x40):
#   LNKCTL  = 0x50 (low byte holds RL), LNKSTA = 0x52 (low nibble = CLS).
#
# Usage: watch-retrain.sh BRIDGE_CONFIG GPU_CONFIG [TIMEOUT_S]
set -u

bcfg=$1
gcfg=$2
deadline=$(( $(date +%s) + ${3:-10} ))

LNKCTL_LO=$((0x40 + 0x10)) # low byte carries bit 5 (RL)
LNKSTA=$((0x40 + 0x12))

read_byte() { # file off
	od -An -j "$2" -N1 -tu1 "$1" | tr -d ' \n'
}

flip_lnksta() { # file — set CLS=2, keep width bits
	local f=$1 lo new
	lo=$(read_byte "$f" "$LNKSTA")
	new=$(( (lo & 0xf0) | 0x02 ))
	printf '%b' "\\0$(printf '%03o' "$new")" |
		dd of="$f" bs=1 seek="$LNKSTA" count=1 conv=notrunc status=none
}

while [ "$(date +%s)" -lt "$deadline" ]; do
	lo=$(read_byte "$bcfg" "$LNKCTL_LO")
	if [ $(( lo & 0x20 )) -ne 0 ]; then
		flip_lnksta "$bcfg"
		flip_lnksta "$gcfg"
		exit 0
	fi
	sleep 0.02
done
exit 1
